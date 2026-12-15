// Welding, waist-seam detection, proxy compaction & 2-ring FilterSet builder for Chaos Cloth.
#include "Mutable/MurimClothProxyBuilder.h"

#include "Engine/SkeletalMesh.h"

namespace MurimClothProxyBuilder
{
	bool BuildProxyFromRenderSection(
		const USkeletalMesh* SkelMesh,
		const FSkeletalMeshLODRenderData& LOD0,
		const FSkelMeshRenderSection& Sec,
		const TMap<FIntVector, TArray<FTorsoRigidSample>>& RigidGrid,
		int32 RigidSampleCount,
		bool bSimplifyToProxy,
		int32 TargetVerts,
		FClothProxyBuildResult& Out)
	{
		const double StartSec = FPlatformTime::Seconds();
		const FPositionVertexBuffer& PosVB = LOD0.StaticVertexBuffers.PositionVertexBuffer;
		const FStaticMeshVertexBuffer& StaticVB = LOD0.StaticVertexBuffers.StaticMeshVertexBuffer;
		const FRawStaticIndexBuffer16or32Interface* IndexBuf = LOD0.MultiSizeIndexContainer.IsIndexBufferValid()
			? LOD0.MultiSizeIndexContainer.GetIndexBuffer() : nullptr;
		if (!IndexBuf || Sec.NumVertices == 0 || Sec.NumTriangles == 0)
		{
			return false;
		}
		const uint32 TotalVBVerts = PosVB.GetNumVertices();
		const uint32 BaseVert = Sec.BaseVertexIndex;
		const uint32 NumRenderVerts = Sec.NumVertices;

		Out.RenderPositions.SetNumUninitialized(NumRenderVerts);
		Out.RenderNormals.SetNumUninitialized(NumRenderVerts);
		Out.RenderTangents.SetNumUninitialized(NumRenderVerts);
		Out.RenderIsSeam.Init(0, NumRenderVerts);

		// 1. Extract render verts and weld exact position-coincident UV-split duplicates (0.05mm grid)
		TMap<FIntVector, int32> WeldMap;
		WeldMap.Reserve(NumRenderVerts);
		TArray<FSimVert> Verts;
		Verts.Reserve(NumRenderVerts);
		TArray<int32> RenderToWelded;
		RenderToWelded.SetNumUninitialized(NumRenderVerts);

		float MinSkirtZ = 1e9f, MaxSkirtZ = -1e9f;
		for (uint32 LocalIdx = 0; LocalIdx < NumRenderVerts; ++LocalIdx)
		{
			const uint32 GIdx = BaseVert + LocalIdx;
			const FVector3f P = (GIdx < TotalVBVerts) ? PosVB.VertexPosition(GIdx) : FVector3f::ZeroVector;
			const FVector4f NZ4 = (GIdx < StaticVB.GetNumVertices()) ? StaticVB.VertexTangentZ(GIdx) : FVector4f(0, 0, 1, 1);
			const FVector4f TX4 = (GIdx < StaticVB.GetNumVertices()) ? StaticVB.VertexTangentX(GIdx) : FVector4f(1, 0, 0, 1);
			Out.RenderPositions[LocalIdx] = P;
			Out.RenderNormals[LocalIdx] = FVector3f(NZ4.X, NZ4.Y, NZ4.Z).GetSafeNormal();
			Out.RenderTangents[LocalIdx] = FVector3f(TX4.X, TX4.Y, TX4.Z).GetSafeNormal();
			MinSkirtZ = FMath::Min(MinSkirtZ, P.Z);
			MaxSkirtZ = FMath::Max(MaxSkirtZ, P.Z);

			const FIntVector WKey(
				FMath::RoundToInt(P.X * 200.0f),
				FMath::RoundToInt(P.Y * 200.0f),
				FMath::RoundToInt(P.Z * 200.0f));
			int32 WIdx = INDEX_NONE;
			if (const int32* Found = WeldMap.Find(WKey))
			{
				WIdx = *Found;
			}
			else
			{
				WIdx = Verts.AddDefaulted();
				Verts[WIdx].Pos = (FVector)P;
				Verts[WIdx].RepRenderGIdx = GIdx;
				WeldMap.Add(WKey, WIdx);
			}
			RenderToWelded[LocalIdx] = WIdx;
		}

		// 2. Extract section-local render indices + deduplicated welded triangles
		Out.RenderLocalIndices.Reserve(Sec.NumTriangles * 3);
		TArray<FSimTri> Tris;
		Tris.Reserve(Sec.NumTriangles);
		TSet<FIntVector> SeenTris;
		SeenTris.Reserve(Sec.NumTriangles);

		for (uint32 t = 0; t < Sec.NumTriangles; ++t)
		{
			const uint32 G0 = IndexBuf->Get(Sec.BaseIndex + t * 3 + 0);
			const uint32 G1 = IndexBuf->Get(Sec.BaseIndex + t * 3 + 1);
			const uint32 G2 = IndexBuf->Get(Sec.BaseIndex + t * 3 + 2);
			if (G0 < BaseVert || G1 < BaseVert || G2 < BaseVert) continue;
			const uint32 L0 = G0 - BaseVert;
			const uint32 L1 = G1 - BaseVert;
			const uint32 L2 = G2 - BaseVert;
			if (L0 >= NumRenderVerts || L1 >= NumRenderVerts || L2 >= NumRenderVerts) continue;
			Out.RenderLocalIndices.Add(L0);
			Out.RenderLocalIndices.Add(L1);
			Out.RenderLocalIndices.Add(L2);

			const int32 W0 = RenderToWelded[L0];
			const int32 W1 = RenderToWelded[L1];
			const int32 W2 = RenderToWelded[L2];
			if (W0 == W1 || W1 == W2 || W2 == W0) continue;

			int32 S0 = W0, S1 = W1, S2 = W2;
			if (S0 > S1) Swap(S0, S1);
			if (S1 > S2) Swap(S1, S2);
			if (S0 > S1) Swap(S0, S1);
			bool bDup = false;
			SeenTris.Add(FIntVector(S0, S1, S2), &bDup);
			if (bDup) continue;

			const int32 TIdx = Tris.AddDefaulted();
			Tris[TIdx].V[0] = W0;
			Tris[TIdx].V[1] = W1;
			Tris[TIdx].V[2] = W2;
			Verts[W0].AdjTris.Add(TIdx);
			Verts[W1].AdjTris.Add(TIdx);
			Verts[W2].AdjTris.Add(TIdx);
		}

		const int32 NumWeldedVerts = Verts.Num();
		Out.RawWeldedVerts = NumWeldedVerts;
		Out.RawWeldedTris = Tris.Num();
		if (NumWeldedVerts < 8 || Tris.Num() < 8) return false;

		// 3. Detect open boundary edges & exact TorsoRigid waist-seam vertices BEFORE simplification
		TMap<uint64, int32> EdgeTriCount;
		TMap<uint64, int32> EdgeFirstTri;
		EdgeTriCount.Reserve(Tris.Num() * 2);
		EdgeFirstTri.Reserve(Tris.Num() * 2);
		for (int32 t = 0; t < Tris.Num(); ++t)
		{
			for (int32 e = 0; e < 3; ++e)
			{
				const int32 A = Tris[t].V[e];
				const int32 B = Tris[t].V[(e + 1) % 3];
				const uint64 Key = ((uint64)(uint32)FMath::Min(A, B) << 32) | (uint64)(uint32)FMath::Max(A, B);
				EdgeTriCount.FindOrAdd(Key) += 1;
				EdgeFirstTri.FindOrAdd(Key) = t;
			}
		}

		for (const TPair<uint64, int32>& EK : EdgeTriCount)
		{
			if (EK.Value == 1)
			{
				const int32 Lo = (int32)(EK.Key >> 32);
				const int32 Hi = (int32)(EK.Key & 0xFFFFFFFFu);
				if (Verts[Lo].bBoundary == 0) { Verts[Lo].bBoundary = 1; ++Out.NumBoundaryVerts; }
				if (Verts[Hi].bBoundary == 0) { Verts[Hi].bBoundary = 1; ++Out.NumBoundaryVerts; }
			}
		}

		auto ToGridCell = [](const FVector3f& P) -> FIntVector
		{
			return FIntVector(FMath::FloorToInt(P.X), FMath::FloorToInt(P.Y), FMath::FloorToInt(P.Z));
		};

		if (RigidSampleCount > 0)
		{
			for (int32 i = 0; i < NumWeldedVerts; ++i)
			{
				const FVector3f P((float)Verts[i].Pos.X, (float)Verts[i].Pos.Y, (float)Verts[i].Pos.Z);
				const FIntVector C = ToGridCell(P);
				float BestDistSq = 1e9f;
				uint32 BestGIdx = (uint32)INDEX_NONE;
				const FSkelMeshRenderSection* BestSec = nullptr;

				for (int32 dx = -1; dx <= 1; ++dx)
				{
					for (int32 dy = -1; dy <= 1; ++dy)
					{
						for (int32 dz = -1; dz <= 1; ++dz)
						{
							if (const TArray<FTorsoRigidSample>* Bucket = RigidGrid.Find(FIntVector(C.X + dx, C.Y + dy, C.Z + dz)))
							{
								for (const FTorsoRigidSample& S : *Bucket)
								{
									const float DSq = FVector3f::DistSquared(P, S.Pos);
									if (DSq < BestDistSq)
									{
										BestDistSq = DSq;
										BestGIdx = S.GlobalIdx;
										BestSec = S.SecPtr;
									}
								}
							}
						}
					}
				}

				if (Verts[i].bBoundary != 0)
				{
					if (BestDistSq <= FMath::Square(0.05f)) ++Out.BndHist05;
					if (BestDistSq <= FMath::Square(0.20f)) ++Out.BndHist20;
					if (BestDistSq <= FMath::Square(0.45f)) ++Out.BndHist45;
				}

				const bool bBoundaryMatch = (Verts[i].bBoundary != 0 && BestDistSq <= FMath::Square(0.20f));
				const bool bExactCoincident = (BestDistSq <= FMath::Square(0.05f));
				if (bBoundaryMatch || bExactCoincident)
				{
					Verts[i].bSeam = 1;
					Verts[i].MatchedRigidGIdx = BestGIdx;
					Verts[i].MatchedRigidSec = BestSec;
					++Out.SeamMatchedCount;
					Out.MinSeamZ = FMath::Min(Out.MinSeamZ, P.Z);
					Out.MaxSeamZ = FMath::Max(Out.MaxSeamZ, P.Z);
				}
			}
		}

		const float PinAboveZCm = MaxSkirtZ - 1.5f;
		const float TopRimThresholdZ = (Out.SeamMatchedCount >= 10) ? (MaxSkirtZ - 0.6f) : PinAboveZCm;
		for (int32 i = 0; i < NumWeldedVerts; ++i)
		{
			if (Verts[i].bSeam == 0 && (float)Verts[i].Pos.Z >= TopRimThresholdZ)
			{
				Verts[i].bSeam = 1;
				Out.MinSeamZ = FMath::Min(Out.MinSeamZ, (float)Verts[i].Pos.Z);
				Out.MaxSeamZ = FMath::Max(Out.MaxSeamZ, (float)Verts[i].Pos.Z);
			}
		}
		for (uint32 LocalIdx = 0; LocalIdx < NumRenderVerts; ++LocalIdx)
		{
			Out.RenderIsSeam[LocalIdx] = Verts[RenderToWelded[LocalIdx]].bSeam;
		}

		// 4. Sharp-corner marking + QEM decimation pass
		TArray<int32> CollapseParent;
		CollapseParent.SetNumUninitialized(NumWeldedVerts);
		for (int32 i = 0; i < NumWeldedVerts; ++i) CollapseParent[i] = i;

		TArray<uint8> IsSharpCorner;
		IsSharpCorner.Init(0, NumWeldedVerts);
		{
			TArray<TArray<int32, TInlineAllocator<4>>> BndNbrs;
			BndNbrs.SetNum(NumWeldedVerts);
			for (const TPair<uint64, int32>& EK : EdgeTriCount)
			{
				if (EK.Value != 1) continue;
				const int32 U = (int32)(EK.Key >> 32);
				const int32 V = (int32)(EK.Key & 0xFFFFFFFFu);
				BndNbrs[U].AddUnique(V);
				BndNbrs[V].AddUnique(U);
			}
			for (int32 i = 0; i < NumWeldedVerts; ++i)
			{
				if (BndNbrs[i].Num() == 2)
				{
					const FVector D0 = (Verts[BndNbrs[i][0]].Pos - Verts[i].Pos).GetSafeNormal();
					const FVector D1 = (Verts[BndNbrs[i][1]].Pos - Verts[i].Pos).GetSafeNormal();
					if (FVector::DotProduct(D0, D1) > -0.50) IsSharpCorner[i] = 1;
				}
			}
		}

		int32 LiveVertCount = NumWeldedVerts;
		if (bSimplifyToProxy && LiveVertCount > TargetVerts)
		{
			RunQemEdgeCollapses(Verts, Tris, EdgeTriCount, EdgeFirstTri, IsSharpCorner, CollapseParent, LiveVertCount, TargetVerts);
		}

		// 5. Compact surviving proxy vertices & triangles
		TArray<int32> OldToNew;
		OldToNew.Init(INDEX_NONE, NumWeldedVerts);
		Out.SimPositions.Reserve(LiveVertCount);
		Out.SimToRenderVert.Reserve(LiveVertCount);
		Out.SimIsSeamPinned.Reserve(LiveVertCount);
		Out.SimMatchedRigidGIdx.Reserve(LiveVertCount);
		Out.SimMatchedRigidSec.Reserve(LiveVertCount);

		for (int32 i = 0; i < NumWeldedVerts; ++i)
		{
			if (!Verts[i].bAlive) continue;
			bool bHasLiveTri = false;
			for (int32 TIdx : Verts[i].AdjTris)
			{
				if (Tris[TIdx].bAlive) { bHasLiveTri = true; break; }
			}
			if (!bHasLiveTri) continue;

			const int32 NewIdx = Out.SimPositions.Add(FVector3f((float)Verts[i].Pos.X, (float)Verts[i].Pos.Y, (float)Verts[i].Pos.Z));
			OldToNew[i] = NewIdx;
			Out.SimToRenderVert.Add(Verts[i].RepRenderGIdx);
			Out.SimIsSeamPinned.Add(Verts[i].bSeam);
			Out.SimMatchedRigidGIdx.Add(Verts[i].MatchedRigidGIdx);
			Out.SimMatchedRigidSec.Add(Verts[i].MatchedRigidSec);
			if (Verts[i].bSeam != 0) ++Out.TotalSeamPinned;
		}

		Out.SimIndices.Reserve(Tris.Num() * 3);
		TArray<float> EdgeLens;
		EdgeLens.Reserve(Tris.Num() * 3);
		for (int32 t = 0; t < Tris.Num(); ++t)
		{
			if (!Tris[t].bAlive) continue;
			const int32 N0 = OldToNew[Tris[t].V[0]];
			const int32 N1 = OldToNew[Tris[t].V[1]];
			const int32 N2 = OldToNew[Tris[t].V[2]];
			if (N0 == INDEX_NONE || N1 == INDEX_NONE || N2 == INDEX_NONE || N0 == N1 || N1 == N2 || N2 == N0) continue;
			Out.SimIndices.Add((uint32)N0);
			Out.SimIndices.Add((uint32)N1);
			Out.SimIndices.Add((uint32)N2);
			EdgeLens.Add(FVector3f::Dist(Out.SimPositions[N0], Out.SimPositions[N1]));
			EdgeLens.Add(FVector3f::Dist(Out.SimPositions[N1], Out.SimPositions[N2]));
			EdgeLens.Add(FVector3f::Dist(Out.SimPositions[N2], Out.SimPositions[N0]));
		}

		Out.ProxyVerts = Out.SimPositions.Num();
		Out.ProxyTris = Out.SimIndices.Num() / 3;
		if (!EdgeLens.IsEmpty())
		{
			EdgeLens.Sort();
			Out.MedianEdgeCm = EdgeLens[EdgeLens.Num() / 2];
			Out.MaxEdgeCm = EdgeLens.Last();
		}

		// 6. Build topological 2-ring FMeshToMeshFilterSets from QEM CollapseParent ancestry
		if (Out.ProxyVerts >= 8 && Out.ProxyTris >= 8)
		{
			auto FindRoot = [&](int32 W) -> int32
			{
				int32 Cur = W;
				while (CollapseParent[Cur] != Cur) Cur = CollapseParent[Cur];
				int32 Path = W;
				while (Path != Cur)
				{
					const int32 Next = CollapseParent[Path];
					CollapseParent[Path] = Cur;
					Path = Next;
				}
				return Cur;
			};

			TArray<TArray<int32, TInlineAllocator<12>>> ProxyVertTris;
			TArray<TArray<int32, TInlineAllocator<12>>> ProxyVertNbrs;
			ProxyVertTris.SetNum(Out.ProxyVerts);
			ProxyVertNbrs.SetNum(Out.ProxyVerts);
			for (int32 t = 0; t < Out.ProxyTris; ++t)
			{
				const int32 A = (int32)Out.SimIndices[t * 3 + 0];
				const int32 B = (int32)Out.SimIndices[t * 3 + 1];
				const int32 C = (int32)Out.SimIndices[t * 3 + 2];
				ProxyVertTris[A].Add(t); ProxyVertTris[B].Add(t); ProxyVertTris[C].Add(t);
				ProxyVertNbrs[A].AddUnique(B); ProxyVertNbrs[A].AddUnique(C);
				ProxyVertNbrs[B].AddUnique(A); ProxyVertNbrs[B].AddUnique(C);
				ProxyVertNbrs[C].AddUnique(A); ProxyVertNbrs[C].AddUnique(B);
			}

			Out.RenderOwnerProxyVert.Init(INDEX_NONE, NumRenderVerts);
			TArray<TArray<int32>> ProxyToRenderLocal;
			ProxyToRenderLocal.SetNum(Out.ProxyVerts);
			for (uint32 LocalIdx = 0; LocalIdx < NumRenderVerts; ++LocalIdx)
			{
				const int32 RootW = FindRoot(RenderToWelded[LocalIdx]);
				const int32 PIdx = OldToNew.IsValidIndex(RootW) ? OldToNew[RootW] : INDEX_NONE;
				if (PIdx != INDEX_NONE)
				{
					Out.RenderOwnerProxyVert[LocalIdx] = PIdx;
					ProxyToRenderLocal[PIdx].Add((int32)LocalIdx);
				}
			}

			Out.FilterSets.Reserve(Out.ProxyVerts);
			for (int32 PIdx = 0; PIdx < Out.ProxyVerts; ++PIdx)
			{
				if (ProxyToRenderLocal[PIdx].IsEmpty() || ProxyVertTris[PIdx].IsEmpty()) continue;
				ClothingMeshUtils::FMeshToMeshFilterSet& FS = Out.FilterSets.AddDefaulted_GetRef();
				for (int32 LocalIdx : ProxyToRenderLocal[PIdx]) FS.TargetVertices.Add(LocalIdx);
				for (int32 Tri : ProxyVertTris[PIdx]) FS.SourceTriangles.Add(Tri);
				for (int32 N1 : ProxyVertNbrs[PIdx])
				{
					for (int32 Tri : ProxyVertTris[N1]) FS.SourceTriangles.Add(Tri);
				}
			}
		}

		Out.BuildMs = (FPlatformTime::Seconds() - StartSec) * 1000.0;
		return (Out.ProxyVerts >= 8 && Out.ProxyTris >= 8);
	}
}
