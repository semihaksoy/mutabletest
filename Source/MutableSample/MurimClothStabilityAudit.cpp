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
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "UObject/UObjectIterator.h"

DEFINE_LOG_CATEGORY_STATIC(LogMurimClothStability, Log, All);

namespace MurimClothStabilityInternal
{
	struct FFlickerFrameSample
	{
		double TimeSec = 0.0;
		TArray<FVector3f> SimPositionsComp;
		FVector PelvisPosComp = FVector::ZeroVector;
		float SeamDriftMm = 0.0f;
	};

	struct FFlickerSessionState
	{
		bool bActive = false;
		int32 ExpectedSimVerts = 0;
		TArray<uint8> IsPinnedVert;
		TArray<FVector3f> PinnedRefPosComp;
		TArray<FFlickerFrameSample> Frames;
	};

	static FFlickerSessionState GFlickerSession;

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

		// Pick the primary active clothing sim mesh (largest dynamic vert count)
		const FSkeletalMeshLODRenderData& LOD0 = RenderData->LODRenderData[0];
		for (const FSkelMeshRenderSection& Sec : LOD0.RenderSections)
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

bool UMurimClothingAuditLibrary::BeginClothFlickerSampling(USkeletalMeshComponent* SkelComp)
{
	using namespace MurimClothStabilityInternal;
	GFlickerSession = FFlickerSessionState();

	TArray<FVector3f> Pos;
	TArray<uint8> Pinned;
	FVector PelvisPos;
	float SeamDriftMm = 0.0f;
	if (!ExtractLiveClothSimFrame(SkelComp, Pos, Pinned, PelvisPos, SeamDriftMm))
	{
		return false;
	}

	GFlickerSession.bActive = true;
	GFlickerSession.ExpectedSimVerts = Pos.Num();
	GFlickerSession.IsPinnedVert = MoveTemp(Pinned);

	FFlickerFrameSample First;
	First.TimeSec = FPlatformTime::Seconds();
	First.SimPositionsComp = MoveTemp(Pos);
	First.PelvisPosComp = PelvisPos;
	First.SeamDriftMm = SeamDriftMm;
	GFlickerSession.Frames.Add(MoveTemp(First));
	return true;
}

int32 UMurimClothingAuditLibrary::SampleClothFlickerFrame(USkeletalMeshComponent* SkelComp)
{
	using namespace MurimClothStabilityInternal;
	if (!GFlickerSession.bActive)
	{
		return 0;
	}

	TArray<FVector3f> Pos;
	TArray<uint8> Pinned;
	FVector PelvisPos;
	float SeamDriftMm = 0.0f;
	if (!ExtractLiveClothSimFrame(SkelComp, Pos, Pinned, PelvisPos, SeamDriftMm))
	{
		return GFlickerSession.Frames.Num();
	}
	if (Pos.Num() != GFlickerSession.ExpectedSimVerts)
	{
		// Topology changed mid-window (e.g., outfit swap) -> reset cleanly from this frame
		GFlickerSession.ExpectedSimVerts = Pos.Num();
		GFlickerSession.IsPinnedVert = MoveTemp(Pinned);
		GFlickerSession.Frames.Reset();
	}

	FFlickerFrameSample Frame;
	Frame.TimeSec = FPlatformTime::Seconds();
	Frame.SimPositionsComp = MoveTemp(Pos);
	Frame.PelvisPosComp = PelvisPos;
	Frame.SeamDriftMm = SeamDriftMm;
	GFlickerSession.Frames.Add(MoveTemp(Frame));
	return GFlickerSession.Frames.Num();
}

FMurimClothFlickerReport UMurimClothingAuditLibrary::FinishClothFlickerSampling(
	bool bExpectSettled,
	float MaxAllowedSettledP95SpeedCmPerSec,
	float MaxAllowedSignFlipPct,
	float MaxAllowedSkirtExtensionCm,
	const FString& OptionalSaveJsonPath)
{
	using namespace MurimClothStabilityInternal;

	FMurimClothFlickerReport Report;
	const int32 NumFrames = GFlickerSession.Frames.Num();
	const int32 NumVerts = GFlickerSession.ExpectedSimVerts;
	Report.SampleCount = NumFrames;
	Report.SimVertCount = NumVerts;

	if (!GFlickerSession.bActive || NumFrames < 4 || NumVerts <= 0)
	{
		Report.bPassed = false;
		Report.FailReason = FString::Printf(TEXT("Insufficient flicker samples (%d frames, %d verts)"), NumFrames, NumVerts);
		GFlickerSession.bActive = false;
		return Report;
	}

	Report.TotalWindowSec = (float)(GFlickerSession.Frames.Last().TimeSec - GFlickerSession.Frames[0].TimeSec);

	// Track per-frame speeds, max seam drift, max pelvis->cloth extension, and per-vertex sign-flip counts
	int32 DynamicVertCount = 0;
	for (int32 i = 0; i < NumVerts; ++i)
	{
		if (!GFlickerSession.IsPinnedVert.IsValidIndex(i) || GFlickerSession.IsPinnedVert[i] == 0)
		{
			++DynamicVertCount;
		}
	}
	DynamicVertCount = FMath::Max(1, DynamicVertCount);

	TArray<int32> VertSignFlips;
	VertSignFlips.Init(0, NumVerts);
	TArray<FVector3f> PrevVel;
	PrevVel.Init(FVector3f::ZeroVector, NumVerts);
	TArray<uint8> HasPrevVel;
	HasPrevVel.Init(0, NumVerts);

	double FirstHalfSpeedSum = 0.0;
	int32 FirstHalfSpeedN = 0;
	double SecondHalfSpeedSum = 0.0;
	int32 SecondHalfSpeedN = 0;
	TArray<float> FinalStepSpeeds;
	const int32 MidStep = (NumFrames - 1) / 2;

	for (int32 f = 0; f < NumFrames; ++f)
	{
		const FFlickerFrameSample& Cur = GFlickerSession.Frames[f];
		Report.WaistSeamMaxDriftMm = FMath::Max(Report.WaistSeamMaxDriftMm, Cur.SeamDriftMm);

		const FVector3f Pelvis3f(Cur.PelvisPosComp);
		for (int32 i = 0; i < NumVerts; ++i)
		{
			const float Ext = FVector3f::Dist(Cur.SimPositionsComp[i], Pelvis3f);
			Report.MaxSkirtExtensionCm = FMath::Max(Report.MaxSkirtExtensionCm, Ext);
		}

		if (f == 0)
		{
			continue;
		}
		const FFlickerFrameSample& Prev = GFlickerSession.Frames[f - 1];
		const float Dt = FMath::Max(0.005f, (float)(Cur.TimeSec - Prev.TimeSec));
		const bool bIsFinalSteps = (f >= NumFrames - 2);

		double FrameSpeedSum = 0.0;
		int32 FrameSpeedCount = 0;

		for (int32 i = 0; i < NumVerts; ++i)
		{
			if (GFlickerSession.IsPinnedVert.IsValidIndex(i) && GFlickerSession.IsPinnedVert[i] != 0)
			{
				continue;
			}
			const FVector3f Delta = Cur.SimPositionsComp[i] - Prev.SimPositionsComp[i];
			const float StepCm = Delta.Size();
			const float SpeedCmS = StepCm / Dt;
			Report.MaxInstantSpeedCmPerSec = FMath::Max(Report.MaxInstantSpeedCmPerSec, SpeedCmS);

			FrameSpeedSum += SpeedCmS;
			++FrameSpeedCount;
			if (bIsFinalSteps)
			{
				FinalStepSpeeds.Add(SpeedCmS);
			}

			// Detect true high-frequency sign-flip oscillation (step >= 0.30 cm = 3 mm and velocity flips > 116 deg!)
			if (StepCm >= 0.30f)
			{
				const FVector3f Dir = Delta / StepCm;
				if (HasPrevVel[i] != 0)
				{
					if (FVector3f::DotProduct(Dir, PrevVel[i]) < -0.45f)
					{
						VertSignFlips[i] += 1;
					}
				}
				PrevVel[i] = Dir;
				HasPrevVel[i] = 1;
			}
		}

		const double FrameMean = (FrameSpeedCount > 0) ? (FrameSpeedSum / FrameSpeedCount) : 0.0;
		if (f <= MidStep)
		{
			FirstHalfSpeedSum += FrameMean;
			++FirstHalfSpeedN;
		}
		else
		{
			SecondHalfSpeedSum += FrameMean;
			++SecondHalfSpeedN;
		}
	}

	Report.FirstHalfMeanSpeedCmPerSec = (FirstHalfSpeedN > 0) ? (float)(FirstHalfSpeedSum / FirstHalfSpeedN) : 0.0f;
	Report.SecondHalfMeanSpeedCmPerSec = (SecondHalfSpeedN > 0) ? (float)(SecondHalfSpeedSum / SecondHalfSpeedN) : 0.0f;
	if (!FinalStepSpeeds.IsEmpty())
	{
		FinalStepSpeeds.Sort();
		const int32 P95Idx = FMath::Clamp((int32)(FinalStepSpeeds.Num() * 0.95f), 0, FinalStepSpeeds.Num() - 1);
		Report.FinalP95SpeedCmPerSec = FinalStepSpeeds[P95Idx];
	}

	int32 FlickeringVerts = 0;
	for (int32 i = 0; i < NumVerts; ++i)
	{
		if (VertSignFlips[i] >= 3)
		{
			++FlickeringVerts;
		}
	}
	Report.SignFlipVertCount = FlickeringVerts;
	Report.SignFlipPct = 100.0f * (float)FlickeringVerts / (float)DynamicVertCount;

	// Determine failure reasons cleanly
	TArray<FString> Reasons;
	if (bExpectSettled)
	{
		if (Report.FinalP95SpeedCmPerSec > MaxAllowedSettledP95SpeedCmPerSec)
		{
			Report.bSustainedBounceLoop = true;
			Reasons.Add(FString::Printf(TEXT("SUSTAINED_MOTION(finalP95=%.1f>%.1fcm/s)"),
				Report.FinalP95SpeedCmPerSec, MaxAllowedSettledP95SpeedCmPerSec));
		}
		if (Report.SecondHalfMeanSpeedCmPerSec > Report.FirstHalfMeanSpeedCmPerSec * 1.25f &&
			Report.SecondHalfMeanSpeedCmPerSec > 12.0f)
		{
			Report.bSustainedBounceLoop = true;
			Reasons.Add(FString::Printf(TEXT("NON_DECAYING_BOUNCE(half1=%.1f->half2=%.1fcm/s)"),
				Report.FirstHalfMeanSpeedCmPerSec, Report.SecondHalfMeanSpeedCmPerSec));
		}
	}
	if (Report.SignFlipPct > MaxAllowedSignFlipPct)
	{
		Reasons.Add(FString::Printf(TEXT("HIGH_FREQ_FLICKER(%dv=%.1f%%>%.1f%%)"),
			Report.SignFlipVertCount, Report.SignFlipPct, MaxAllowedSignFlipPct));
	}
	if (Report.WaistSeamMaxDriftMm > 1.0f)
	{
		Reasons.Add(FString::Printf(TEXT("WAIST_SEAM_DRIFT(%.2fmm>1.0mm)"), Report.WaistSeamMaxDriftMm));
	}
	if (Report.MaxSkirtExtensionCm > MaxAllowedSkirtExtensionCm)
	{
		Reasons.Add(FString::Printf(TEXT("SKIRT_BLOWUP_EXT(%.1fcm>%.1fcm)"), Report.MaxSkirtExtensionCm, MaxAllowedSkirtExtensionCm));
	}

	Report.bPassed = Reasons.IsEmpty();
	Report.FailReason = FString::Join(Reasons, TEXT(" | "));

	FString J;
	J += TEXT("{\n");
	J += FString::Printf(TEXT("  \"passed\": %s,\n"), Report.bPassed ? TEXT("true") : TEXT("false"));
	J += FString::Printf(TEXT("  \"samples\": %d,\n"), Report.SampleCount);
	J += FString::Printf(TEXT("  \"sim_verts\": %d,\n"), Report.SimVertCount);
	J += FString::Printf(TEXT("  \"window_sec\": %.3f,\n"), Report.TotalWindowSec);
	J += FString::Printf(TEXT("  \"first_half_mean_speed_cms\": %.2f,\n"), Report.FirstHalfMeanSpeedCmPerSec);
	J += FString::Printf(TEXT("  \"second_half_mean_speed_cms\": %.2f,\n"), Report.SecondHalfMeanSpeedCmPerSec);
	J += FString::Printf(TEXT("  \"final_p95_speed_cms\": %.2f,\n"), Report.FinalP95SpeedCmPerSec);
	J += FString::Printf(TEXT("  \"max_instant_speed_cms\": %.2f,\n"), Report.MaxInstantSpeedCmPerSec);
	J += FString::Printf(TEXT("  \"sign_flip_verts\": %d,\n"), Report.SignFlipVertCount);
	J += FString::Printf(TEXT("  \"sign_flip_pct\": %.2f,\n"), Report.SignFlipPct);
	J += FString::Printf(TEXT("  \"sustained_bounce_loop\": %s,\n"), Report.bSustainedBounceLoop ? TEXT("true") : TEXT("false"));
	J += FString::Printf(TEXT("  \"waist_seam_max_drift_mm\": %.3f,\n"), Report.WaistSeamMaxDriftMm);
	J += FString::Printf(TEXT("  \"max_skirt_extension_cm\": %.2f,\n"), Report.MaxSkirtExtensionCm);
	J += FString::Printf(TEXT("  \"fail_reason\": \"%s\"\n"), *EscapeJson(Report.FailReason));
	J += TEXT("}\n");
	Report.JsonReport = J;

	if (!OptionalSaveJsonPath.IsEmpty())
	{
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(OptionalSaveJsonPath), true);
		FFileHelper::SaveStringToFile(Report.JsonReport, *OptionalSaveJsonPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}

	GFlickerSession.bActive = false;
	return Report;
}

FMurimLodMaterialParityReport UMurimClothingAuditLibrary::AuditLodAndMaterialParity(
	USkeletalMeshComponent* SkelComp,
	const FString& OptionalSaveJsonPath)
{
	using namespace MurimClothStabilityInternal;

	FMurimLodMaterialParityReport Report;
	if (!SkelComp || !SkelComp->GetSkeletalMeshAsset())
	{
		Report.FailReason = TEXT("Null SkelComp or SkeletalMesh");
		return Report;
	}

	USkeletalMesh* SkelMesh = SkelComp->GetSkeletalMeshAsset();
	const FSkeletalMeshRenderData* RenderData = SkelMesh->GetResourceForRendering();
	if (!RenderData || RenderData->LODRenderData.IsEmpty())
	{
		Report.FailReason = TEXT("Missing RenderData");
		return Report;
	}

	Report.NumLODs = RenderData->LODRenderData.Num();
	Report.CurrentForcedLOD = SkelComp->GetForcedLOD();
	Report.bCastShadowEnabled = SkelComp->CastShadow && SkelComp->bCastDynamicShadow;
	Report.BoundsScale = SkelComp->BoundsScale;

	FString LodDetailsJson = TEXT("[");
	int32 Lod0Tris = 0;
	int32 Lod1Tris = 0;
	int32 HigherLodClothSections = 0;
	for (int32 LodIdx = 0; LodIdx < RenderData->LODRenderData.Num(); ++LodIdx)
	{
		const FSkeletalMeshLODRenderData& Lod = RenderData->LODRenderData[LodIdx];
		int32 ClothSecs = 0;
		int32 TotalTris = 0;
		for (const FSkelMeshRenderSection& Sec : Lod.RenderSections)
		{
			if (Sec.HasClothingData()) { ++ClothSecs; }
			TotalTris += (int32)Sec.NumTriangles;
		}
		if (LodIdx == 0) { Report.ActiveClothLOD0Sections = ClothSecs; Lod0Tris = TotalTris; }
		else
		{
			if (LodIdx == 1) { Lod1Tris = TotalTris; }
			HigherLodClothSections += ClothSecs;
		}
		LodDetailsJson += FString::Printf(
			TEXT("{\"lod\": %d, \"verts\": %d, \"tris\": %d, \"sections\": %d, \"cloth_sections\": %d}%s"),
			LodIdx, (int32)Lod.GetNumVertices(), TotalTris, Lod.RenderSections.Num(), ClothSecs,
			(LodIdx + 1 < RenderData->LODRenderData.Num()) ? TEXT(", ") : TEXT(""));
	}
	LodDetailsJson += TEXT("]");
	const bool bLod0CpuAccess = RenderData->LODRenderData[0].StaticVertexBuffers.PositionVertexBuffer.GetAllowCPUAccess();

	// Inspect materials on LOD0 (verify TwoSided on ClothSkirt + zero invalid/null materials)
	const TArray<FSkeletalMaterial>& Mats = SkelMesh->GetMaterials();
	bool bFoundClothSection = false;
	bool bAllClothTwoSided = true;
	const FSkeletalMeshLODRenderData& LOD0 = RenderData->LODRenderData[0];
	for (const FSkelMeshRenderSection& Sec : LOD0.RenderSections)
	{
		UMaterialInterface* Mat = SkelComp->GetMaterial(Sec.MaterialIndex);
		if (!Mat && Mats.IsValidIndex(Sec.MaterialIndex))
		{
			Mat = Mats[Sec.MaterialIndex].MaterialInterface;
		}
		if (!Mat || !Mat->GetMaterial())
		{
			++Report.InvalidMaterialCount;
			continue;
		}
		if (Sec.HasClothingData())
		{
			bFoundClothSection = true;
			if (!Mat->IsTwoSided())
			{
				bAllClothTwoSided = false;
			}
		}
	}
	Report.bClothMaterialTwoSided = bFoundClothSection ? bAllClothTwoSided : true;

	// Inspect MorphTarget LOD coverage (Mutable bakes morphs directly into LOD mesh; also inspect any remaining morphs)
	const TArray<TObjectPtr<UMorphTarget>>& Morphs = SkelMesh->GetMorphTargets();
	Report.MorphTargetCount = Morphs.Num();
	for (const UMorphTarget* MT : Morphs)
	{
		if (!MT) { continue; }
		for (int32 LodIdx = 1; LodIdx < Report.NumLODs; ++LodIdx)
		{
			if (!MT->HasDataForLOD(LodIdx))
			{
				++Report.MorphTargetsMissingHigherLOD;
				break;
			}
		}
	}

	// Universal ChaosClothConfig Physics Sanity Gate (blocks slow-motion AnimDriveDamping / over-damping / parachute drag!)
	TArray<FString> Reasons;
	Report.bPhysicsConfigSanityPassed = true;
	for (const FSkelMeshRenderSection& Sec : LOD0.RenderSections)
	{
		if (!Sec.HasClothingData())
		{
			continue;
		}
		if (UClothingAssetCommon* ClothAsset = Cast<UClothingAssetCommon>(SkelMesh->GetClothingAsset(Sec.ClothingData.AssetGuid)))
		{
			if (const UChaosClothConfig* ChaosCfg = ClothAsset->GetClothConfig<UChaosClothConfig>())
			{
				Report.ClothDensity = ChaosCfg->Density;
				Report.ClothDamping = ChaosCfg->DampingCoefficient;
				Report.ClothLocalDamping = ChaosCfg->LocalDampingCoefficient;
				Report.ClothDragLow = ChaosCfg->Drag.Low;
				Report.ClothAnimDriveDampingLow = ChaosCfg->AnimDriveDamping.Low;
				Report.ClothGravityScale = ChaosCfg->GravityScale;

				if (ChaosCfg->AnimDriveDamping.Low > 0.02f)
				{
					Report.bPhysicsConfigSanityPassed = false;
					Reasons.Add(FString::Printf(TEXT("UNMASKED_ANIM_DRIVE_DAMPING_BRAKE(Low=%.3f>0.02)"), ChaosCfg->AnimDriveDamping.Low));
				}
				if (ChaosCfg->DampingCoefficient > 0.04f || ChaosCfg->LocalDampingCoefficient > 0.08f)
				{
					Report.bPhysicsConfigSanityPassed = false;
					Reasons.Add(FString::Printf(TEXT("OVERDAMPED_UNDERWATER_CONFIG(Damp=%.3f,Local=%.3f)"),
						ChaosCfg->DampingCoefficient, ChaosCfg->LocalDampingCoefficient));
				}
				if (ChaosCfg->Density > 0.01f && (ChaosCfg->Drag.Low / ChaosCfg->Density) > 0.20f)
				{
					Report.bPhysicsConfigSanityPassed = false;
					Reasons.Add(FString::Printf(TEXT("PARACHUTE_DRAG_TO_DENSITY_RATIO(Drag=%.3f/Dens=%.3f=%.2f>0.20)"),
						ChaosCfg->Drag.Low, ChaosCfg->Density, ChaosCfg->Drag.Low / ChaosCfg->Density));
				}
				break;
			}
		}
	}

	if (Report.NumLODs < 3)
	{
		Reasons.Add(FString::Printf(TEXT("INSUFFICIENT_LODS(%d<3)"), Report.NumLODs));
	}
	else if (Lod0Tris > 0 && Lod1Tris >= (int32)(Lod0Tris * 0.90f))
	{
		Reasons.Add(FString::Printf(TEXT("LOD1_NOT_REDUCED(L0=%d,L1=%d)"), Lod0Tris, Lod1Tris));
	}
	if (HigherLodClothSections > 0)
	{
		Reasons.Add(FString::Printf(TEXT("CLOTH_ACTIVE_ON_HIGHER_LOD(%d)"), HigherLodClothSections));
	}
	if (bFoundClothSection && !bLod0CpuAccess)
	{
		Reasons.Add(TEXT("LOD0_CPU_ACCESS_DISABLED"));
	}
	if (Report.InvalidMaterialCount > 0)
	{
		Reasons.Add(FString::Printf(TEXT("INVALID_MATS(%d)"), Report.InvalidMaterialCount));
	}
	if (bFoundClothSection && !Report.bClothMaterialTwoSided)
	{
		Reasons.Add(TEXT("CLOTH_NOT_TWOSIDED"));
	}
	if (!Report.bCastShadowEnabled)
	{
		Reasons.Add(TEXT("SHADOWS_DISABLED"));
	}
	if (Report.BoundsScale < 1.0f)
	{
		Reasons.Add(FString::Printf(TEXT("LOW_BOUNDS_SCALE(%.2f)"), Report.BoundsScale));
	}

	Report.bPassed = Reasons.IsEmpty();
	Report.FailReason = FString::Join(Reasons, TEXT(" | "));

	FString J;
	J += TEXT("{\n");
	J += FString::Printf(TEXT("  \"passed\": %s,\n"), Report.bPassed ? TEXT("true") : TEXT("false"));
	J += FString::Printf(TEXT("  \"num_lods\": %d,\n"), Report.NumLODs);
	J += FString::Printf(TEXT("  \"lod0_cpu_access\": %s,\n"), bLod0CpuAccess ? TEXT("true") : TEXT("false"));
	J += FString::Printf(TEXT("  \"forced_lod\": %d,\n"), Report.CurrentForcedLOD);
	J += FString::Printf(TEXT("  \"active_cloth_lod0_sections\": %d,\n"), Report.ActiveClothLOD0Sections);
	J += FString::Printf(TEXT("  \"cloth_material_two_sided\": %s,\n"), Report.bClothMaterialTwoSided ? TEXT("true") : TEXT("false"));
	J += FString::Printf(TEXT("  \"cast_shadow_enabled\": %s,\n"), Report.bCastShadowEnabled ? TEXT("true") : TEXT("false"));
	J += FString::Printf(TEXT("  \"bounds_scale\": %.2f,\n"), Report.BoundsScale);
	J += FString::Printf(TEXT("  \"invalid_material_count\": %d,\n"), Report.InvalidMaterialCount);
	J += FString::Printf(TEXT("  \"morph_target_count\": %d,\n"), Report.MorphTargetCount);
	J += FString::Printf(TEXT("  \"morph_targets_missing_higher_lod\": %d,\n"), Report.MorphTargetsMissingHigherLOD);
	J += FString::Printf(TEXT("  \"physics_config_sanity_passed\": %s,\n"), Report.bPhysicsConfigSanityPassed ? TEXT("true") : TEXT("false"));
	J += FString::Printf(TEXT("  \"cloth_density\": %.3f,\n"), Report.ClothDensity);
	J += FString::Printf(TEXT("  \"cloth_damping\": %.3f,\n"), Report.ClothDamping);
	J += FString::Printf(TEXT("  \"cloth_local_damping\": %.3f,\n"), Report.ClothLocalDamping);
	J += FString::Printf(TEXT("  \"cloth_drag_low\": %.3f,\n"), Report.ClothDragLow);
	J += FString::Printf(TEXT("  \"cloth_anim_drive_damping_low\": %.3f,\n"), Report.ClothAnimDriveDampingLow);
	J += FString::Printf(TEXT("  \"cloth_gravity_scale\": %.3f,\n"), Report.ClothGravityScale);
	J += FString::Printf(TEXT("  \"lods\": %s,\n"), *LodDetailsJson);
	J += FString::Printf(TEXT("  \"fail_reason\": \"%s\"\n"), *EscapeJson(Report.FailReason));
	J += TEXT("}\n");
	Report.JsonReport = J;

	if (!OptionalSaveJsonPath.IsEmpty())
	{
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(OptionalSaveJsonPath), true);
		FFileHelper::SaveStringToFile(Report.JsonReport, *OptionalSaveJsonPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}
	return Report;
}

FString UMurimClothingAuditLibrary::CollectClothObjectCountSnapshotJson(bool bForceGC)
{
	if (bForceGC)
	{
		CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
	}

	int32 PhysicsAssets = 0;
	int32 TransientPhysicsAssets = 0;
	for (TObjectIterator<UPhysicsAsset> It; It; ++It)
	{
		if (IsValid(*It))
		{
			++PhysicsAssets;
			if (It->HasAnyFlags(RF_Transient) || It->GetOuter() == GetTransientPackage())
			{
				++TransientPhysicsAssets;
			}
		}
	}

	int32 ClothAssets = 0;
	for (TObjectIterator<UClothingAssetCommon> It; It; ++It)
	{
		if (IsValid(*It)) { ++ClothAssets; }
	}

	int32 SkelMeshes = 0;
	for (TObjectIterator<USkeletalMesh> It; It; ++It)
	{
		if (IsValid(*It)) { ++SkelMeshes; }
	}

	return FString::Printf(
		TEXT("{\"physics_assets\": %d, \"transient_physics_assets\": %d, \"cloth_assets\": %d, \"skeletal_meshes\": %d}"),
		PhysicsAssets, TransientPhysicsAssets, ClothAssets, SkelMeshes);
}

namespace MurimClothStabilityInternal
{
	static FTSTicker::FDelegateHandle GSmoothMotionHandle;
	static TArray<TWeakObjectPtr<AActor>> GTempCrowdActors;
	static TWeakObjectPtr<AWindDirectionalSource> GTempWindActor;
	static TArray<TWeakObjectPtr<AActor>> GTempMutableNpcs;
	static FTSTicker::FDelegateHandle GHitchProfilerHandle;
	static TArray<float> GHitchFrameMs;
	static double GHitchLastTickSec = 0.0;
}

bool UMurimClothingAuditLibrary::StartSmoothWorldMotionTest(
	AActor* TargetActor,
	FVector VelocityCmPerSec,
	float YawRateDegPerSec,
	float DurationSec)
{
	using namespace MurimClothStabilityInternal;
	if (GSmoothMotionHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(GSmoothMotionHandle);
		GSmoothMotionHandle.Reset();
	}
	if (!TargetActor || DurationSec <= 0.0f)
	{
		return false;
	}

	TWeakObjectPtr<AActor> WeakActor(TargetActor);
	const double EndTime = FPlatformTime::Seconds() + (double)DurationSec;
	GSmoothMotionHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateLambda([WeakActor, VelocityCmPerSec, YawRateDegPerSec, EndTime](float DeltaTime) -> bool
		{
			AActor* Act = WeakActor.Get();
			if (!Act || !IsValid(Act) || FPlatformTime::Seconds() >= EndTime)
			{
				GSmoothMotionHandle.Reset();
				return false;
			}
			const float ClampedDt = FMath::Clamp(DeltaTime, 0.001f, 0.05f);
			if (!VelocityCmPerSec.IsNearlyZero())
			{
				Act->SetActorLocation(Act->GetActorLocation() + VelocityCmPerSec * ClampedDt, false, nullptr, ETeleportType::None);
			}
			if (FMath::Abs(YawRateDegPerSec) > 1e-3f)
			{
				FRotator R = Act->GetActorRotation();
				R.Yaw += YawRateDegPerSec * ClampedDt;
				Act->SetActorRotation(R, ETeleportType::None);
			}
			return true;
		}),
		0.0f);
	return true;
}

int32 UMurimClothingAuditLibrary::SpawnTemporaryClothCrowd(
	USkeletalMeshComponent* TemplateComp,
	int32 ExtraCount,
	bool bDisableDistantCloth,
	UAnimSequenceBase* WalkAnim)
{
	using namespace MurimClothStabilityInternal;
	if (!TemplateComp || !TemplateComp->GetWorld() || !TemplateComp->GetSkeletalMeshAsset())
	{
		return 0;
	}
	DestroyTemporaryClothCrowd(TemplateComp);

	UWorld* World = TemplateComp->GetWorld();
	USkeletalMesh* Mesh = TemplateComp->GetSkeletalMeshAsset();
	const FVector BaseLoc = TemplateComp->GetOwner() ? TemplateComp->GetOwner()->GetActorLocation() : TemplateComp->GetComponentLocation();

	int32 Spawned = 0;
	for (int32 i = 0; i < ExtraCount; ++i)
	{
		const float Ang = (2.0f * PI * (float)i) / FMath::Max(1, ExtraCount);
		const float Dist = (i < 2) ? 140.0f : 380.0f;
		const FVector Loc = BaseLoc + FVector(FMath::Cos(Ang) * Dist, FMath::Sin(Ang) * Dist, 0.0f);
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ASkeletalMeshActor* Cloned = World->SpawnActor<ASkeletalMeshActor>(Loc, FRotator::ZeroRotator, SP);
		if (!Cloned || !Cloned->GetSkeletalMeshComponent())
		{
			continue;
		}
		USkeletalMeshComponent* SC = Cloned->GetSkeletalMeshComponent();
		SC->SetSkeletalMeshAsset(Mesh);
		for (int32 m = 0; m < TemplateComp->GetNumMaterials(); ++m)
		{
			if (UMaterialInterface* MI = TemplateComp->GetMaterial(m))
			{
				SC->SetMaterial(m, MI);
			}
		}
		if (WalkAnim)
		{
			SC->SetAnimationMode(EAnimationMode::AnimationSingleNode);
			SC->SetAnimation(WalkAnim);
			SC->Play(true);
		}
		const bool bDisable = bDisableDistantCloth && (i >= 2);
		SC->bDisableClothSimulation = bDisable;
		GTempCrowdActors.Add(Cloned);
		++Spawned;
	}
	return Spawned;
}

int32 UMurimClothingAuditLibrary::DestroyTemporaryClothCrowd(UObject* WorldContextObject)
{
	using namespace MurimClothStabilityInternal;
	int32 Destroyed = 0;
	for (TWeakObjectPtr<AActor>& WeakA : GTempCrowdActors)
	{
		if (AActor* Act = WeakA.Get())
		{
			if (IsValid(Act))
			{
				Act->Destroy();
				++Destroyed;
			}
		}
	}
	GTempCrowdActors.Reset();
	return Destroyed;
}

namespace MurimClothRecoveryInternal
{
	struct FRecoverySample
	{
		float SimTimeSec = 0.0f;
		float SimDt = 0.0f;
		TArray<FVector3f> PositionsComp;
		float SeamDriftMm = 0.0f;
		float FlareP95Cm = 0.0f;
		float FlareMaxCm = 0.0f;
	};

	struct FRecoverySession
	{
		bool bActive = false;
		bool bCompleted = false;
		float TargetSimSec = 1.25f;
		float AccumSimSec = 0.0f;
		TWeakObjectPtr<USkeletalMeshComponent> WeakComp;
		TArray<FVector3f> RestPositionsComp;
		TArray<uint8> IsPinnedVert;
		TArray<uint8> IsLowerDynamicVert;
		TArray<FRecoverySample> Samples;
		FTSTicker::FDelegateHandle TickerHandle;
	};

	static FRecoverySession GRecovery;

	static void ComputeFlareStats(
		const TArray<FVector3f>& LivePos,
		const TArray<FVector3f>& RestPos,
		const TArray<uint8>& LowerMask,
		const FVector& PelvisComp,
		float& OutP95Cm,
		float& OutMaxCm)
	{
		// Measure outward radial flare + upward lift beyond rest A-Pose (detects stuck floating flaps & parachute drag,
		// without false-failing on natural inward/downward gravity drape of supple fabric!)
		TArray<float> Lifts;
		Lifts.Reserve(LivePos.Num());
		float MaxL = 0.0f;
		const float PelX = (float)PelvisComp.X;
		const float PelY = (float)PelvisComp.Y;
		const int32 N = FMath::Min(LivePos.Num(), RestPos.Num());
		for (int32 i = 0; i < N; ++i)
		{
			if (LowerMask.IsValidIndex(i) && LowerMask[i] != 0)
			{
				const float RestRad = FMath::Sqrt(FMath::Square(RestPos[i].X - PelX) + FMath::Square(RestPos[i].Y - PelY));
				const float LiveRad = FMath::Sqrt(FMath::Square(LivePos[i].X - PelX) + FMath::Square(LivePos[i].Y - PelY));
				const float OutRad = FMath::Max(0.0f, LiveRad - RestRad);
				const float UpLift = FMath::Max(0.0f, LivePos[i].Z - RestPos[i].Z);
				const float LiftCm = FMath::Sqrt(OutRad * OutRad + UpLift * UpLift);
				Lifts.Add(LiftCm);
				if (LiftCm > MaxL) { MaxL = LiftCm; }
			}
		}
		if (Lifts.IsEmpty())
		{
			OutP95Cm = 0.0f;
			OutMaxCm = 0.0f;
			return;
		}
		Lifts.Sort();
		OutP95Cm = Lifts[FMath::Clamp((int32)(Lifts.Num() * 0.95f), 0, Lifts.Num() - 1)];
		OutMaxCm = MaxL;
	}
}

bool UMurimClothingAuditLibrary::StartClothRecoverySampling(USkeletalMeshComponent* SkelComp, float TargetSimSec)
{
	using namespace MurimClothStabilityInternal;
	using namespace MurimClothRecoveryInternal;

	if (GRecovery.TickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(GRecovery.TickerHandle);
		GRecovery.TickerHandle.Reset();
	}
	GRecovery = FRecoverySession();

	if (!SkelComp || !SkelComp->GetSkeletalMeshAsset())
	{
		return false;
	}
	USkeletalMesh* SkelMesh = SkelComp->GetSkeletalMeshAsset();
	const FSkeletalMeshRenderData* RenderData = SkelMesh->GetResourceForRendering();
	if (!RenderData || RenderData->LODRenderData.IsEmpty())
	{
		return false;
	}

	// Extract live frame 0 + rest A-Pose positions from the active ClothAsset PhysicalMeshData
	TArray<FVector3f> Frame0Pos;
	TArray<uint8> PinnedMask;
	FVector PelvisComp;
	float SeamDriftMm = 0.0f;
	if (!ExtractLiveClothSimFrame(SkelComp, Frame0Pos, PinnedMask, PelvisComp, SeamDriftMm) || Frame0Pos.IsEmpty())
	{
		return false;
	}

	const FSkeletalMeshLODRenderData& LOD0 = RenderData->LODRenderData[0];
	TArray<FVector3f> RestPos;
	for (const FSkelMeshRenderSection& Sec : LOD0.RenderSections)
	{
		if (!Sec.HasClothingData()) { continue; }
		if (UClothingAssetCommon* ClothAsset = Cast<UClothingAssetCommon>(SkelMesh->GetClothingAsset(Sec.ClothingData.AssetGuid)))
		{
			if (ClothAsset->LodData.IsValidIndex(Sec.ClothingData.AssetLodIndex))
			{
				const FClothPhysicalMeshData& PhysMesh = ClothAsset->LodData[Sec.ClothingData.AssetLodIndex].PhysicalMeshData;
				if (PhysMesh.Vertices.Num() == Frame0Pos.Num())
				{
					RestPos = PhysMesh.Vertices;
					break;
				}
			}
		}
	}
	if (RestPos.Num() != Frame0Pos.Num())
	{
		return false;
	}

	// Identify lower-65% dynamic vertices (the hanging hem / flaps whose gravity recovery we measure!)
	float MinDynZ = 1e9f, MaxDynZ = -1e9f;
	for (int32 i = 0; i < RestPos.Num(); ++i)
	{
		if (!PinnedMask.IsValidIndex(i) || PinnedMask[i] == 0)
		{
			MinDynZ = FMath::Min(MinDynZ, RestPos[i].Z);
			MaxDynZ = FMath::Max(MaxDynZ, RestPos[i].Z);
		}
	}
	const float LowerCutoffZ = MinDynZ + (MaxDynZ - MinDynZ) * 0.65f;
	TArray<uint8> LowerMask;
	LowerMask.Init(0, RestPos.Num());
	for (int32 i = 0; i < RestPos.Num(); ++i)
	{
		if ((!PinnedMask.IsValidIndex(i) || PinnedMask[i] == 0) && RestPos[i].Z <= LowerCutoffZ)
		{
			LowerMask[i] = 1;
		}
	}

	GRecovery.bActive = true;
	GRecovery.bCompleted = false;
	GRecovery.TargetSimSec = FMath::Clamp(TargetSimSec, 0.4f, 4.0f);
	GRecovery.AccumSimSec = 0.0f;
	GRecovery.WeakComp = SkelComp;
	GRecovery.RestPositionsComp = MoveTemp(RestPos);
	GRecovery.IsPinnedVert = MoveTemp(PinnedMask);
	GRecovery.IsLowerDynamicVert = MoveTemp(LowerMask);

	FRecoverySample S0;
	S0.SimTimeSec = 0.0f;
	S0.SimDt = 0.0f;
	S0.PositionsComp = MoveTemp(Frame0Pos);
	S0.SeamDriftMm = SeamDriftMm;
	ComputeFlareStats(S0.PositionsComp, GRecovery.RestPositionsComp, GRecovery.IsLowerDynamicVert, PelvisComp, S0.FlareP95Cm, S0.FlareMaxCm);
	GRecovery.Samples.Add(MoveTemp(S0));

	GRecovery.TickerHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateLambda([](float DeltaTime) -> bool
		{
			if (!GRecovery.bActive || GRecovery.bCompleted)
			{
				GRecovery.TickerHandle.Reset();
				return false;
			}
			USkeletalMeshComponent* Comp = GRecovery.WeakComp.Get();
			if (!Comp || !IsValid(Comp))
			{
				GRecovery.bCompleted = true;
				GRecovery.TickerHandle.Reset();
				return false;
			}
			TArray<FVector3f> Pos;
			TArray<uint8> Pin;
			FVector Pelvis;
			float DriftMm = 0.0f;
			if (!ExtractLiveClothSimFrame(Comp, Pos, Pin, Pelvis, DriftMm) || Pos.Num() != GRecovery.RestPositionsComp.Num())
			{
				return true;
			}
			// Chaos Cloth clamps each tick to MaxDeltaTime = 1/30s (0.033333s) -> FPS-independent real sim clock!
			const float SimDt = FMath::Clamp(DeltaTime, 1e-4f, 1.0f / 30.0f);
			GRecovery.AccumSimSec += SimDt;

			FRecoverySample S;
			S.SimTimeSec = GRecovery.AccumSimSec;
			S.SimDt = SimDt;
			S.PositionsComp = MoveTemp(Pos);
			S.SeamDriftMm = DriftMm;
			ComputeFlareStats(S.PositionsComp, GRecovery.RestPositionsComp, GRecovery.IsLowerDynamicVert, Pelvis, S.FlareP95Cm, S.FlareMaxCm);
			GRecovery.Samples.Add(MoveTemp(S));

			if (GRecovery.AccumSimSec >= GRecovery.TargetSimSec)
			{
				GRecovery.bCompleted = true;
				GRecovery.TickerHandle.Reset();
				return false;
			}
			return true;
		}),
		0.0f);

	return true;
}

bool UMurimClothingAuditLibrary::IsClothRecoverySamplingComplete()
{
	return !MurimClothRecoveryInternal::GRecovery.bActive || MurimClothRecoveryInternal::GRecovery.bCompleted;
}

FMurimClothRecoveryReport UMurimClothingAuditLibrary::FinishClothRecoverySampling(
	float MinPeakFallSpeedCmPerSec,
	float MaxRecover85PctSimSec,
	float MaxFinalFlareP95Cm,
	float MaxAllowedSignFlipPct,
	const FString& OptionalSaveJsonPath)
{
	using namespace MurimClothStabilityInternal;
	using namespace MurimClothRecoveryInternal;

	if (GRecovery.TickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(GRecovery.TickerHandle);
		GRecovery.TickerHandle.Reset();
	}

	FMurimClothRecoveryReport Report;
	const int32 M = GRecovery.Samples.Num();
	if (M < 4)
	{
		Report.FailReason = FString::Printf(TEXT("INSUFFICIENT_RECOVERY_SAMPLES(%d)"), M);
		GRecovery.bActive = false;
		return Report;
	}

	const int32 N = GRecovery.RestPositionsComp.Num();
	Report.SimTickCount = M - 1;
	Report.TotalSimSec = GRecovery.Samples.Last().SimTimeSec;
	Report.InitialFlareP95Cm = GRecovery.Samples[0].FlareP95Cm;
	Report.FinalFlareP95Cm = GRecovery.Samples.Last().FlareP95Cm;
	Report.FinalFlareMaxCm = GRecovery.Samples.Last().FlareMaxCm;

	// Target flare threshold = drop 85% of excess above resting natural drape (~3.0cm) or reach <= MaxFinalFlareP95Cm
	const float RestBaselineCm = 3.0f;
	const float ExcessCm = FMath::Max(0.0f, Report.InitialFlareP95Cm - RestBaselineCm);
	const float TargetFlareCm = FMath::Max(MaxFinalFlareP95Cm, RestBaselineCm + ExcessCm * 0.15f);
	Report.TimeToRecover85PctSimSec = -1.0f;

	TArray<FVector3f> PrevDir;
	PrevDir.Init(FVector3f::ZeroVector, N);
	TArray<int32> FlipCounts;
	FlipCounts.Init(0, N);
	int32 LowerDynCount = 0;
	for (int32 i = 0; i < N; ++i)
	{
		if (GRecovery.IsLowerDynamicVert.IsValidIndex(i) && GRecovery.IsLowerDynamicVert[i] != 0) { ++LowerDynCount; }
	}

	// Track peak P90 falling speed across all ticks, recovery time, waist seam drift, and post-landing sign flips
	TArray<float> LastTickSpeeds;
	for (int32 f = 0; f < M; ++f)
	{
		const FRecoverySample& Cur = GRecovery.Samples[f];
		Report.WaistSeamMaxDriftMm = FMath::Max(Report.WaistSeamMaxDriftMm, Cur.SeamDriftMm);
		if (Report.TimeToRecover85PctSimSec < 0.0f && Cur.FlareP95Cm <= TargetFlareCm)
		{
			Report.TimeToRecover85PctSimSec = Cur.SimTimeSec;
		}
		if (f == 0) { continue; }

		const FRecoverySample& Prev = GRecovery.Samples[f - 1];
		const float SimDt = FMath::Max(1e-4f, Cur.SimDt);
		TArray<float> TickSpeeds;
		TickSpeeds.Reserve(LowerDynCount);

		const bool bInLateWindow = (Cur.SimTimeSec >= Report.TotalSimSec * 0.55f);
		for (int32 i = 0; i < N; ++i)
		{
			if (!GRecovery.IsLowerDynamicVert.IsValidIndex(i) || GRecovery.IsLowerDynamicVert[i] == 0) { continue; }
			const FVector3f Delta = Cur.PositionsComp[i] - Prev.PositionsComp[i];
			const float StepCm = Delta.Size();
			const float Spd = StepCm / SimDt;
			TickSpeeds.Add(Spd);

			if (bInLateWindow && StepCm >= 0.30f)
			{
				const FVector3f Dir = Delta / StepCm;
				if (!PrevDir[i].IsNearlyZero() && FVector3f::DotProduct(PrevDir[i], Dir) < -0.45f)
				{
					++FlipCounts[i];
				}
				PrevDir[i] = Dir;
			}
		}

		if (!TickSpeeds.IsEmpty())
		{
			TickSpeeds.Sort();
			const float P90Spd = TickSpeeds[FMath::Clamp((int32)(TickSpeeds.Num() * 0.90f), 0, TickSpeeds.Num() - 1)];
			if (P90Spd > Report.PeakFallSpeedCmPerSec)
			{
				Report.PeakFallSpeedCmPerSec = P90Spd;
			}
			if (f == M - 1)
			{
				LastTickSpeeds = MoveTemp(TickSpeeds);
			}
		}
	}

	if (!LastTickSpeeds.IsEmpty())
	{
		Report.FinalP95SpeedCmPerSec = LastTickSpeeds[FMath::Clamp((int32)(LastTickSpeeds.Num() * 0.95f), 0, LastTickSpeeds.Num() - 1)];
	}

	int32 FlipVerts = 0;
	for (int32 i = 0; i < N; ++i)
	{
		if (FlipCounts[i] >= 3) { ++FlipVerts; }
	}
	Report.SignFlipPct = (LowerDynCount > 0) ? (100.0f * (float)FlipVerts / (float)LowerDynCount) : 0.0f;

	TArray<FString> Reasons;
	if (Report.InitialFlareP95Cm < 6.0f)
	{
		Reasons.Add(FString::Printf(TEXT("TEST_POSE_DID_NOT_FLARE_SKIRT(init=%.1fcm<6.0cm)"), Report.InitialFlareP95Cm));
	}
	if (Report.PeakFallSpeedCmPerSec < MinPeakFallSpeedCmPerSec)
	{
		Reasons.Add(FString::Printf(TEXT("SLOWMO_OVERDAMPED_FALL(peak=%.1f<%.1fcm/s)"), Report.PeakFallSpeedCmPerSec, MinPeakFallSpeedCmPerSec));
	}
	if (Report.TimeToRecover85PctSimSec < 0.0f || Report.TimeToRecover85PctSimSec > MaxRecover85PctSimSec)
	{
		Reasons.Add(FString::Printf(TEXT("SLOW_RECOVERY_OR_STUCK_FLAP(t85=%.2fs>%.2fs,finalP95=%.1fcm)"),
			Report.TimeToRecover85PctSimSec, MaxRecover85PctSimSec, Report.FinalFlareP95Cm));
	}
	if (Report.FinalFlareP95Cm > MaxFinalFlareP95Cm)
	{
		Reasons.Add(FString::Printf(TEXT("STUCK_FLOATING_FLAP(finalP95=%.1f>%.1fcm)"), Report.FinalFlareP95Cm, MaxFinalFlareP95Cm));
	}
	if (Report.SignFlipPct > MaxAllowedSignFlipPct)
	{
		Reasons.Add(FString::Printf(TEXT("POST_LANDING_FLICKER(%.1f%%>%.1f%%)"), Report.SignFlipPct, MaxAllowedSignFlipPct));
	}
	if (Report.WaistSeamMaxDriftMm > 1.0f)
	{
		Reasons.Add(FString::Printf(TEXT("WAIST_SEAM_DRIFT(%.2fmm>1.0mm)"), Report.WaistSeamMaxDriftMm));
	}

	Report.bPassed = Reasons.IsEmpty();
	Report.FailReason = FString::Join(Reasons, TEXT(" | "));

	FString J;
	J += TEXT("{\n");
	J += FString::Printf(TEXT("  \"passed\": %s,\n"), Report.bPassed ? TEXT("true") : TEXT("false"));
	J += FString::Printf(TEXT("  \"sim_ticks\": %d,\n"), Report.SimTickCount);
	J += FString::Printf(TEXT("  \"total_sim_sec\": %.3f,\n"), Report.TotalSimSec);
	J += FString::Printf(TEXT("  \"initial_flare_p95_cm\": %.2f,\n"), Report.InitialFlareP95Cm);
	J += FString::Printf(TEXT("  \"final_flare_p95_cm\": %.2f,\n"), Report.FinalFlareP95Cm);
	J += FString::Printf(TEXT("  \"final_flare_max_cm\": %.2f,\n"), Report.FinalFlareMaxCm);
	J += FString::Printf(TEXT("  \"peak_fall_speed_cms\": %.2f,\n"), Report.PeakFallSpeedCmPerSec);
	J += FString::Printf(TEXT("  \"time_to_recover_85pct_sim_sec\": %.3f,\n"), Report.TimeToRecover85PctSimSec);
	J += FString::Printf(TEXT("  \"final_p95_speed_cms\": %.2f,\n"), Report.FinalP95SpeedCmPerSec);
	J += FString::Printf(TEXT("  \"sign_flip_pct\": %.2f,\n"), Report.SignFlipPct);
	J += FString::Printf(TEXT("  \"waist_seam_max_drift_mm\": %.3f,\n"), Report.WaistSeamMaxDriftMm);
	J += FString::Printf(TEXT("  \"fail_reason\": \"%s\"\n"), *EscapeJson(Report.FailReason));
	J += TEXT("}\n");
	Report.JsonReport = J;

	if (!OptionalSaveJsonPath.IsEmpty())
	{
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(OptionalSaveJsonPath), true);
		FFileHelper::SaveStringToFile(Report.JsonReport, *OptionalSaveJsonPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}

	GRecovery.bActive = false;
	return Report;
}

FString UMurimClothingAuditLibrary::GetActiveClothDiagnosticsJson(USkeletalMeshComponent* SkelComp)
{
	using namespace MurimClothStabilityInternal;
	if (!SkelComp || !SkelComp->GetSkeletalMeshAsset())
	{
		return TEXT("{\"ok\":false,\"error\":\"null_skel_comp\"}");
	}
	USkeletalMesh* Mesh = SkelComp->GetSkeletalMeshAsset();
	UClothingAssetCommon* ClothAsset = nullptr;
	for (UClothingAssetBase* Base : Mesh->GetMeshClothingAssets())
	{
		if (UClothingAssetCommon* Common = Cast<UClothingAssetCommon>(Base))
		{
			ClothAsset = Common;
			break;
		}
	}
	if (!ClothAsset)
	{
		return TEXT("{\"ok\":false,\"error\":\"no_cloth_asset\"}");
	}

	float Density = 0.0f, Bending = 0.0f, Area = 0.0f, Edge = 0.0f, Drag = 0.0f, Lift = 0.0f;
	float Damping = 0.0f, LocalDamping = 0.0f, GravityScale = 1.0f, SelfColThick = 0.0f;
	bool bSelfCol = false, bPointWind = false;
	if (const UChaosClothConfig* Cfg = ClothAsset->GetClothConfig<UChaosClothConfig>())
	{
		Density = Cfg->Density;
		Bending = Cfg->BendingStiffnessWeighted.Low;
		Area = Cfg->AreaStiffnessWeighted.Low;
		Edge = Cfg->EdgeStiffnessWeighted.Low;
		Drag = Cfg->Drag.Low;
		Lift = Cfg->Lift.Low;
		Damping = Cfg->DampingCoefficient;
		LocalDamping = Cfg->LocalDampingCoefficient;
		GravityScale = Cfg->GravityScale;
		bSelfCol = Cfg->bUseSelfCollisions;
		SelfColThick = Cfg->SelfCollisionThickness;
		bPointWind = Cfg->bUsePointBasedWindModel;
	}

	int32 TotalCapsules = 0;
	TArray<FString> BoneNames;
	if (UPhysicsAsset* PA = ClothAsset->PhysicsAsset)
	{
		for (const USkeletalBodySetup* BS : PA->SkeletalBodySetups)
		{
			if (!BS) { continue; }
			const int32 Cnt = BS->AggGeom.TaperedCapsuleElems.Num() + BS->AggGeom.SphylElems.Num();
			if (Cnt > 0)
			{
				TotalCapsules += Cnt;
				BoneNames.Add(FString::Printf(TEXT("\"%s\""), *EscapeJson(BS->BoneName.ToString())));
			}
		}
	}

	// Sample live simulated cloth vertex centroid, max extent from pelvis, and NaN count
	FVector Centroid(0.0, 0.0, 0.0);
	int32 SimVerts = 0;
	int32 NanVerts = 0;
	float MaxExtentCm = 0.0f;
	const FVector PelvisComp = SkelComp->GetBoneTransform(FName(TEXT("pelvis")), RTS_Component).GetLocation();
	const TMap<int32, FClothSimulData>& SimMap = SkelComp->GetCurrentClothingData_AnyThread();
	for (const TPair<int32, FClothSimulData>& Pair : SimMap)
	{
		const FClothSimulData& Data = Pair.Value;
		const FTransform SimToComp = Data.ComponentRelativeTransform;
		for (const FVector3f& P : Data.Positions)
		{
			if (!FMath::IsFinite(P.X) || !FMath::IsFinite(P.Y) || !FMath::IsFinite(P.Z))
			{
				++NanVerts;
				continue;
			}
			const FVector CompP = SimToComp.TransformPosition((FVector)P);
			Centroid += CompP;
			++SimVerts;
			MaxExtentCm = FMath::Max(MaxExtentCm, (float)FVector::Dist(CompP, PelvisComp));
		}
		if (SimVerts > 0) { break; }
	}
	if (SimVerts > 0)
	{
		Centroid /= (double)SimVerts;
	}

	FString J;
	J += TEXT("{");
	J += TEXT("\"ok\":true,");
	J += FString::Printf(TEXT("\"asset\":\"%s\","), *EscapeJson(ClothAsset->GetName()));
	J += FString::Printf(TEXT("\"density\":%.3f,\"bending\":%.4f,\"area\":%.3f,\"edge\":%.3f,"), Density, Bending, Area, Edge);
	J += FString::Printf(TEXT("\"drag\":%.4f,\"lift\":%.4f,\"damping\":%.4f,\"local_damping\":%.4f,\"gravity_scale\":%.3f,"), Drag, Lift, Damping, LocalDamping, GravityScale);
	J += FString::Printf(TEXT("\"self_collision\":%s,\"self_collision_thickness\":%.3f,\"point_based_wind\":%s,"),
		bSelfCol ? TEXT("true") : TEXT("false"), SelfColThick, bPointWind ? TEXT("true") : TEXT("false"));
	J += FString::Printf(TEXT("\"total_capsules\":%d,\"capsule_bones\":[%s],"), TotalCapsules, *FString::Join(BoneNames, TEXT(",")));
	J += FString::Printf(TEXT("\"sim_verts\":%d,\"nan_verts\":%d,\"max_extent_cm\":%.2f,"), SimVerts, NanVerts, MaxExtentCm);
	J += FString::Printf(TEXT("\"centroid_comp_cm\":[%.2f,%.2f,%.2f],\"sim_physics\":%s"),
		Centroid.X, Centroid.Y, Centroid.Z, SkelComp->IsSimulatingPhysics() ? TEXT("true") : TEXT("false"));
	J += TEXT("}");
	return J;
}

bool UMurimClothingAuditLibrary::SetTemporaryWindSource(
	UObject* WorldContextObject,
	FRotator WindDirection,
	float Strength,
	float Speed)
{
	using namespace MurimClothStabilityInternal;
	if (AWindDirectionalSource* Existing = GTempWindActor.Get())
	{
		if (IsValid(Existing))
		{
			Existing->Destroy();
		}
		GTempWindActor.Reset();
	}
	if (Strength <= 0.0f)
	{
		return true;
	}
	UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	if (!World)
	{
		return false;
	}
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AWindDirectionalSource* Wind = World->SpawnActor<AWindDirectionalSource>(FVector(0.0, 0.0, 150.0), WindDirection, SP);
	if (!Wind || !Wind->GetComponent())
	{
		return false;
	}
	UWindDirectionalSourceComponent* WC = Wind->GetComponent();
	WC->SetStrength(Strength);
	WC->SetSpeed(Speed);
	WC->SetMinimumGustAmount(0.8f);
	WC->SetMaximumGustAmount(1.6f);
	WC->MarkRenderStateDirty();
	GTempWindActor = Wind;
	return true;
}

AActor* UMurimClothingAuditLibrary::SpawnMutableTestNpc(
	UObject* WorldContextObject,
	UCustomizableObject* CustomizableObject,
	FVector Location,
	FRotator Rotation,
	float PhysiqueFat,
	float PhysiqueMuscle,
	FLinearColor DyePrimary,
	float DyeStrength,
	UAnimSequenceBase* OptionalAnim)
{
	using namespace MurimClothStabilityInternal;
	UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	if (!World || !CustomizableObject || !CustomizableObject->IsCompiled())
	{
		return nullptr;
	}

	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ASkeletalMeshActor* Npc = World->SpawnActor<ASkeletalMeshActor>(Location, Rotation, SP);
	if (!Npc || !Npc->GetSkeletalMeshComponent())
	{
		return nullptr;
	}
	USkeletalMeshComponent* SC = Npc->GetSkeletalMeshComponent();
	SC->SetMobility(EComponentMobility::Movable);

	UCustomizableSkeletalComponent* MutComp = NewObject<UCustomizableSkeletalComponent>(Npc, TEXT("Body_CSK"));
	Npc->AddInstanceComponent(MutComp);
	MutComp->AttachToComponent(SC, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	MutComp->RegisterComponent();
	MutComp->SetComponentName(FName(TEXT("Body")));

	UCustomizableObjectInstance* COI = CustomizableObject->CreateInstance();
	if (!COI)
	{
		Npc->Destroy();
		return nullptr;
	}
	COI->SetCurrentState(TEXT("Outfit"));
	if (CustomizableObject->ContainsParameter(TEXT("DyePrimaryRGB")))
	{
		COI->SetColorParameterSelectedOption(TEXT("DyePrimaryRGB"), DyePrimary);
	}
	if (CustomizableObject->ContainsParameter(TEXT("DyeStrength")))
	{
		COI->SetFloatParameterSelectedOption(TEXT("DyeStrength"), DyeStrength);
	}
	UMurimMutableTestLibrary::SetMurimPhysiqueOnInstance(COI, PhysiqueFat, PhysiqueMuscle, false);

	MutComp->SetCustomizableObjectInstance(COI);

	UMurimClothSyncComponent* SyncComp = NewObject<UMurimClothSyncComponent>(Npc, TEXT("MurimClothSyncComp"));
	SyncComp->BodyComponentName = NAME_None;
	SyncComp->MutableComponentName = NAME_None;
	Npc->AddInstanceComponent(SyncComp);
	SyncComp->RegisterComponent();

	MutComp->UpdateSkeletalMeshAsync(true);

	if (OptionalAnim)
	{
		SC->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		SC->SetAnimation(OptionalAnim);
		SC->Play(true);
	}

	GTempMutableNpcs.Add(Npc);
	return Npc;
}

int32 UMurimClothingAuditLibrary::DestroyMutableTestNpcs(UObject* WorldContextObject)
{
	using namespace MurimClothStabilityInternal;
	int32 Destroyed = 0;
	for (TWeakObjectPtr<AActor>& WeakA : GTempMutableNpcs)
	{
		if (AActor* Act = WeakA.Get())
		{
			if (IsValid(Act))
			{
				Act->Destroy();
				++Destroyed;
			}
		}
	}
	GTempMutableNpcs.Reset();
	return Destroyed;
}

FString UMurimClothingAuditLibrary::MeasureNeckSeamGapMmJson(USkeletalMeshComponent* SkelComp)
{
	if (!SkelComp || !SkelComp->GetSkeletalMeshAsset())
	{
		return TEXT("{\"ok\":false,\"error\":\"null_skel_comp\"}");
	}
	USkeletalMesh* Mesh = SkelComp->GetSkeletalMeshAsset();
	FSkeletalMeshRenderData* RD = Mesh->GetResourceForRendering();
	if (!RD || RD->LODRenderData.IsEmpty())
	{
		return TEXT("{\"ok\":false,\"error\":\"no_render_data\"}");
	}
	const FSkeletalMeshLODRenderData& LOD0 = RD->LODRenderData[0];
	const FPositionVertexBuffer& PosVB = LOD0.StaticVertexBuffers.PositionVertexBuffer;
	const FSkinWeightVertexBuffer& SkinVB = LOD0.SkinWeightVertexBuffer;
	if (!PosVB.GetAllowCPUAccess() || PosVB.GetNumVertices() == 0)
	{
		return TEXT("{\"ok\":false,\"error\":\"no_cpu_access\"}");
	}

	// Build live component-space bone skinning matrices from current posed SkeletalMeshComponent
	const FReferenceSkeleton& RefSkel = Mesh->GetRefSkeleton();
	const int32 NumBones = RefSkel.GetNum();
	const TArray<FMatrix44f>& RefBasesInv = Mesh->GetRefBasesInvMatrix();
	const TArray<FTransform>& CompTransforms = SkelComp->GetComponentSpaceTransforms();
	if (CompTransforms.Num() < NumBones || RefBasesInv.Num() < NumBones)
	{
		return TEXT("{\"ok\":false,\"error\":\"bone_transforms_unavailable\"}");
	}
	TArray<FMatrix44f> SkinMats;
	SkinMats.SetNumUninitialized(NumBones);
	for (int32 b = 0; b < NumBones; ++b)
	{
		SkinMats[b] = RefBasesInv[b] * (FMatrix44f)CompTransforms[b].ToMatrixWithScale();
	}

	const int32 NeckIdx = RefSkel.FindBoneIndex(TEXT("neck_01"));
	const FVector NeckPosComp = (NeckIdx != INDEX_NONE) ? CompTransforms[NeckIdx].GetLocation() : FVector(0.0, 0.0, 150.0);
	const int32 MaxInf = FMath::Min<int32>((int32)SkinVB.GetMaxBoneInfluences(), MAX_TOTAL_INFLUENCES);

	auto EvalSkinnedPos = [&](const FSkelMeshRenderSection& Sec, uint32 GIdx) -> FVector3f
	{
		const FVector3f RestP = PosVB.VertexPosition(GIdx);
		const FSkinWeightInfo WI = SkinVB.GetVertexSkinWeights(GIdx);
		FVector3f OutP = FVector3f::ZeroVector;
		float SumW = 0.0f;
		for (int32 k = 0; k < MaxInf; ++k)
		{
			const uint16 RawW = WI.InfluenceWeights[k];
			if (RawW == 0) { continue; }
			const uint16 LocalB = WI.InfluenceBones[k];
			if (!Sec.BoneMap.IsValidIndex(LocalB)) { continue; }
			const int32 SkelB = (int32)Sec.BoneMap[LocalB];
			if (SkelB < 0 || SkelB >= NumBones) { continue; }
			const float W = (float)RawW / 65535.0f;
			OutP += SkinMats[SkelB].TransformPosition(RestP) * W;
			SumW += W;
		}
		return (SumW > 1e-4f) ? (OutP / SumW) : RestP;
	};

	// Collect exact OPEN BOUNDARY vertices of HeadSkin (edges shared by only 1 triangle in HeadSkin) near neck_01,
	// and all posed BodySkin vertices near neck_01 — guarantees exact seam-ring measurement & catches real seam tears!
	TArray<FVector3f> HeadSeamBoundary;
	TArray<FVector3f> BodyBand;
	const float BandRadCm = 13.0f;
	const FRawStaticIndexBuffer16or32Interface* IndexBuf = LOD0.MultiSizeIndexContainer.GetIndexBuffer();

	for (const FSkelMeshRenderSection& Sec : LOD0.RenderSections)
	{
		if (!Mesh->GetMaterials().IsValidIndex(Sec.MaterialIndex)) { continue; }
		UMaterialInterface* MI = Mesh->GetMaterials()[Sec.MaterialIndex].MaterialInterface;
		if (!MI) { continue; }
		FString MName = MI->GetName();
		for (UMaterialInstance* CurMI = Cast<UMaterialInstance>(MI); CurMI && CurMI->Parent; CurMI = Cast<UMaterialInstance>(CurMI->Parent))
		{
			MName += TEXT("|") + CurMI->Parent->GetName();
		}
		const bool bIsHead = MName.Contains(TEXT("HeadSkin"), ESearchCase::IgnoreCase);
		const bool bIsBody = MName.Contains(TEXT("BodySkin"), ESearchCase::IgnoreCase);
		if (!bIsHead && !bIsBody) { continue; }

		if (bIsBody)
		{
			for (uint32 i = 0; i < Sec.NumVertices; ++i)
			{
				const uint32 GIdx = Sec.BaseVertexIndex + i;
				if (GIdx >= PosVB.GetNumVertices()) { continue; }
				const FVector3f P = EvalSkinnedPos(Sec, GIdx);
				if (FVector::Dist((FVector)P, NeckPosComp) <= BandRadCm)
				{
					BodyBand.Add(P);
				}
			}
		}
		else if (bIsHead && IndexBuf)
		{
			// Weld coincident UV-split vertices in rest space (0.05mm grid) to find true geometric boundary edges
			TMap<FIntVector, uint32> PosWeld;
			TArray<uint32> VertToWeld;
			VertToWeld.SetNumUninitialized(Sec.NumVertices);
			for (uint32 i = 0; i < Sec.NumVertices; ++i)
			{
				const FVector3f RP = PosVB.VertexPosition(Sec.BaseVertexIndex + i);
				const FIntVector Key(FMath::RoundToInt(RP.X * 200.0f), FMath::RoundToInt(RP.Y * 200.0f), FMath::RoundToInt(RP.Z * 200.0f));
				uint32& WId = PosWeld.FindOrAdd(Key, MAX_uint32);
				if (WId == MAX_uint32) { WId = i; }
				VertToWeld[i] = WId;
			}
			TMap<uint64, int32> EdgeCnt;
			for (uint32 t = 0; t < Sec.NumTriangles; ++t)
			{
				const uint32 BaseI = Sec.BaseIndex + t * 3;
				const uint32 V[3] = {
					IndexBuf->Get(BaseI + 0) - Sec.BaseVertexIndex,
					IndexBuf->Get(BaseI + 1) - Sec.BaseVertexIndex,
					IndexBuf->Get(BaseI + 2) - Sec.BaseVertexIndex,
				};
				if (V[0] >= Sec.NumVertices || V[1] >= Sec.NumVertices || V[2] >= Sec.NumVertices) { continue; }
				for (int32 e = 0; e < 3; ++e)
				{
					const uint32 A = VertToWeld[V[e]];
					const uint32 B = VertToWeld[V[(e + 1) % 3]];
					if (A == B) { continue; }
					const uint64 EK = ((uint64)FMath::Min(A, B) << 32) | (uint64)FMath::Max(A, B);
					EdgeCnt.FindOrAdd(EK) += 1;
				}
			}
			TSet<uint32> BndWeldIds;
			for (const TPair<uint64, int32>& KV : EdgeCnt)
			{
				if (KV.Value == 1)
				{
					BndWeldIds.Add((uint32)(KV.Key >> 32));
					BndWeldIds.Add((uint32)(KV.Key & 0xFFFFFFFFu));
				}
			}
			for (uint32 LocalIdx : BndWeldIds)
			{
				const FVector3f P = EvalSkinnedPos(Sec, Sec.BaseVertexIndex + LocalIdx);
				// Exclude eye/mouth openings far above neck_01; capture full 360-deg HeadSkin/BodySkin neck seam loop!
				if (P.Z <= (float)NeckPosComp.Z + 10.0f && FVector::Dist((FVector)P, NeckPosComp) <= BandRadCm)
				{
					HeadSeamBoundary.Add(P);
				}
			}
		}
	}

	if (HeadSeamBoundary.IsEmpty() || BodyBand.IsEmpty())
	{
		return FString::Printf(TEXT("{\"ok\":false,\"head_seam_verts\":%d,\"body_band\":%d}"), HeadSeamBoundary.Num(), BodyBand.Num());
	}

	TArray<float> PairDistsMm;
	PairDistsMm.Reserve(HeadSeamBoundary.Num());
	for (const FVector3f& HP : HeadSeamBoundary)
	{
		float BestSq = 1e12f;
		for (const FVector3f& BP : BodyBand)
		{
			const float D2 = FVector3f::DistSquared(HP, BP);
			if (D2 < BestSq) { BestSq = D2; }
		}
		PairDistsMm.Add(FMath::Sqrt(BestSq) * 10.0f);
	}
	PairDistsMm.Sort();
	const int32 N = PairDistsMm.Num();
	const float MedMm = PairDistsMm[N / 2];
	const float P95Mm = PairDistsMm[FMath::Clamp((int32)(N * 0.95f), 0, N - 1)];
	const float MinMm = PairDistsMm[0];
	const bool bPassed = (MedMm <= 0.6f) && (P95Mm <= 1.5f) && (N >= 16);

	return FString::Printf(
		TEXT("{\"ok\":true,\"passed\":%s,\"paired_verts\":%d,\"min_gap_mm\":%.3f,\"median_gap_mm\":%.3f,\"p95_gap_mm\":%.3f,\"neck_comp_cm\":[%.1f,%.1f,%.1f]}"),
		bPassed ? TEXT("true") : TEXT("false"), N, MinMm, MedMm, P95Mm,
		NeckPosComp.X, NeckPosComp.Y, NeckPosComp.Z);
}

bool UMurimClothingAuditLibrary::StartFrameHitchProfiler()
{
	using namespace MurimClothStabilityInternal;
	if (GHitchProfilerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(GHitchProfilerHandle);
		GHitchProfilerHandle.Reset();
	}
	GHitchFrameMs.Reset();
	GHitchFrameMs.Reserve(512);
	GHitchLastTickSec = FPlatformTime::Seconds();
	GHitchProfilerHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateLambda([](float) -> bool
		{
			const double Now = FPlatformTime::Seconds();
			const float DtMs = (float)((Now - GHitchLastTickSec) * 1000.0);
			GHitchLastTickSec = Now;
			if (DtMs > 0.1f && DtMs < 5000.0f)
			{
				GHitchFrameMs.Add(DtMs);
			}
			return true;
		}),
		0.0f);
	return true;
}

FString UMurimClothingAuditLibrary::StopFrameHitchProfilerJson()
{
	using namespace MurimClothStabilityInternal;
	if (GHitchProfilerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(GHitchProfilerHandle);
		GHitchProfilerHandle.Reset();
	}
	const int32 N = GHitchFrameMs.Num();
	if (N == 0)
	{
		return TEXT("{\"ok\":false,\"frames\":0}");
	}
	float Sum = 0.0f, MaxMs = 0.0f;
	int32 Gt33 = 0, Gt50 = 0;
	for (float V : GHitchFrameMs)
	{
		Sum += V;
		if (V > MaxMs) { MaxMs = V; }
		if (V > 33.3f) { ++Gt33; }
		if (V > 50.0f) { ++Gt50; }
	}
	TArray<float> Sorted = GHitchFrameMs;
	Sorted.Sort();
	const float MedMs = Sorted[N / 2];
	const float P95Ms = Sorted[FMath::Clamp((int32)(N * 0.95f), 0, N - 1)];
	return FString::Printf(
		TEXT("{\"ok\":true,\"frames\":%d,\"mean_ms\":%.2f,\"median_ms\":%.2f,\"p95_ms\":%.2f,\"max_frame_ms\":%.2f,\"hitch_gt33ms\":%d,\"hitch_gt50ms\":%d}"),
		N, Sum / (float)N, MedMs, P95Ms, MaxMs, Gt33, Gt50);
}
