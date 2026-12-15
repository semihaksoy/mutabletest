// Garland-Heckbert topology-preserving QEM edge-collapse pass for Chaos Cloth proxy meshes.
#include "Mutable/MurimClothProxyBuilder.h"

namespace MurimClothProxyBuilder
{
	void RunQemEdgeCollapses(
		TArray<FSimVert>& Verts,
		TArray<FSimTri>& Tris,
		const TMap<uint64, int32>& EdgeTriCount,
		const TMap<uint64, int32>& EdgeFirstTri,
		TArray<uint8>& IsSharpCorner,
		TArray<int32>& CollapseParent,
		int32& LiveVertCount,
		int32 TargetVerts)
	{
		// Initialize area-weighted triangle plane quadrics
		for (int32 t = 0; t < Tris.Num(); ++t)
		{
			const FVector& P0 = Verts[Tris[t].V[0]].Pos;
			const FVector& P1 = Verts[Tris[t].V[1]].Pos;
			const FVector& P2 = Verts[Tris[t].V[2]].Pos;
			const FVector Cross = FVector::CrossProduct(P2 - P0, P1 - P0);
			const double Area2 = Cross.Size();
			if (Area2 > 1e-6)
			{
				const FVector N = Cross / Area2;
				const double D = -FVector::DotProduct(N, P0);
				const double W = FMath::Max(0.05, 0.5 * Area2);
				Verts[Tris[t].V[0]].Q.AddPlane(N, D, W);
				Verts[Tris[t].V[1]].Q.AddPlane(N, D, W);
				Verts[Tris[t].V[2]].Q.AddPlane(N, D, W);
			}
		}

		// Strong perpendicular boundary-preservation planes on open edges (preserves slits & ragged hem!)
		for (const TPair<uint64, int32>& EK : EdgeTriCount)
		{
			if (EK.Value != 1) continue;
			const int32 U = (int32)(EK.Key >> 32);
			const int32 V = (int32)(EK.Key & 0xFFFFFFFFu);
			const int32 TIdx = EdgeFirstTri.FindRef(EK.Key);
			const FVector& P0 = Verts[Tris[TIdx].V[0]].Pos;
			const FVector& P1 = Verts[Tris[TIdx].V[1]].Pos;
			const FVector& P2 = Verts[Tris[TIdx].V[2]].Pos;
			const FVector TriN = FVector::CrossProduct(P2 - P0, P1 - P0).GetSafeNormal();
			const FVector EdgeVec = Verts[V].Pos - Verts[U].Pos;
			const double EdgeLen = EdgeVec.Size();
			if (EdgeLen > 1e-4 && !TriN.IsNearlyZero())
			{
				const FVector WallN = FVector::CrossProduct(EdgeVec, TriN).GetSafeNormal();
				if (!WallN.IsNearlyZero())
				{
					const double WallD = -FVector::DotProduct(WallN, Verts[U].Pos);
					const double WallW = 36.0 * EdgeLen;
					Verts[U].Q.AddPlane(WallN, WallD, WallW);
					Verts[V].Q.AddPlane(WallN, WallD, WallW);
				}
			}
		}

		struct FCollapseCand
		{
			double Cost = 0.0;
			int32 U = 0;
			int32 V = 0;
			int32 VerU = 0;
			int32 VerV = 0;
			FVector BestPos = FVector::ZeroVector;
		};
		struct FCollapseHeapPred
		{
			bool operator()(const FCollapseCand& A, const FCollapseCand& B) const { return A.Cost < B.Cost; }
		};

		auto EvalEdge = [&](int32 U, int32 V, FCollapseCand& Cand) -> bool
		{
			if (U == V || !Verts[U].bAlive || !Verts[V].bAlive) return false;

			TArray<int32, TInlineAllocator<4>> SharedTris;
			TArray<int32, TInlineAllocator<16>> NbrU;
			TArray<int32, TInlineAllocator<16>> NbrV;

			for (int32 TIdx : Verts[U].AdjTris)
			{
				if (!Tris[TIdx].bAlive) continue;
				bool bHasV = false;
				for (int32 c = 0; c < 3; ++c)
				{
					const int32 W = Tris[TIdx].V[c];
					if (W == V) bHasV = true;
					if (W != U && W != V) NbrU.AddUnique(W);
				}
				if (bHasV) SharedTris.AddUnique(TIdx);
			}
			const int32 NumShared = SharedTris.Num();
			if (NumShared < 1 || NumShared > 2) return false;

			if (Verts[U].bBoundary && Verts[V].bBoundary && NumShared != 1) return false;

			for (int32 TIdx : Verts[V].AdjTris)
			{
				if (!Tris[TIdx].bAlive) continue;
				for (int32 c = 0; c < 3; ++c)
				{
					const int32 W = Tris[TIdx].V[c];
					if (W != U && W != V) NbrV.AddUnique(W);
				}
			}

			int32 CommonNbrs = 0;
			for (int32 W : NbrU)
			{
				if (NbrV.Contains(W)) ++CommonNbrs;
			}
			if (CommonNbrs != NumShared) return false;

			const bool bSeamU = (Verts[U].bSeam != 0);
			const bool bSeamV = (Verts[V].bSeam != 0);
			const double MaxAllowedEdge = (bSeamU || bSeamV) ? 5.0 : 5.8;
			const double MaxAllowedEdgeSq = MaxAllowedEdge * MaxAllowedEdge;

			FVector Cands[3];
			int32 NumCands = 0;
			if (bSeamU && !bSeamV) Cands[NumCands++] = Verts[U].Pos;
			else if (!bSeamU && bSeamV) Cands[NumCands++] = Verts[V].Pos;
			else
			{
				Cands[NumCands++] = 0.5 * (Verts[U].Pos + Verts[V].Pos);
				Cands[NumCands++] = Verts[U].Pos;
				Cands[NumCands++] = Verts[V].Pos;
			}

			FSymQuadric CombQ = Verts[U].Q;
			CombQ += Verts[V].Q;

			auto ValidatePlacement = [&](const FVector& P) -> bool
			{
				auto CheckList = [&](const TArray<int32>& TriList) -> bool
				{
					for (int32 TIdx : TriList)
					{
						if (!Tris[TIdx].bAlive || SharedTris.Contains(TIdx)) continue;
						const int32 I0 = Tris[TIdx].V[0], I1 = Tris[TIdx].V[1], I2 = Tris[TIdx].V[2];
						const FVector& O0 = Verts[I0].Pos;
						const FVector& O1 = Verts[I1].Pos;
						const FVector& O2 = Verts[I2].Pos;
						const FVector N0 = (I0 == U || I0 == V) ? P : O0;
						const FVector N1 = (I1 == U || I1 == V) ? P : O1;
						const FVector N2 = (I2 == U || I2 == V) ? P : O2;

						const double E01Sq = FVector::DistSquared(N0, N1);
						const double E12Sq = FVector::DistSquared(N1, N2);
						const double E20Sq = FVector::DistSquared(N2, N0);
						if (E01Sq > MaxAllowedEdgeSq || E12Sq > MaxAllowedEdgeSq || E20Sq > MaxAllowedEdgeSq) return false;

						const FVector OldCross = FVector::CrossProduct(O2 - O0, O1 - O0);
						const FVector NewCross = FVector::CrossProduct(N2 - N0, N1 - N0);
						if (NewCross.SizeSquared() < 1e-4) return false;

						const double MaxESq = FMath::Max3(E01Sq, E12Sq, E20Sq);
						if (MaxESq > 1e-6 && NewCross.SizeSquared() < 0.02 * MaxESq * MaxESq) return false;
						if (OldCross.SizeSquared() >= 1e-4 && FVector::DotProduct(OldCross.GetSafeNormal(), NewCross.GetSafeNormal()) < 0.30)
						{
							return false;
						}
					}
					return true;
				};
				return CheckList(Verts[U].AdjTris) && CheckList(Verts[V].AdjTris);
			};

			bool bFoundValid = false;
			double BestGeomErr = DBL_MAX;
			FVector BestP = Cands[0];
			for (int32 ci = 0; ci < NumCands; ++ci)
			{
				if (!ValidatePlacement(Cands[ci])) continue;
				const double Err = FMath::Max(0.0, CombQ.Eval(Cands[ci]));
				if (!bFoundValid || Err < BestGeomErr)
				{
					bFoundValid = true;
					BestGeomErr = Err;
					BestP = Cands[ci];
				}
			}
			if (!bFoundValid) return false;

			const double EdgeLenSq = FVector::DistSquared(Verts[U].Pos, Verts[V].Pos);
			double Cost = BestGeomErr + 0.04 * EdgeLenSq;
			if (bSeamU && bSeamV) Cost *= 6.0;
			else if (IsSharpCorner[U] || IsSharpCorner[V]) Cost *= 20.0;
			else if (Verts[U].bBoundary && Verts[V].bBoundary) Cost *= 2.0;

			Cand.Cost = Cost;
			Cand.U = U;
			Cand.V = V;
			Cand.VerU = Verts[U].Version;
			Cand.VerV = Verts[V].Version;
			Cand.BestPos = BestP;
			return true;
		};

		TArray<FCollapseCand> Heap;
		Heap.Reserve(EdgeTriCount.Num());
		for (const TPair<uint64, int32>& EK : EdgeTriCount)
		{
			const int32 U = (int32)(EK.Key >> 32);
			const int32 V = (int32)(EK.Key & 0xFFFFFFFFu);
			FCollapseCand C;
			if (EvalEdge(U, V, C)) Heap.HeapPush(C, FCollapseHeapPred());
		}

		while (LiveVertCount > TargetVerts && !Heap.IsEmpty())
		{
			FCollapseCand Top;
			Heap.HeapPop(Top, FCollapseHeapPred(), EAllowShrinking::No);
			const int32 U = Top.U;
			const int32 V = Top.V;
			if (!Verts[U].bAlive || !Verts[V].bAlive) continue;
			if (Top.VerU != Verts[U].Version || Top.VerV != Verts[V].Version) continue;

			FCollapseCand Fresh;
			if (!EvalEdge(U, V, Fresh)) continue;
			if (Fresh.Cost > Top.Cost * 1.25 + 1e-3)
			{
				Heap.HeapPush(Fresh, FCollapseHeapPred());
				continue;
			}

			Verts[U].Pos = Fresh.BestPos;
			Verts[U].Q += Verts[V].Q;
			Verts[U].bBoundary |= Verts[V].bBoundary;
			IsSharpCorner[U] |= IsSharpCorner[V];
			CollapseParent[V] = U;
			if (Verts[V].bSeam && !Verts[U].bSeam)
			{
				Verts[U].bSeam = 1;
				Verts[U].MatchedRigidGIdx = Verts[V].MatchedRigidGIdx;
				Verts[U].MatchedRigidSec = Verts[V].MatchedRigidSec;
				Verts[U].RepRenderGIdx = Verts[V].RepRenderGIdx;
			}
			Verts[V].bAlive = 0;
			Verts[U].Version += 1;
			Verts[V].Version += 1;
			--LiveVertCount;

			for (int32 TIdx : Verts[V].AdjTris)
			{
				if (!Tris[TIdx].bAlive) continue;
				FSimTri& Tri = Tris[TIdx];
				if (Tri.V[0] == U || Tri.V[1] == U || Tri.V[2] == U)
				{
					Tri.bAlive = 0;
				}
				else
				{
					for (int32 c = 0; c < 3; ++c)
					{
						if (Tri.V[c] == V) Tri.V[c] = U;
					}
					Verts[U].AdjTris.AddUnique(TIdx);
				}
			}
			Verts[V].AdjTris.Reset();

			TArray<int32, TInlineAllocator<16>> LiveNbrs;
			for (int32 k = Verts[U].AdjTris.Num() - 1; k >= 0; --k)
			{
				const int32 TIdx = Verts[U].AdjTris[k];
				if (!Tris[TIdx].bAlive)
				{
					Verts[U].AdjTris.RemoveAtSwap(k, EAllowShrinking::No);
					continue;
				}
				for (int32 c = 0; c < 3; ++c)
				{
					const int32 W = Tris[TIdx].V[c];
					if (W != U && Verts[W].bAlive) LiveNbrs.AddUnique(W);
				}
			}

			for (int32 W : LiveNbrs)
			{
				FCollapseCand NC;
				if (EvalEdge(U, W, NC)) Heap.HeapPush(NC, FCollapseHeapPred());
			}
		}
	}
}
