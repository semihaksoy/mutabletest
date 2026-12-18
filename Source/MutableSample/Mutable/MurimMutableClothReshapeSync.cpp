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

static FString BuildLod1ClothMappingForProxy(
	const USkeletalMesh* SkelMesh,
	FSkeletalMeshLODRenderData& LOD1,
	const FSkelMeshRenderSection& LOD0Sec,
	const FClothPhysicalMeshData& PhysMesh,
	const TMap<FIntVector, TArray<MurimClothProxyBuilder::FTorsoRigidSample>>& RigidGrid,
	int32 RigidSampleCount,
	float MinSkirtZ,
	float MaxSkirtZ,
	const MurimClothReshape::FSeamAndGeodesicState& SeamState,
	TArray<TPair<int32, TArray<FMeshToMeshVertData>>>& OutPendingLod1Mappings)
{
	const FPositionVertexBuffer& PosVB = LOD1.StaticVertexBuffers.PositionVertexBuffer;
	const FStaticMeshVertexBuffer& StaticVB = LOD1.StaticVertexBuffers.StaticMeshVertexBuffer;
	const uint32 TotalVBVerts = PosVB.GetNumVertices();
	const FRawStaticIndexBuffer16or32Interface* IndexBuf = LOD1.MultiSizeIndexContainer.IsIndexBufferValid()
		? LOD1.MultiSizeIndexContainer.GetIndexBuffer() : nullptr;
	if (TotalVBVerts == 0 || !PosVB.GetAllowCPUAccess() || !IndexBuf)
	{
		return TEXT("LOD1Proxy=SKIP(NoCpuPosVB)");
	}

	// Resolve real SkelMesh material slot through FSkeletalMeshLODInfo::LODMaterialMap (culled LOD0-only sections shift raw MaterialIndex!)
	auto ResolveLodMatIdx = [SkelMesh](int32 LodIdx, uint16 RawMatIdx) -> int32
	{
		if (const FSkeletalMeshLODInfo* Info = SkelMesh->GetLODInfo(LodIdx))
		{
			if (Info->LODMaterialMap.IsValidIndex(RawMatIdx) && Info->LODMaterialMap[RawMatIdx] != INDEX_NONE)
			{
				return Info->LODMaterialMap[RawMatIdx];
			}
		}
		return (int32)RawMatIdx;
	};
	const TArray<FSkeletalMaterial>& MeshMats = SkelMesh->GetMaterials();
	const int32 Lod0RealMat = ResolveLodMatIdx(0, LOD0Sec.MaterialIndex);
	const FName Lod0SlotName = MeshMats.IsValidIndex(Lod0RealMat) ? MeshMats[Lod0RealMat].MaterialSlotName : NAME_None;
	TArray<float> SecMinZ, SecMaxZ;
	SecMinZ.Init(1e9f, LOD1.RenderSections.Num());
	SecMaxZ.Init(-1e9f, LOD1.RenderSections.Num());
	for (int32 i = 0; i < LOD1.RenderSections.Num(); ++i)
	{
		const FSkelMeshRenderSection& S1 = LOD1.RenderSections[i];
		for (uint32 v = 0; v < S1.NumVertices; ++v)
		{
			const uint32 GIdx = S1.BaseVertexIndex + v;
			if (GIdx < TotalVBVerts)
			{
				const float Z = PosVB.VertexPosition(GIdx).Z;
				SecMinZ[i] = FMath::Min(SecMinZ[i], Z);
				SecMaxZ[i] = FMath::Max(SecMaxZ[i], Z);
			}
		}
	}

	// Primary match: existing clothing section with identical AssetGuid; fallback: resolved material slot + skirt Z-overlap
	TArray<int32> MatchingSecIndices;
	for (int32 i = 0; i < LOD1.RenderSections.Num(); ++i)
	{
		const FSkelMeshRenderSection& S1 = LOD1.RenderSections[i];
		if (S1.HasClothingData() && S1.ClothingData.AssetGuid == LOD0Sec.ClothingData.AssetGuid)
		{
			MatchingSecIndices.Add(i);
		}
	}
	if (MatchingSecIndices.IsEmpty())
	{
		for (int32 i = 0; i < LOD1.RenderSections.Num(); ++i)
		{
			const FSkelMeshRenderSection& S1 = LOD1.RenderSections[i];
			if (S1.NumVertices == 0 || S1.NumTriangles == 0) { continue; }
			const int32 S1RealMat = ResolveLodMatIdx(1, S1.MaterialIndex);
			const FName S1Slot = MeshMats.IsValidIndex(S1RealMat) ? MeshMats[S1RealMat].MaterialSlotName : NAME_None;
			const bool bSlotMatch = (S1RealMat == Lod0RealMat) || (Lod0SlotName != NAME_None && S1Slot == Lod0SlotName);
			if (!bSlotMatch) { continue; }
			if (SecMinZ[i] >= MinSkirtZ - 15.0f && SecMinZ[i] <= MinSkirtZ + 15.0f &&
				SecMaxZ[i] >= MaxSkirtZ - 15.0f && SecMaxZ[i] <= MaxSkirtZ + 15.0f)
			{
				MatchingSecIndices.Add(i);
			}
		}
	}
	if (MatchingSecIndices.IsEmpty())
	{
		return TEXT("LOD1Proxy=SKIP(NoMatchingSec)");
	}

	const double StartSec = FPlatformTime::Seconds();
	const ClothingMeshUtils::ClothMeshDesc SourceDesc(PhysMesh.Vertices, PhysMesh.Indices);
	const FPointWeightMap* MaxDistMap = PhysMesh.FindWeightMap(EWeightMapTargetCommon::MaxDistance);

	int32 TotalMappedVerts = 0, TotalSeamVerts = 0, TotalClamped = 0;
	float WorstP95 = 0.0f, WorstMax = 0.0f;

	for (int32 L1SecIdx : MatchingSecIndices)
	{
		FSkelMeshRenderSection& L1Sec = LOD1.RenderSections[L1SecIdx];
		L1Sec.ClothingData = LOD0Sec.ClothingData;
		L1Sec.CorrespondClothAssetIndex = LOD0Sec.CorrespondClothAssetIndex;

		const uint32 BaseVert = L1Sec.BaseVertexIndex;
		const uint32 NumVerts = L1Sec.NumVertices;
		if (NumVerts == 0 || L1Sec.NumTriangles == 0) { continue; }

		TArray<FVector3f> RenderPos, RenderNorm, RenderTan;
		RenderPos.SetNumUninitialized(NumVerts);
		RenderNorm.SetNumUninitialized(NumVerts);
		RenderTan.SetNumUninitialized(NumVerts);
		TArray<uint8> RenderIsSeam;
		RenderIsSeam.Init(0, NumVerts);

		for (uint32 LocalIdx = 0; LocalIdx < NumVerts; ++LocalIdx)
		{
			const uint32 GIdx = BaseVert + LocalIdx;
			const FVector3f P = (GIdx < TotalVBVerts) ? PosVB.VertexPosition(GIdx) : FVector3f::ZeroVector;
			const FVector4f NZ4 = (GIdx < StaticVB.GetNumVertices()) ? StaticVB.VertexTangentZ(GIdx) : FVector4f(0, 0, 1, 1);
			const FVector4f TX4 = (GIdx < StaticVB.GetNumVertices()) ? StaticVB.VertexTangentX(GIdx) : FVector4f(1, 0, 0, 1);
			RenderPos[LocalIdx] = P;
			RenderNorm[LocalIdx] = FVector3f(NZ4.X, NZ4.Y, NZ4.Z).GetSafeNormal();
			RenderTan[LocalIdx] = FVector3f(TX4.X, TX4.Y, TX4.Z).GetSafeNormal();

			// Pin LOD 1 waist/collar seam vertices rigidly so coarser LOD 1 edges never tear from the rigid torso
			if (RigidSampleCount > 0)
			{
				const FIntVector C(FMath::FloorToInt(P.X), FMath::FloorToInt(P.Y), FMath::FloorToInt(P.Z));
				bool bHitRigid = false;
				for (int32 dx = -1; dx <= 1 && !bHitRigid; ++dx)
				{
					for (int32 dy = -1; dy <= 1 && !bHitRigid; ++dy)
					{
						for (int32 dz = -1; dz <= 1 && !bHitRigid; ++dz)
						{
							if (const TArray<MurimClothProxyBuilder::FTorsoRigidSample>* Cell = RigidGrid.Find(C + FIntVector(dx, dy, dz)))
							{
								for (const MurimClothProxyBuilder::FTorsoRigidSample& S : *Cell)
								{
									if (FVector3f::DistSquared(P, S.Pos) <= 1.44f) { bHitRigid = true; break; }
								}
							}
						}
					}
				}
				if (bHitRigid || (SeamState.SeamMatchedCount > 0 && P.Z >= SeamState.MaxSeamZ - 0.8f))
				{
					RenderIsSeam[LocalIdx] = 1;
				}
			}
		}

		TArray<uint32> LocalIndices;
		LocalIndices.Reserve(L1Sec.NumTriangles * 3);
		for (uint32 t = 0; t < L1Sec.NumTriangles; ++t)
		{
			const uint32 G0 = IndexBuf->Get(L1Sec.BaseIndex + t * 3 + 0);
			const uint32 G1 = IndexBuf->Get(L1Sec.BaseIndex + t * 3 + 1);
			const uint32 G2 = IndexBuf->Get(L1Sec.BaseIndex + t * 3 + 2);
			if (G0 < BaseVert || G1 < BaseVert || G2 < BaseVert) { continue; }
			const uint32 L0 = G0 - BaseVert, L1 = G1 - BaseVert, L2 = G2 - BaseVert;
			if (L0 >= NumVerts || L1 >= NumVerts || L2 >= NumVerts) { continue; }
			LocalIndices.Add(L0); LocalIndices.Add(L1); LocalIndices.Add(L2);
		}

		ClothingMeshUtils::ClothMeshDesc TargetDesc(RenderPos, RenderNorm, RenderTan, LocalIndices);
		TArray<FMeshToMeshVertData> NewMap;
		ClothingMeshUtils::GenerateMeshToMeshVertData(NewMap, TargetDesc, SourceDesc, MaxDistMap, true, false, 0.0f);
		if (NewMap.Num() != (int32)NumVerts) { continue; }

		TArray<float> AbsDists;
		AbsDists.Reserve(NumVerts);
		for (int32 LocalIdx = 0; LocalIdx < NewMap.Num(); ++LocalIdx)
		{
			FMeshToMeshVertData& MD = NewMap[LocalIdx];
			if (RenderIsSeam[LocalIdx] != 0)
			{
				MD.SourceMeshVertIndices[3] = 0xFFFF;
				++TotalSeamVerts;
			}
			else if (MD.SourceMeshVertIndices[3] < 0xFFFF)
			{
				const float MaxAbsBary = FMath::Max3(
					FMath::Abs(MD.PositionBaryCoordsAndDist.X),
					FMath::Abs(MD.PositionBaryCoordsAndDist.Y),
					FMath::Abs(MD.PositionBaryCoordsAndDist.Z));
				if (MaxAbsBary > 1.35f || FMath::Abs(MD.PositionBaryCoordsAndDist.W) > 3.5f)
				{
					auto ClampBary = [](FVector4f& V, float MaxDistCm)
					{
						float X = FMath::Clamp(V.X, 0.0f, 1.0f), Y = FMath::Clamp(V.Y, 0.0f, 1.0f), Z = FMath::Clamp(V.Z, 0.0f, 1.0f);
						const float S = X + Y + Z;
						if (S > 1e-4f) { X /= S; Y /= S; Z /= S; } else { X = 1.0f; Y = 0.0f; Z = 0.0f; }
						V.X = X; V.Y = Y; V.Z = Z; V.W = FMath::Clamp(V.W, -MaxDistCm, MaxDistCm);
					};
					ClampBary(MD.PositionBaryCoordsAndDist, 1.5f);
					ClampBary(MD.NormalBaryCoordsAndDist, 1.5f);
					ClampBary(MD.TangentBaryCoordsAndDist, 1.5f);
					++TotalClamped;
				}
			}
			AbsDists.Add(FMath::Abs(MD.PositionBaryCoordsAndDist.W));
		}
		AbsDists.Sort();
		if (!AbsDists.IsEmpty())
		{
			WorstP95 = FMath::Max(WorstP95, AbsDists[FMath::Clamp((int32)(AbsDists.Num() * 0.95f), 0, AbsDists.Num() - 1)]);
			WorstMax = FMath::Max(WorstMax, AbsDists.Last());
		}
		TotalMappedVerts += (int32)NumVerts;
		OutPendingLod1Mappings.Add({ L1SecIdx, MoveTemp(NewMap) });
	}

	const double MapMs = (FPlatformTime::Seconds() - StartSec) * 1000.0;
	return FString::Printf(TEXT("LOD1Proxy=ON(secs=%d verts=%d seam=%d clamped=%d map=%.1fms distP95=%.2fcm max=%.2fcm)"),
		MatchingSecIndices.Num(), TotalMappedVerts, TotalSeamVerts, TotalClamped, MapMs, WorstP95, WorstMax);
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
	TArray<TPair<int32, TArray<FMeshToMeshVertData>>> PendingLod1Mappings;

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

		FString SectionMatName;
		if (SkelMesh->GetMaterials().IsValidIndex(Sec.MaterialIndex) && SkelMesh->GetMaterials()[Sec.MaterialIndex].MaterialInterface)
		{
			SectionMatName = SkelMesh->GetMaterials()[Sec.MaterialIndex].MaterialInterface->GetName();
		}
		const FString AssetAndMat = ClothAsset->GetName() + TEXT("_") + SectionMatName;
		const EMurimClothGarmentType GarmentType = ResolveGarmentType(AssetAndMat);
		const EMurimClothFabricPreset FabricPreset = ResolveFabricPreset(AssetAndMat);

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
		OrientSkirtSimNormalsOutward(PhysMesh, GarmentType);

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
		const FString BoneDiag = BuildClothSeamAndLegSkinning(SkelMesh, ClothAsset, PhysMesh, Sec, SkinWeightBuf, MaxSkinInf, SimToRenderVert, SeamState, GarmentType);

		TArray<FVector> DynamicSkirtVerts;
		PaintClothWeightMaps(SkelMesh, PhysMesh, GarmentType, MinSkirtZ, MaxSkirtZ, CVars.bCapsulesEnabled, CVars.bBackstopEnabled, SeamState, DynamicSkirtVerts);

		const FString ProxyDiag = bBuiltFromProxy
			? GenerateAndSanitizeProxyMapping(PhysMesh, Sec, SecIdx, CVars.bUseProxySimMesh, ProxyRes, UnmappedRenderVerts, PendingSectionMappings)
			: TEXT("");
		const int32 PrevLod1Pending = PendingLod1Mappings.Num();
		const FString Lod1ProxyDiag = (bBuiltFromProxy && RenderData->LODRenderData.IsValidIndex(1))
			? BuildLod1ClothMappingForProxy(
				SkelMesh, RenderData->LODRenderData[1], Sec, PhysMesh, RigidGrid, RigidSampleCount,
				MinSkirtZ, MaxSkirtZ, SeamState, PendingLod1Mappings)
			: TEXT("");
		if (PendingLod1Mappings.Num() > PrevLod1Pending)
		{
			if (ClothAsset->LodMap.Num() < 2)
			{
				const int32 PrevNum = ClothAsset->LodMap.Num();
				ClothAsset->LodMap.SetNum(2);
				for (int32 k = PrevNum; k < 2; ++k) { ClothAsset->LodMap[k] = INDEX_NONE; }
			}
			ClothAsset->LodMap[1] = Sec.ClothingData.AssetLodIndex;
		}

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
			TEXT("SyncClothToReshapedMutableMesh: '%s' Type=%s Preset=%s SelfCol=%d Wind=%.2f verts=%d/%d fixed=%d (seam=%d/%d bnd=%d) unmapped=%d Z=[%.1f..%.1f] | %s | %s | Bones=[%s] | Capsules=%s [%s]"),
			*ClothAsset->GetName(), GarmentTypeToString(GarmentType), GetFabricPresetValues(FabricPreset).Name,
			bEnableSelfCol ? 1 : 0, CVars.WindScale, UpdatedVerts, NumSimVerts, PhysMesh.NumFixedVerts,
			SeamState.SeamMatchedCount, SeamState.TotalSeamPinned, SeamState.NumBoundaryVerts,
			UnmappedRenderVerts, MinSkirtZ, MaxSkirtZ, ProxyDiag.IsEmpty() ? TEXT("Proxy=OFF") : *ProxyDiag,
			Lod1ProxyDiag.IsEmpty() ? TEXT("LOD1Proxy=OFF") : *Lod1ProxyDiag,
			*BoneDiag, CVars.bCapsulesEnabled ? TEXT("ON") : TEXT("OFF"), *CapDiag);
		bAnyUpdated = true;
	}

	if (!PendingSectionMappings.IsEmpty())
	{
		UploadRebuiltClothVertexBuffer(SkeletalMeshComponent, LOD0, PendingSectionMappings);
	}
	if (!PendingLod1Mappings.IsEmpty() && RenderData->LODRenderData.IsValidIndex(1))
	{
		UploadRebuiltClothVertexBuffer(SkeletalMeshComponent, RenderData->LODRenderData[1], PendingLod1Mappings);
	}
	if (bAnyUpdated) { SkeletalMeshComponent->RecreateClothingActors(); }
	return bAnyUpdated;
}
