// High-level orchestrator synchronizing Chaos Cloth sim mesh, capsules & GPU cloth buffer to reshaped Mutable mesh.
#include "MurimMutableTestLibrary.h"
#include "Mutable/MurimClothCapsuleSolver.h"
#include "Mutable/MurimClothReshapeInternal.h"

#include "ChaosCloth/ChaosClothConfig.h"
#include "ClothLODData.h"
#include "ClothingAsset.h"
#include "ComponentRecreateRenderStateContext.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Rendering/SkeletalMeshVertexClothBuffer.h"
#include "Rendering/SkinWeightVertexBuffer.h"
#include "RenderingThread.h"

DEFINE_LOG_CATEGORY_STATIC(LogMurimClothReshape, Log, All);

static void UploadRebuiltClothVertexBuffer(
	USkeletalMeshComponent* SkeletalMeshComponent,
	FSkeletalMeshLODRenderData& LOD0,
	TArray<TPair<int32, TArray<FMeshToMeshVertData>>>& PendingSectionMappings)
{
	FComponentRecreateRenderStateContext RecreateRenderState(SkeletalMeshComponent);
	for (TPair<int32, TArray<FMeshToMeshVertData>>& Pair : PendingSectionMappings)
	{
		FSkelMeshRenderSection& Sec = LOD0.RenderSections[Pair.Key];
		Sec.ClothMappingDataLODs.SetNum(1);
		Sec.ClothMappingDataLODs[0] = MoveTemp(Pair.Value);
	}

	TArray<FMeshToMeshVertData> AllMappingData;
	TArray<FClothBufferIndexMapping> AllIndexMapping;
	AllIndexMapping.Reserve(LOD0.RenderSections.Num());
	for (const FSkelMeshRenderSection& Sec : LOD0.RenderSections)
	{
		if (!Sec.ClothMappingDataLODs.IsEmpty() && !Sec.ClothMappingDataLODs[0].IsEmpty())
		{
			AllIndexMapping.Add({ Sec.BaseVertexIndex, (uint32)AllMappingData.Num(), (uint32)Sec.ClothMappingDataLODs[0].Num() });
			for (const TArray<FMeshToMeshVertData>& LodMap : Sec.ClothMappingDataLODs) { AllMappingData.Append(LodMap); }
		}
		else { AllIndexMapping.Add({ 0, 0, 0 }); }
	}

	FSkeletalMeshVertexClothBuffer* ClothVB = &LOD0.ClothVertexBuffer;
	ENQUEUE_RENDER_COMMAND(MurimRebuildClothVertexBuffer)(
		[ClothVB, MappingCopy = MoveTemp(AllMappingData), IndexCopy = MoveTemp(AllIndexMapping)](FRHICommandListImmediate& RHICmdList)
		{
			ClothVB->ReleaseResource();
			ClothVB->Init(MappingCopy, IndexCopy);
			ClothVB->InitResource(RHICmdList);
		});
	FlushRenderingCommands();
}

bool UMurimMutableTestLibrary::SyncClothToReshapedMutableMesh(USkeletalMeshComponent* SkeletalMeshComponent)
{
	using namespace MurimClothReshape;
	if (!SkeletalMeshComponent) { return false; }
	USkeletalMesh* SkelMesh = SkeletalMeshComponent->GetSkeletalMeshAsset();
	if (!SkelMesh) { return false; }
	FSkeletalMeshRenderData* RenderData = SkelMesh->GetResourceForRendering();
	if (!RenderData || RenderData->LODRenderData.IsEmpty()) { return false; }

	SkeletalMeshComponent->WaitForExistingParallelClothSimulation_GameThread();

	FSkeletalMeshLODRenderData& LOD0 = RenderData->LODRenderData[0];
	const FPositionVertexBuffer& PosVB = LOD0.StaticVertexBuffers.PositionVertexBuffer;
	const uint32 TotalVBVerts = PosVB.GetNumVertices();
	if (TotalVBVerts == 0 || !PosVB.GetAllowCPUAccess())
	{
		UE_LOG(LogMurimClothReshape, Error, TEXT("SyncClothToReshapedMutableMesh: LOD0 PosVB has no CPU access on '%s'!"), *SkelMesh->GetName());
		return false;
	}
	const FSkinWeightVertexBuffer& SkinWeightBuf = LOD0.SkinWeightVertexBuffer;
	const int32 MaxSkinInf = FMath::Min<int32>((int32)SkinWeightBuf.GetMaxBoneInfluences(), MAX_TOTAL_INFLUENCES);
	const FClothRuntimeCVars CVars = ReadRuntimeCVars();

	TMap<FIntVector, TArray<MurimClothProxyBuilder::FTorsoRigidSample>> RigidGrid;
	int32 RigidSampleCount = 0;
	for (const FSkelMeshRenderSection& OtherSec : LOD0.RenderSections)
	{
		if (!MurimClothCapsuleSolver::IsTorsoRigidSection(SkelMesh, OtherSec)) { continue; }
		for (uint32 LocalIdx = 0; LocalIdx < OtherSec.NumVertices; ++LocalIdx)
		{
			const uint32 GIdx = OtherSec.BaseVertexIndex + LocalIdx;
			if (GIdx >= TotalVBVerts) { continue; }
			const FVector3f RP = PosVB.VertexPosition(GIdx);
			RigidGrid.FindOrAdd(FIntVector(FMath::FloorToInt(RP.X), FMath::FloorToInt(RP.Y), FMath::FloorToInt(RP.Z))).Add({ RP, GIdx, &OtherSec });
			++RigidSampleCount;
		}
	}

	bool bAnyUpdated = false;
	TArray<TPair<int32, TArray<FMeshToMeshVertData>>> PendingSectionMappings;

	for (int32 SecIdx = 0; SecIdx < LOD0.RenderSections.Num(); ++SecIdx)
	{
		FSkelMeshRenderSection& Sec = LOD0.RenderSections[SecIdx];
		if (!Sec.HasClothingData() || Sec.ClothMappingDataLODs.IsEmpty()) { continue; }
		UClothingAssetCommon* ClothAsset = Cast<UClothingAssetCommon>(SkelMesh->GetClothingAsset(Sec.ClothingData.AssetGuid));
		if (!ClothAsset) { continue; }

		if (ClothAsset->GetOuter() != SkelMesh)
		{
			if (UClothingAssetCommon* ClonedCloth = DuplicateObject<UClothingAssetCommon>(ClothAsset, SkelMesh))
			{
				for (TObjectPtr<UClothingAssetBase>& Entry : SkelMesh->GetMeshClothingAssets())
				{
					if (Entry == ClothAsset) { Entry = ClonedCloth; break; }
				}
				ClothAsset = ClonedCloth;
			}
		}
		if (!ClothAsset->LodData.IsValidIndex(Sec.ClothingData.AssetLodIndex)) { continue; }

		FClothPhysicalMeshData& PhysMesh = ClothAsset->LodData[Sec.ClothingData.AssetLodIndex].PhysicalMeshData;
		const TArray<FMeshToMeshVertData>& ExistingMapData = Sec.ClothMappingDataLODs[0];
		const int32 ExistingNumClothInf = (Sec.NumVertices > 0) ? FMath::Max(1, ExistingMapData.Num() / (int32)Sec.NumVertices) : 1;

		MurimClothProxyBuilder::FClothProxyBuildResult ProxyRes;
		const bool bNeedsRebuild = CVars.bUseProxySimMesh || (PhysMesh.Vertices.Num() < (int32)Sec.NumVertices / 2);
		const bool bBuiltFromProxy = bNeedsRebuild && MurimClothProxyBuilder::BuildProxyFromRenderSection(
			SkelMesh, LOD0, Sec, RigidGrid, RigidSampleCount, CVars.bUseProxySimMesh, CVars.TargetProxyVerts, ProxyRes);

		int32 NumSimVerts = PhysMesh.Vertices.Num(), UpdatedVerts = 0, UnmappedRenderVerts = 0;
		TArray<uint32> SimToRenderVert;
		FSeamAndGeodesicState SeamState;

		if (bBuiltFromProxy)
		{
			PhysMesh.Vertices = ProxyRes.SimPositions;
			PhysMesh.Indices = ProxyRes.SimIndices;
			NumSimVerts = PhysMesh.Vertices.Num();
			PhysMesh.BoneData.SetNumZeroed(NumSimVerts);
			UpdatedVerts = NumSimVerts;
			SimToRenderVert = MoveTemp(ProxyRes.SimToRenderVert);
			SeamState.IsSeamPinned = MoveTemp(ProxyRes.SimIsSeamPinned);
			SeamState.MatchedRigidGIdx = MoveTemp(ProxyRes.SimMatchedRigidGIdx);
			SeamState.MatchedRigidSec = MoveTemp(ProxyRes.SimMatchedRigidSec);
			SeamState.SeamMatchedCount = ProxyRes.SeamMatchedCount;
			SeamState.TotalSeamPinned = ProxyRes.TotalSeamPinned;
			SeamState.NumBoundaryVerts = ProxyRes.NumBoundaryVerts;
			SeamState.BndHist05 = ProxyRes.BndHist05; SeamState.BndHist20 = ProxyRes.BndHist20; SeamState.BndHist45 = ProxyRes.BndHist45;
			SeamState.MinSeamZ = ProxyRes.MinSeamZ; SeamState.MaxSeamZ = ProxyRes.MaxSeamZ;
		}
		else
		{
			if (NumSimVerts <= 0 || ExistingMapData.Num() < (int32)Sec.NumVertices * ExistingNumClothInf) { continue; }
			TArray<FVector3f> ExactPos, FallbackPos;
			ExactPos.Init(FVector3f::ZeroVector, NumSimVerts);
			FallbackPos.Init(FVector3f::ZeroVector, NumSimVerts);
			TArray<int32> ExactCount; ExactCount.Init(0, NumSimVerts);
			TArray<float> FallbackW;  FallbackW.Init(0.0f, NumSimVerts);
			SimToRenderVert.Init(INDEX_NONE, NumSimVerts);

			for (uint32 LocalIdx = 0; LocalIdx < Sec.NumVertices; ++LocalIdx)
			{
				const uint32 GlobalIdx = Sec.BaseVertexIndex + LocalIdx;
				if (GlobalIdx >= TotalVBVerts) { continue; }
				const FVector3f ReshapedPos = PosVB.VertexPosition(GlobalIdx);
				const FMeshToMeshVertData& M = ExistingMapData[LocalIdx * ExistingNumClothInf];
				if (M.SourceMeshVertIndices[3] >= 65535) { ++UnmappedRenderVerts; }
				const float Bary[3] = { M.PositionBaryCoordsAndDist.X, M.PositionBaryCoordsAndDist.Y, M.PositionBaryCoordsAndDist.Z };
				for (int32 k = 0; k < 3; ++k)
				{
					const int32 SimIdx = (int32)M.SourceMeshVertIndices[k];
					if (SimIdx < 0 || SimIdx >= NumSimVerts) { continue; }
					if (Bary[k] >= 0.95f) { ExactPos[SimIdx] += ReshapedPos; ExactCount[SimIdx] += 1; }
					else if (Bary[k] > 0.01f) { FallbackPos[SimIdx] += ReshapedPos * Bary[k]; FallbackW[SimIdx] += Bary[k]; }
					if (Bary[k] > 0.01f && SimToRenderVert[SimIdx] == (uint32)INDEX_NONE) { SimToRenderVert[SimIdx] = GlobalIdx; }
				}
			}
			for (int32 i = 0; i < NumSimVerts; ++i)
			{
				if (ExactCount[i] > 0) { PhysMesh.Vertices[i] = ExactPos[i] / (float)ExactCount[i]; ++UpdatedVerts; }
				else if (FallbackW[i] > 0.001f) { PhysMesh.Vertices[i] = FallbackPos[i] / FallbackW[i]; ++UpdatedVerts; }
			}
		}

		// Recompute smooth outward sim normals
		PhysMesh.Normals.Init(FVector3f::ZeroVector, NumSimVerts);
		for (int32 t = 0; t < PhysMesh.Indices.Num() / 3; ++t)
		{
			const uint32 I0 = PhysMesh.Indices[t * 3 + 0], I1 = PhysMesh.Indices[t * 3 + 1], I2 = PhysMesh.Indices[t * 3 + 2];
			if ((int32)I0 < NumSimVerts && (int32)I1 < NumSimVerts && (int32)I2 < NumSimVerts)
			{
				const FVector3f FaceN = FVector3f::CrossProduct(PhysMesh.Vertices[I2] - PhysMesh.Vertices[I0], PhysMesh.Vertices[I1] - PhysMesh.Vertices[I0]);
				PhysMesh.Normals[I0] += FaceN; PhysMesh.Normals[I1] += FaceN; PhysMesh.Normals[I2] += FaceN;
			}
		}
		for (FVector3f& N : PhysMesh.Normals) { N = N.GetSafeNormal(); }
		OrientSkirtSimNormalsOutward(PhysMesh);

		FString SectionMatName;
		if (SkelMesh->GetMaterials().IsValidIndex(Sec.MaterialIndex) && SkelMesh->GetMaterials()[Sec.MaterialIndex].MaterialInterface)
		{
			SectionMatName = SkelMesh->GetMaterials()[Sec.MaterialIndex].MaterialInterface->GetName();
		}
		const FString AssetAndMat = ClothAsset->GetName() + TEXT("_") + SectionMatName;
		const EMurimClothGarmentType GarmentType = ResolveGarmentType(AssetAndMat);
		const EMurimClothFabricPreset FabricPreset = ResolveFabricPreset(AssetAndMat);
		const bool bEnableSelfCol = (CVars.SelfCollisionMode >= 0) ? (CVars.SelfCollisionMode != 0) : (GarmentType == EMurimClothGarmentType::FullCircleHanfu);
		const float EffThickness = CVars.bUseSkinnedMeshCollider ? (CVars.bUseProxySimMesh ? 1.65f : 1.45f) : (CVars.bUseProxySimMesh ? 0.65f : 0.55f);

		if (UChaosClothSharedSimConfig* SharedCfg = ClothAsset->GetClothConfig<UChaosClothSharedSimConfig>())
		{
			SharedCfg->SubdivisionCount = CVars.Subdivisions;
			SharedCfg->IterationCount = CVars.Iterations;
			SharedCfg->MaxIterationCount = CVars.MaxIterations;
		}
		ApplyFabricPresetToChaosConfig(ClothAsset->GetClothConfig<UChaosClothConfig>(), FabricPreset, CVars.bUseProxySimMesh, EffThickness, CVars.bUseCCD, bEnableSelfCol, CVars.WindScale);
		SkeletalMeshComponent->SetTeleportDistanceThreshold(150.0f);
		SkeletalMeshComponent->SetTeleportRotationThreshold(60.0f);

		float MinSkirtZ = 1e9f, MaxSkirtZ = -1e9f;
		for (const FVector3f& V : PhysMesh.Vertices) { MinSkirtZ = FMath::Min(MinSkirtZ, V.Z); MaxSkirtZ = FMath::Max(MaxSkirtZ, V.Z); }

		ComputeSeamAndGeodesicDistances(PhysMesh, RigidGrid, RigidSampleCount, bBuiltFromProxy, MinSkirtZ, MaxSkirtZ, SeamState);
		const FString BoneDiag = BuildClothSeamAndLegSkinning(SkelMesh, ClothAsset, PhysMesh, Sec, SkinWeightBuf, MaxSkinInf, SimToRenderVert, SeamState);

		TArray<FVector> DynamicSkirtVerts;
		PaintClothWeightMaps(SkelMesh, PhysMesh, GarmentType, MinSkirtZ, MaxSkirtZ, CVars.bCapsulesEnabled, CVars.bBackstopEnabled, SeamState, DynamicSkirtVerts);

		const FString ProxyDiag = bBuiltFromProxy
			? GenerateAndSanitizeProxyMapping(PhysMesh, Sec, SecIdx, CVars.bUseProxySimMesh, ProxyRes, UnmappedRenderVerts, PendingSectionMappings)
			: TEXT("");

		if (IConsoleVariable* LegacyEvolCVar = IConsoleManager::Get().FindConsoleVariable(TEXT("p.ChaosCloth.UseLegacyEvolution")))
		{
			LegacyEvolCVar->Set(CVars.bUseSkinnedMeshCollider ? 0 : 1, ECVF_SetByCode);
		}
		FString CapDiag;
		if (CVars.bCapsulesEnabled)
		{
			TArray<FVector> RenderSkirtVerts;
			RenderSkirtVerts.Reserve(Sec.NumVertices + DynamicSkirtVerts.Num());
			const float RenderSeamCutZ = MaxSkirtZ - 2.0f;
			for (uint32 rv = 0; rv < Sec.NumVertices; ++rv)
			{
				const FVector P = (FVector)PosVB.VertexPosition(Sec.BaseVertexIndex + rv);
				if (P.Z < RenderSeamCutZ) { RenderSkirtVerts.Add(P); }
			}
			const TArray<FVector>& SkirtPts = (RenderSkirtVerts.Num() >= 50) ? RenderSkirtVerts : DynamicSkirtVerts;

			UPhysicsAsset* FittedPA = nullptr;
			if (GarmentType == EMurimClothGarmentType::WideSleeves)
			{
				FittedPA = NewObject<UPhysicsAsset>(ClothAsset);
				MurimClothCapsuleSolver::AppendMultiGarmentCapsules(SkelMesh, FittedPA, GarmentType, EffThickness, CapDiag);
			}
			else
			{
				FittedPA = CVars.bUseSkinnedMeshCollider
					? MurimClothCapsuleSolver::BuildSkinnedTriangleMeshColliderFromMesh(SkelMesh, ClothAsset, EffThickness, SkirtPts, CapDiag, CVars.bUseProxySimMesh)
					: MurimClothCapsuleSolver::BuildAnatomicalLegCapsulesFromMesh(SkelMesh, ClothAsset, EffThickness, SkirtPts, CapDiag);
				if (FittedPA && GarmentType == EMurimClothGarmentType::Cloak)
				{
					MurimClothCapsuleSolver::AppendMultiGarmentCapsules(SkelMesh, FittedPA, GarmentType, EffThickness, CapDiag);
				}
			}
			if (FittedPA) { ClothAsset->PhysicsAsset = FittedPA; CacheRuntimePhysicsAsset(ClothAsset, FittedPA); }
		}
		else { ClothAsset->PhysicsAsset = nullptr; }

		UE_LOG(LogMurimClothReshape, Display,
			TEXT("SyncClothToReshapedMutableMesh: '%s' Type=%s Preset=%s SelfCol=%d Wind=%.2f verts=%d/%d fixed=%d (seam=%d/%d bnd=%d) unmapped=%d Z=[%.1f..%.1f] | %s | Bones=[%s] | Capsules=%s [%s]"),
			*ClothAsset->GetName(), GarmentTypeToString(GarmentType), GetFabricPresetValues(FabricPreset).Name,
			bEnableSelfCol ? 1 : 0, CVars.WindScale, UpdatedVerts, NumSimVerts, PhysMesh.NumFixedVerts,
			SeamState.SeamMatchedCount, SeamState.TotalSeamPinned, SeamState.NumBoundaryVerts,
			UnmappedRenderVerts, MinSkirtZ, MaxSkirtZ, ProxyDiag.IsEmpty() ? TEXT("Proxy=OFF") : *ProxyDiag,
			*BoneDiag, CVars.bCapsulesEnabled ? TEXT("ON") : TEXT("OFF"), *CapDiag);
		bAnyUpdated = true;
	}

	if (!PendingSectionMappings.IsEmpty())
	{
		UploadRebuiltClothVertexBuffer(SkeletalMeshComponent, LOD0, PendingSectionMappings);
	}
	if (bAnyUpdated) { SkeletalMeshComponent->RecreateClothingActors(); }
	return bAnyUpdated;
}
