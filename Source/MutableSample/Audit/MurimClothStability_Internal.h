// Shared pure helpers for cloth stability, recovery & diagnostics audit modules.
#pragma once

// Copyright MurimSim. Native UE 5.9 C++ Time-Series Cloth Flicker, Settle, Seam, LOD, Material & Leak QA Auditor.

#include "MurimClothingAuditLibrary.h"
#include "MurimClothSyncComponent.h"
#include "MurimMutableTestLibrary.h"

#include "Animation/AnimSequenceBase.h"
#include "Animation/MorphTarget.h"
#include "Animation/SkeletalMeshActor.h"
#include "ChaosCloth/ChaosClothConfig.h"
#include "ClothingAsset.h"
#include "ClothingSystemRuntimeTypes.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/WindDirectionalSourceComponent.h"
#include "Containers/Ticker.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/WindDirectionalSource.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "MuCO/CustomizableObject.h"
#include "MuCO/CustomizableObjectInstance.h"
#include "MuCO/CustomizableSkeletalComponent.h"
#include "PhysicsEngine/PhysicsAsset.h"

DECLARE_LOG_CATEGORY_EXTERN(LogMurimClothStability, Log, All);
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "UObject/UObjectIterator.h"


namespace MurimClothStabilityInternal
{
	static FString EscapeJson(const FString& S)
	{
		return S.Replace(TEXT("\\"), TEXT("\\\\")).Replace(TEXT("\""), TEXT("\\\"")).Replace(TEXT("\n"), TEXT(" "));
	}

	static bool ExtractLiveClothSimFrame(
		USkeletalMeshComponent* SkelComp,
		TArray<FVector3f>& OutSimPositionsComp,
		TArray<uint8>& OutPinnedMask,
		FVector& OutPelvisComp,
		float& OutSeamDriftMm)
	{
		OutSimPositionsComp.Reset();
		OutPinnedMask.Reset();
		OutPelvisComp = FVector::ZeroVector;
		OutSeamDriftMm = 0.0f;

		if (!SkelComp)
		{
			return false;
		}
		USkeletalMesh* SkelMesh = SkelComp->GetSkeletalMeshAsset();
		if (!SkelMesh)
		{
			return false;
		}
		const FSkeletalMeshRenderData* RenderData = SkelMesh->GetResourceForRendering();
		if (!RenderData || RenderData->LODRenderData.IsEmpty())
		{
			return false;
		}

		SkelComp->WaitForExistingParallelClothSimulation_GameThread();

		const TMap<int32, FClothSimulData>& AllSimData = SkelComp->GetCurrentClothingData_AnyThread();
		if (AllSimData.IsEmpty())
		{
			return false;
		}

		const FReferenceSkeleton& RefSkel = SkelMesh->GetRefSkeleton();
		const TArray<FTransform>& CompTransforms = SkelComp->GetComponentSpaceTransforms();
		const int32 PelvisIdx = RefSkel.FindBoneIndex(TEXT("pelvis"));
		if (PelvisIdx != INDEX_NONE && CompTransforms.IsValidIndex(PelvisIdx))
		{
			OutPelvisComp = CompTransforms[PelvisIdx].GetLocation();
		}

		// Pick the primary active clothing sim mesh on the currently forced LOD (fallback to LOD 0)
		const int32 ActiveLodIdx = (SkelComp->GetForcedLOD() > 0)
			? FMath::Clamp(SkelComp->GetForcedLOD() - 1, 0, RenderData->LODRenderData.Num() - 1)
			: 0;
		const FSkeletalMeshLODRenderData& ActiveLOD = RenderData->LODRenderData[ActiveLodIdx];
		for (const FSkelMeshRenderSection& Sec : ActiveLOD.RenderSections)
		{
			if (!Sec.HasClothingData())
			{
				continue;
			}
			const FClothSimulData* SimData = AllSimData.Find(Sec.CorrespondClothAssetIndex);
			if (!SimData || SimData->Positions.IsEmpty())
			{
				continue;
			}

			const FTransform3f ClothToComp3f(SimData->ComponentRelativeTransform);
			const int32 N = SimData->Positions.Num();
			OutSimPositionsComp.SetNum(N);
			for (int32 i = 0; i < N; ++i)
			{
				OutSimPositionsComp[i] = ClothToComp3f.TransformPosition(SimData->Positions[i]);
			}

			OutPinnedMask.Init(0, N);
			UClothingAssetCommon* ClothAsset = Cast<UClothingAssetCommon>(SkelMesh->GetClothingAsset(Sec.ClothingData.AssetGuid));
			if (ClothAsset && ClothAsset->LodData.IsValidIndex(Sec.ClothingData.AssetLodIndex))
			{
				const FClothPhysicalMeshData& PhysMesh = ClothAsset->LodData[Sec.ClothingData.AssetLodIndex].PhysicalMeshData;
				if (PhysMesh.InverseMasses.Num() == N)
				{
					TArray<FMatrix44f> RefToLocal;
					SkelComp->CacheRefToLocalMatrices(RefToLocal);
					float MaxDriftCm = 0.0f;

					for (int32 i = 0; i < N; ++i)
					{
						if (PhysMesh.InverseMasses[i] <= 1e-6f)
						{
							OutPinnedMask[i] = 1;
							if (PhysMesh.Vertices.IsValidIndex(i) && PhysMesh.BoneData.IsValidIndex(i))
							{
								const FClothVertBoneData& BD = PhysMesh.BoneData[i];
								FVector3f SkinnedP = FVector3f::ZeroVector;
								float SumW = 0.0f;
								const int32 NumInf = FMath::Min<int32>(BD.NumInfluences, MAX_TOTAL_INFLUENCES);
								for (int32 k = 0; k < NumInf; ++k)
								{
									const float W = BD.BoneWeights[k];
									if (W <= 0.0f) { continue; }
									const int32 LocalBoneIdx = BD.BoneIndices[k];
									if (!ClothAsset->UsedBoneIndices.IsValidIndex(LocalBoneIdx)) { continue; }
									const int32 RefBoneIdx = ClothAsset->UsedBoneIndices[LocalBoneIdx];
									if (!RefToLocal.IsValidIndex(RefBoneIdx)) { continue; }
									SkinnedP += RefToLocal[RefBoneIdx].TransformPosition(PhysMesh.Vertices[i]) * W;
									SumW += W;
								}
								if (SumW > 1e-4f)
								{
									SkinnedP /= SumW;
									const float DriftCm = FVector3f::Dist(OutSimPositionsComp[i], SkinnedP);
									MaxDriftCm = FMath::Max(MaxDriftCm, DriftCm);
								}
							}
						}
					}
					OutSeamDriftMm = MaxDriftCm * 10.0f;
				}
			}
			return true;
		}
		return false;
	}
}
