// Live animated Exposed-Mask-Boundary (Over-Masking / Skin-Hole) 5-ray cone visibility gate.
#pragma once

#include "Audit/MurimAuditInternal.h"

namespace MurimAuditInternal
{
	inline void RunExposedMaskBoundaryAudit(
		const FSkeletalMeshLODRenderData& LOD0,
		const FPositionVertexBuffer& PosVB,
		const FRawStaticIndexBuffer16or32Interface* IndexBuf,
		uint32 TotalVerts,
		const TArray<FVector>& LivePos,
		const TArray<int32>& VertAnchorBone,
		const TArray<EMurimGarmentLayer>& VertLayer,
		const TMap<EMurimGarmentLayer, FTriSpatialGrid>& LayerGrids,
		const FReferenceSkeleton& RefSkel,
		const FTransform& CompToWorld,
		UWorld* World,
		bool bDrawDebugMarkers,
		float DebugDurationSec,
		FMurimClothing3DAuditReport& Report)
	{
		// Gather all active garment occlusion grids (excluding BodySkin & HairOrFace)
		TArray<const FTriSpatialGrid*> GarmentGrids;
		const EMurimGarmentLayer OccluderLayers[] = {
			EMurimGarmentLayer::TorsoRigid,
			EMurimGarmentLayer::ClothSkirt,
			EMurimGarmentLayer::Pants,
			EMurimGarmentLayer::Boots,
			EMurimGarmentLayer::Gloves,
			EMurimGarmentLayer::HeadGear
		};
		for (EMurimGarmentLayer OL : OccluderLayers)
		{
			if (const FTriSpatialGrid* G = LayerGrids.Find(OL))
			{
				if (!G->Tris.IsEmpty())
				{
					GarmentGrids.Add(G);
				}
			}
		}
		const FTriSpatialGrid* SelfBodyGrid = LayerGrids.Find(EMurimGarmentLayer::BodySkin);

		if (!GarmentGrids.IsEmpty())
		{
			// Weld BodySkin vertices by rest-pose PositionVertexBuffer (0.05 mm grid) so UV seams never create false boundary edges
			TMap<FIntVector, int32> RestKeyToWeld;
			TArray<int32> VertToWeld;
			VertToWeld.Init(INDEX_NONE, TotalVerts);

			TArray<FVector> WeldRestPos;
			TArray<FVector> WeldLivePos;
			TArray<FVector> WeldNormalSum;
			TArray<int32> WeldBone;

			for (uint32 v = 0; v < TotalVerts; ++v)
			{
				if (VertLayer[v] != EMurimGarmentLayer::BodySkin)
				{
					continue;
				}
				const FVector3f RP = PosVB.VertexPosition(v);
				const FIntVector Key(
					FMath::RoundToInt(RP.X * 200.0f),
					FMath::RoundToInt(RP.Y * 200.0f),
					FMath::RoundToInt(RP.Z * 200.0f));
				int32* Found = RestKeyToWeld.Find(Key);
				if (Found)
				{
					VertToWeld[v] = *Found;
				}
				else
				{
					const int32 WIdx = WeldRestPos.Add((FVector)RP);
					WeldLivePos.Add(LivePos[v]);
					WeldNormalSum.Add(FVector::ZeroVector);
					WeldBone.Add(VertAnchorBone[v]);
					RestKeyToWeld.Add(Key, WIdx);
					VertToWeld[v] = WIdx;
				}
			}

			const int32 NumWelded = WeldRestPos.Num();
			TMap<uint64, int32> EdgeTriCount;
			EdgeTriCount.Reserve(NumWelded * 3);

			for (const FSkelMeshRenderSection& Sec : LOD0.RenderSections)
			{
				if (Sec.NumVertices == 0 || VertLayer[Sec.BaseVertexIndex] != EMurimGarmentLayer::BodySkin)
				{
					continue;
				}
				for (uint32 t = 0; t < Sec.NumTriangles; ++t)
				{
					const uint32 I0 = IndexBuf->Get(Sec.BaseIndex + t * 3 + 0);
					const uint32 I1 = IndexBuf->Get(Sec.BaseIndex + t * 3 + 1);
					const uint32 I2 = IndexBuf->Get(Sec.BaseIndex + t * 3 + 2);
					if (I0 >= TotalVerts || I1 >= TotalVerts || I2 >= TotalVerts) { continue; }
					const int32 W0 = VertToWeld[I0];
					const int32 W1 = VertToWeld[I1];
					const int32 W2 = VertToWeld[I2];
					if (W0 == INDEX_NONE || W1 == INDEX_NONE || W2 == INDEX_NONE) { continue; }
					if (W0 == W1 || W1 == W2 || W2 == W0) { continue; }

					// Accumulate live triangle outward normal (UE left-handed Cross(E2, E1))
					const FVector Cross = FVector::CrossProduct(WeldLivePos[W2] - WeldLivePos[W0], WeldLivePos[W1] - WeldLivePos[W0]);
					WeldNormalSum[W0] += Cross;
					WeldNormalSum[W1] += Cross;
					WeldNormalSum[W2] += Cross;

					auto CountEdge = [&](int32 A, int32 B)
					{
						const uint32 Lo = (uint32)FMath::Min(A, B);
						const uint32 Hi = (uint32)FMath::Max(A, B);
						const uint64 Key = (static_cast<uint64>(Lo) << 32) | static_cast<uint64>(Hi);
						++EdgeTriCount.FindOrAdd(Key);
					};
					CountEdge(W0, W1);
					CountEdge(W1, W2);
					CountEdge(W2, W0);
				}
			}

			// Build adjacency among true geometric boundary edges (EdgeTriCount == 1)
			TMap<int32, TArray<int32>> BoundaryAdj;
			for (const TPair<uint64, int32>& Pair : EdgeTriCount)
			{
				if (Pair.Value == 1)
				{
					const int32 A = (int32)(Pair.Key >> 32);
					const int32 B = (int32)(Pair.Key & 0xFFFFFFFFu);
					BoundaryAdj.FindOrAdd(A).Add(B);
					BoundaryAdj.FindOrAdd(B).Add(A);
				}
			}

			// Reference neck_01 rest-pose Z to cleanly exclude the single natural anatomical head-neck seam
			double Neck01RestZ = 148.0;
			{
				const int32 NeckIdx = RefSkel.FindBoneIndex(TEXT("neck_01"));
				if (NeckIdx != INDEX_NONE)
				{
					FTransform AccumTM = FTransform::Identity;
					const TArray<FTransform>& RefBonePoses = RefSkel.GetRefBonePose();
					int32 Cur = NeckIdx;
					TArray<int32> Chain;
					while (Cur != INDEX_NONE)
					{
						Chain.Add(Cur);
						Cur = RefSkel.GetParentIndex(Cur);
					}
					for (int32 ci = Chain.Num() - 1; ci >= 0; --ci)
					{
						AccumTM = RefBonePoses[Chain[ci]] * AccumTM;
					}
					Neck01RestZ = AccumTM.GetLocation().Z;
				}
			}

			// Group boundary vertices into connected loops and filter out the natural head-neck seam
			TSet<int32> VisitedBnd;
			TArray<TArray<int32>> MaskLoops;
			for (const TPair<int32, TArray<int32>>& KV : BoundaryAdj)
			{
				const int32 StartW = KV.Key;
				if (VisitedBnd.Contains(StartW)) { continue; }
				TArray<int32> Loop;
				TArray<int32> Stack;
				Stack.Add(StartW);
				VisitedBnd.Add(StartW);
				double MinRestZ = 1e9;
				int32 HeadNeckBoneVerts = 0;

				while (!Stack.IsEmpty())
				{
					const int32 Cur = Stack.Pop(EAllowShrinking::No);
					Loop.Add(Cur);
					MinRestZ = FMath::Min(MinRestZ, WeldRestPos[Cur].Z);
					const int32 BIdx = WeldBone[Cur];
					if (BIdx != INDEX_NONE)
					{
						const FString BN = RefSkel.GetBoneName(BIdx).ToString().ToLower();
						if (BN == TEXT("head") || BN == TEXT("neck_02") || BN.StartsWith(TEXT("fac")))
						{
							++HeadNeckBoneVerts;
						}
					}
					if (const TArray<int32>* Nbs = BoundaryAdj.Find(Cur))
					{
						for (int32 Nb : *Nbs)
						{
							if (!VisitedBnd.Contains(Nb))
							{
								VisitedBnd.Add(Nb);
								Stack.Add(Nb);
							}
						}
					}
				}

				// Natural bare-body neck-to-head seam is always >= Neck01RestZ + 2.0cm and bound to neck_02/head
				const bool bIsAnatomicalNeckSeam = (MinRestZ >= Neck01RestZ + 2.0) || (Loop.Num() > 0 && HeadNeckBoneVerts * 100 >= Loop.Num() * 70);
				if (!bIsAnatomicalNeckSeam && Loop.Num() >= 3)
				{
					MaskLoops.Add(MoveTemp(Loop));
				}
			}

			// Prepare reusable epoch scratch arrays per occluder grid
			TArray<TArray<int32>> GridEpochs;
			GridEpochs.SetNum(GarmentGrids.Num());
			for (int32 gi = 0; gi < GarmentGrids.Num(); ++gi)
			{
				GridEpochs[gi].Init(0, GarmentGrids[gi]->Tris.Num());
			}
			TArray<int32> SelfBodyEpoch;
			if (SelfBodyGrid)
			{
				SelfBodyEpoch.Init(0, SelfBodyGrid->Tris.Num());
			}
			int32 QueryEpoch = 0;

			TMap<FString, FMurimExposedMaskRegionReport> RegionReportsMap;
			int32 DrawnMaskMarkers = 0;
			int32 WorstRegionExposed = 0;

			for (const TArray<int32>& Loop : MaskLoops)
			{
				bool bLoopHasExposed = false;
				for (int32 WIdx : Loop)
				{
					++Report.TotalMaskBoundaryVerts;
					const FVector& P = WeldLivePos[WIdx];
					FVector N = WeldNormalSum[WIdx].GetSafeNormal();
					if (N.IsNearlyZero())
					{
						continue;
					}

					const int32 BIdx = WeldBone[WIdx];
					const FString BoneName = (BIdx != INDEX_NONE) ? RefSkel.GetBoneName(BIdx).ToString() : TEXT("Unknown");
					const FString RegionName = ClassifyMaskRegionFromBone(BoneName.ToLower());

					FMurimExposedMaskRegionReport& RegRep = RegionReportsMap.FindOrAdd(RegionName);
					RegRep.RegionName = RegionName;
					++RegRep.TestedBoundaryVerts;

					// Build 5-ray visibility cone: outward normal + 4 oblique rays (~24 deg half-angle)
					FVector T1, T2;
					N.FindBestAxisVectors(T1, T2);
					const FVector ConeDirs[5] = {
						N,
						(N + T1 * 0.45).GetSafeNormal(),
						(N - T1 * 0.45).GetSafeNormal(),
						(N + T2 * 0.45).GetSafeNormal(),
						(N - T2 * 0.45).GetSafeNormal()
					};

					bool bCenterHit = false;
					int32 ExposedRayCount = 0;
					constexpr double RayBackOffsetCm = 0.5;
					constexpr double RayLenCm = 26.0;

					for (int32 ri = 0; ri < 5; ++ri)
					{
						++QueryEpoch;
						const FVector SegStart = P - ConeDirs[ri] * RayBackOffsetCm;
						const FVector SegEnd = P + ConeDirs[ri] * RayLenCm;

						bool bOccluded = false;
						for (int32 gi = 0; gi < GarmentGrids.Num(); ++gi)
						{
							if (GarmentGrids[gi]->TraceAnyHit(SegStart, SegEnd, 0.0, true, GridEpochs[gi], QueryEpoch))
							{
								bOccluded = true;
								break;
							}
						}
						// Also check self-body occlusion (e.g., deep inner armpit/crotch fold hidden behind opposite skin wall >1.5cm away)
						if (!bOccluded && SelfBodyGrid)
						{
							if (SelfBodyGrid->TraceAnyHit(SegStart, SegEnd, RayBackOffsetCm + 1.5, true, SelfBodyEpoch, QueryEpoch))
							{
								bOccluded = true;
							}
						}

						if (ri == 0)
						{
							bCenterHit = bOccluded;
						}
						if (!bOccluded)
						{
							++ExposedRayCount;
						}
					}

					// Vertex is visibly exposed if its direct outward normal misses all garments AND at least 1 oblique cone ray also escapes
					if (!bCenterHit && ExposedRayCount >= 2)
					{
						++Report.ExposedMaskBoundaryVerts;
						++RegRep.ExposedBoundaryVerts;
						bLoopHasExposed = true;

						const FVector WorldP = CompToWorld.TransformPosition(P);
						if (RegRep.WorstBoneName.IsEmpty())
						{
							RegRep.WorstBoneName = BoneName;
							RegRep.WorstWorldPos = WorldP;
						}
						if (RegRep.ExposedBoundaryVerts > WorstRegionExposed)
						{
							WorstRegionExposed = RegRep.ExposedBoundaryVerts;
							Report.WorstExposedMaskRegion = RegionName;
							Report.WorstExposedMaskBone = BoneName;
							Report.WorstExposedMaskWorldPos = WorldP;
						}

						if (bDrawDebugMarkers && World && DrawnMaskMarkers < 120)
						{
							const FVector WorldN = CompToWorld.TransformVectorNoScale(N);
							DrawDebugSphere(World, WorldP, 0.85f, 6, FColor::Cyan, false, DebugDurationSec, SDPG_Foreground, 0.30f);
							DrawDebugLine(World, WorldP, WorldP + WorldN * 4.0, FColor::Yellow, false, DebugDurationSec, SDPG_Foreground, 0.25f);
							++DrawnMaskMarkers;
						}
					}
				}
				if (bLoopHasExposed)
				{
					++Report.ExposedMaskLoopCount;
				}
			}

			for (TPair<FString, FMurimExposedMaskRegionReport>& KV : RegionReportsMap)
			{
				FMurimExposedMaskRegionReport& R = KV.Value;
				R.bPassed = (R.ExposedBoundaryVerts < 3);
				Report.ExposedMaskRegions.Add(R);
			}

			if (Report.ExposedMaskBoundaryVerts >= 3)
			{
				Report.bMaskBoundaryPassed = false;
			}
			else if (Report.ExposedMaskBoundaryVerts > 0)
			{
				++Report.WarnCount;
			}
		}
	}
}
