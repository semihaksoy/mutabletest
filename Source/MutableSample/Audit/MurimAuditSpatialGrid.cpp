// Spatial triangle grid & geometric intersection helpers for 3D Clothing QA.
#include "Audit/MurimAuditInternal.h"

namespace MurimAuditInternal
{
	void FTriSpatialGrid::AddTriangle(const FVector& V0, const FVector& V1, const FVector& V2)
	{
		const FVector E1 = V1 - V0;
		const FVector E2 = V2 - V0;
		const FVector Cross = FVector::CrossProduct(E2, E1);
		if (Cross.SizeSquared() < 1e-10)
		{
			return;
		}
		FAuditTriangle Tri;
		Tri.V0 = V0;
		Tri.V1 = V1;
		Tri.V2 = V2;
		Tri.Normal = Cross.GetSafeNormal();
		Tri.MinB = V0.ComponentMin(V1).ComponentMin(V2);
		Tri.MaxB = V0.ComponentMax(V1).ComponentMax(V2);

		const int32 TriIdx = Tris.Add(Tri);
		GlobalMin = GlobalMin.ComponentMin(Tri.MinB);
		GlobalMax = GlobalMax.ComponentMax(Tri.MaxB);

		const FIntVector CMin = ToCell(Tri.MinB);
		const FIntVector CMax = ToCell(Tri.MaxB);
		for (int32 X = CMin.X; X <= CMax.X; ++X)
		{
			for (int32 Y = CMin.Y; Y <= CMax.Y; ++Y)
			{
				for (int32 Z = CMin.Z; Z <= CMax.Z; ++Z)
				{
					Cells.FindOrAdd(FIntVector(X, Y, Z)).Add(TriIdx);
				}
			}
		}
	}

	bool FTriSpatialGrid::IntersectSegmentTriangle(
		const FVector& Origin,
		const FVector& Dir,
		double SegLen,
		const FAuditTriangle& Tri,
		double& OutT)
	{
		const FVector Edge1 = Tri.V1 - Tri.V0;
		const FVector Edge2 = Tri.V2 - Tri.V0;
		const FVector H = FVector::CrossProduct(Dir, Edge2);
		const double A = FVector::DotProduct(Edge1, H);
		if (FMath::Abs(A) < 1e-8)
		{
			return false;
		}
		const double F = 1.0 / A;
		const FVector S = Origin - Tri.V0;
		const double U = F * FVector::DotProduct(S, H);
		if (U < -1e-4 || U > 1.0 + 1e-4)
		{
			return false;
		}
		const FVector Q = FVector::CrossProduct(S, Edge1);
		const double V = F * FVector::DotProduct(Dir, Q);
		if (V < -1e-4 || (U + V) > 1.0 + 1e-4)
		{
			return false;
		}
		const double T = F * FVector::DotProduct(Edge2, Q);
		if (T <= 0.0 || T >= SegLen)
		{
			return false;
		}
		OutT = T;
		return true;
	}

	bool FTriSpatialGrid::TraceDeepestPiercing(
		const FVector& SegStart,
		const FVector& SegEnd,
		bool bAllowTwoSided,
		TArray<int32>& ScratchVisitedEpoch,
		int32 QueryEpoch,
		double& OutDepthCm,
		FVector& OutHitPos) const
	{
		if (Tris.IsEmpty())
		{
			return false;
		}
		const FVector SegMin = SegStart.ComponentMin(SegEnd);
		const FVector SegMax = SegStart.ComponentMax(SegEnd);
		if (SegMax.X < GlobalMin.X || SegMin.X > GlobalMax.X ||
			SegMax.Y < GlobalMin.Y || SegMin.Y > GlobalMax.Y ||
			SegMax.Z < GlobalMin.Z || SegMin.Z > GlobalMax.Z)
		{
			return false;
		}

		const FVector Delta = SegEnd - SegStart;
		const double SegLen = Delta.Size();
		if (SegLen < 0.2)
		{
			return false;
		}
		const FVector Dir = Delta / SegLen;

		const FIntVector CMin = ToCell(SegMin);
		const FIntVector CMax = ToCell(SegMax);

		bool bAnyHit = false;
		double BestT = SegLen;
		for (int32 X = CMin.X; X <= CMax.X; ++X)
		{
			for (int32 Y = CMin.Y; Y <= CMax.Y; ++Y)
			{
				for (int32 Z = CMin.Z; Z <= CMax.Z; ++Z)
				{
					const TArray<int32>* Bucket = Cells.Find(FIntVector(X, Y, Z));
					if (!Bucket)
					{
						continue;
					}
					for (int32 TriIdx : *Bucket)
					{
						if (ScratchVisitedEpoch[TriIdx] == QueryEpoch)
						{
							continue;
						}
						ScratchVisitedEpoch[TriIdx] = QueryEpoch;

						const FAuditTriangle& Tri = Tris[TriIdx];
						if (SegMax.X < Tri.MinB.X || SegMin.X > Tri.MaxB.X ||
							SegMax.Y < Tri.MinB.Y || SegMin.Y > Tri.MaxB.Y ||
							SegMax.Z < Tri.MinB.Z || SegMin.Z > Tri.MaxB.Z)
						{
							continue;
						}
						if (!bAllowTwoSided && FVector::DotProduct(Dir, Tri.Normal) < 0.08)
						{
							continue;
						}
						double T = 0.0;
						if (IntersectSegmentTriangle(SegStart, Dir, SegLen, Tri, T) && T < BestT)
						{
							BestT = T;
							bAnyHit = true;
						}
					}
				}
			}
		}

		if (bAnyHit)
		{
			OutDepthCm = SegLen - BestT;
			OutHitPos = SegStart + Dir * BestT;
			return true;
		}
		return false;
	}

	bool FTriSpatialGrid::TraceAnyHit(
		const FVector& SegStart,
		const FVector& SegEnd,
		double MinHitT,
		bool bAllowTwoSided,
		TArray<int32>& ScratchVisitedEpoch,
		int32 QueryEpoch) const
	{
		if (Tris.IsEmpty())
		{
			return false;
		}
		const FVector SegMin = SegStart.ComponentMin(SegEnd);
		const FVector SegMax = SegStart.ComponentMax(SegEnd);
		if (SegMax.X < GlobalMin.X || SegMin.X > GlobalMax.X ||
			SegMax.Y < GlobalMin.Y || SegMin.Y > GlobalMax.Y ||
			SegMax.Z < GlobalMin.Z || SegMin.Z > GlobalMax.Z)
		{
			return false;
		}

		const FVector Delta = SegEnd - SegStart;
		const double SegLen = Delta.Size();
		if (SegLen < 0.2)
		{
			return false;
		}
		const FVector Dir = Delta / SegLen;

		const FIntVector CMin = ToCell(SegMin);
		const FIntVector CMax = ToCell(SegMax);

		for (int32 X = CMin.X; X <= CMax.X; ++X)
		{
			for (int32 Y = CMin.Y; Y <= CMax.Y; ++Y)
			{
				for (int32 Z = CMin.Z; Z <= CMax.Z; ++Z)
				{
					const TArray<int32>* Bucket = Cells.Find(FIntVector(X, Y, Z));
					if (!Bucket)
					{
						continue;
					}
					for (int32 TriIdx : *Bucket)
					{
						if (ScratchVisitedEpoch[TriIdx] == QueryEpoch)
						{
							continue;
						}
						ScratchVisitedEpoch[TriIdx] = QueryEpoch;

						const FAuditTriangle& Tri = Tris[TriIdx];
						if (SegMax.X < Tri.MinB.X || SegMin.X > Tri.MaxB.X ||
							SegMax.Y < Tri.MinB.Y || SegMin.Y > Tri.MaxB.Y ||
							SegMax.Z < Tri.MinB.Z || SegMin.Z > Tri.MaxB.Z)
						{
							continue;
						}
						if (!bAllowTwoSided && FVector::DotProduct(Dir, Tri.Normal) < 0.05)
						{
							continue;
						}
						double T = 0.0;
						if (IntersectSegmentTriangle(SegStart, Dir, SegLen, Tri, T) && T >= MinHitT)
						{
							return true;
						}
					}
				}
			}
		}
		return false;
	}

	FVector ClosestPointOnSegment(const FVector& P, const FVector& A, const FVector& B, double& OutT)
	{
		const FVector AB = B - A;
		const double LenSq = AB.SizeSquared();
		if (LenSq < 1e-8)
		{
			OutT = 0.0;
			return A;
		}
		OutT = FMath::Clamp(FVector::DotProduct(P - A, AB) / LenSq, 0.0, 1.0);
		return A + AB * OutT;
	}

	double SignedDistToCapsule(const FVector& P, const FAuditCapsule& Cap)
	{
		double T = 0.0;
		const FVector Closest = ClosestPointOnSegment(P, Cap.A, Cap.B, T);
		const double Rad = FMath::Lerp((double)Cap.R0, (double)Cap.R1, T);
		return FVector::Dist(P, Closest) - Rad;
	}

	float ComputePercentile(TArray<float>& Values, float Pct01)
	{
		if (Values.IsEmpty())
		{
			return 0.0f;
		}
		Values.Sort();
		const int32 Idx = FMath::Clamp(FMath::RoundToInt((Values.Num() - 1) * Pct01), 0, Values.Num() - 1);
		return Values[Idx];
	}
}
