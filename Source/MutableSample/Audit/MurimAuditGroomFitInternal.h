// Internal geometry, slot-classification & JSON helpers for native 3D Groom Fit QA.
#pragma once

#include "Audit/MurimAuditInternal.h"

namespace MurimGroomAuditInternal
{
	using namespace MurimAuditInternal;

	enum class EGroomSlotKind : uint8
	{
		None = 0,
		HeadSkin,
		Hair,
		Beard,
		Mustache,
		Eyebrows,
		Eyelashes
	};

	static EGroomSlotKind ClassifyGroomSlot(const USkeletalMesh* SkelMesh, const FSkelMeshRenderSection& Sec, FString& OutSlotName)
	{
		OutSlotName.Empty();
		FString MatName;
		const TArray<FSkeletalMaterial>& Mats = SkelMesh->GetMaterials();
		if (Mats.IsValidIndex(Sec.MaterialIndex))
		{
			OutSlotName = Mats[Sec.MaterialIndex].MaterialSlotName.ToString();
			if (Mats[Sec.MaterialIndex].MaterialInterface)
			{
				MatName = Mats[Sec.MaterialIndex].MaterialInterface->GetName();
			}
		}

		const FString Key = (OutSlotName + TEXT(" ") + MatName).ToLower();
		if (Key.Contains(TEXT("headskin")) || Key.Contains(TEXT("head_skin")))
		{
			return EGroomSlotKind::HeadSkin;
		}
		if (Key.Contains(TEXT("eyelash")) || Key.Contains(TEXT("lash")))
		{
			return EGroomSlotKind::Eyelashes;
		}
		if (Key.Contains(TEXT("teeth")) || Key.Contains(TEXT("eye_")) ||
			Key.Contains(TEXT("saliva")) || Key.Contains(TEXT("cartilage")) ||
			Key.Contains(TEXT("bodyhair")) || Key.Contains(TEXT("m_acc_")))
		{
			return EGroomSlotKind::None;
		}
		if (Key.Contains(TEXT("eyebrow")) || Key.Contains(TEXT("_brow")))
		{
			return EGroomSlotKind::Eyebrows;
		}
		if (Key.Contains(TEXT("mustache")))
		{
			return EGroomSlotKind::Mustache;
		}
		if (Key.Contains(TEXT("beard")) || Key.Contains(TEXT("goatee")))
		{
			return EGroomSlotKind::Beard;
		}
		if (Key.Contains(TEXT("hair")) || Key.Contains(TEXT("scalproot")) || Key.Contains(TEXT("m_hr_")))
		{
			return EGroomSlotKind::Hair;
		}
		return EGroomSlotKind::None;
	}

	static FString GroomKindToString(EGroomSlotKind K)
	{
		switch (K)
		{
		case EGroomSlotKind::Hair:     return TEXT("Hair");
		case EGroomSlotKind::Beard:    return TEXT("Beard");
		case EGroomSlotKind::Mustache:  return TEXT("Mustache");
		case EGroomSlotKind::Eyebrows:  return TEXT("Eyebrows");
		case EGroomSlotKind::Eyelashes: return TEXT("Eyelashes");
		default:                        return TEXT("None");
		}
	}

	static FVector ClosestPointOnTri(const FVector& P, const FVector& A, const FVector& B, const FVector& C)
	{
		const FVector AB = B - A;
		const FVector AC = C - A;
		const FVector AP = P - A;
		const double D1 = FVector::DotProduct(AB, AP);
		const double D2 = FVector::DotProduct(AC, AP);
		if (D1 <= 0.0 && D2 <= 0.0) { return A; }

		const FVector BP = P - B;
		const double D3 = FVector::DotProduct(AB, BP);
		const double D4 = FVector::DotProduct(AC, BP);
		if (D3 >= 0.0 && D4 <= D3) { return B; }

		const double VC = D1 * D4 - D3 * D2;
		if (VC <= 0.0 && D1 >= 0.0 && D3 <= 0.0)
		{
			const double V = D1 / (D1 - D3);
			return A + AB * V;
		}

		const FVector CP = P - C;
		const double D5 = FVector::DotProduct(AB, CP);
		const double D6 = FVector::DotProduct(AC, CP);
		if (D6 >= 0.0 && D5 <= D6) { return C; }

		const double VB = D5 * D2 - D1 * D6;
		if (VB <= 0.0 && D2 >= 0.0 && D6 <= 0.0)
		{
			const double W = D2 / (D2 - D6);
			return A + AC * W;
		}

		const double VA = D3 * D6 - D5 * D4;
		if (VA <= 0.0 && (D4 - D3) >= 0.0 && (D5 - D6) >= 0.0)
		{
			const double W = (D4 - D3) / ((D4 - D3) + (D5 - D6));
			return B + (C - B) * W;
		}

		const double Denom = 1.0 / FMath::Max(VA + VB + VC, 1e-12);
		const double V = VB * Denom;
		const double W = VC * Denom;
		return A + AB * V + AC * W;
	}

	static bool TraceNearestHitCm(
		const FTriSpatialGrid& Grid,
		const FVector& Origin,
		const FVector& Dir,
		double MaxDistCm,
		double MinHitCm,
		TArray<int32>& ScratchEpoch,
		int32 QueryEpoch,
		double& OutHitDistCm,
		FVector& OutHitPos)
	{
		if (Grid.Tris.IsEmpty() || MaxDistCm <= MinHitCm)
		{
			return false;
		}
		const FVector SegEnd = Origin + Dir * MaxDistCm;
		const FVector SegMin = Origin.ComponentMin(SegEnd);
		const FVector SegMax = Origin.ComponentMax(SegEnd);
		if (SegMax.X < Grid.GlobalMin.X || SegMin.X > Grid.GlobalMax.X ||
			SegMax.Y < Grid.GlobalMin.Y || SegMin.Y > Grid.GlobalMax.Y ||
			SegMax.Z < Grid.GlobalMin.Z || SegMin.Z > Grid.GlobalMax.Z)
		{
			return false;
		}

		const FIntVector CMin = FTriSpatialGrid::ToCell(SegMin);
		const FIntVector CMax = FTriSpatialGrid::ToCell(SegMax);
		bool bHit = false;
		double BestT = MaxDistCm + 1.0;

		for (int32 X = CMin.X; X <= CMax.X; ++X)
		{
			for (int32 Y = CMin.Y; Y <= CMax.Y; ++Y)
			{
				for (int32 Z = CMin.Z; Z <= CMax.Z; ++Z)
				{
					const TArray<int32>* Bucket = Grid.Cells.Find(FIntVector(X, Y, Z));
					if (!Bucket) { continue; }
					for (int32 TriIdx : *Bucket)
					{
						if (ScratchEpoch[TriIdx] == QueryEpoch) { continue; }
						ScratchEpoch[TriIdx] = QueryEpoch;
						const FAuditTriangle& Tri = Grid.Tris[TriIdx];
						if (SegMax.X < Tri.MinB.X || SegMin.X > Tri.MaxB.X ||
							SegMax.Y < Tri.MinB.Y || SegMin.Y > Tri.MaxB.Y ||
							SegMax.Z < Tri.MinB.Z || SegMin.Z > Tri.MaxB.Z)
						{
							continue;
						}
						double T = 0.0;
						if (FTriSpatialGrid::IntersectSegmentTriangle(Origin, Dir, MaxDistCm, Tri, T) &&
							T >= MinHitCm && T < BestT)
						{
							BestT = T;
							bHit = true;
						}
					}
				}
			}
		}

		if (bHit)
		{
			OutHitDistCm = BestT;
			OutHitPos = Origin + Dir * BestT;
			return true;
		}
		return false;
	}

	static bool FindNearestSurfacePoint(
		const FTriSpatialGrid& HeadGrid,
		const FVector& P,
		TArray<int32>& ScratchEpoch,
		int32 QueryEpoch,
		double& OutDistCm,
		FVector& OutClosestPt,
		FVector& OutTriNormal)
	{
		if (HeadGrid.Tris.IsEmpty())
		{
			return false;
		}
		const FIntVector BaseCell = FTriSpatialGrid::ToCell(P);
		bool bFound = false;
		double BestDistSq = 1e18;

		const int32 Radii[3] = { 1, 2, 4 };
		for (int32 rIdx = 0; rIdx < 3; ++rIdx)
		{
			const int32 R = Radii[rIdx];
			for (int32 X = BaseCell.X - R; X <= BaseCell.X + R; ++X)
			{
				for (int32 Y = BaseCell.Y - R; Y <= BaseCell.Y + R; ++Y)
				{
					for (int32 Z = BaseCell.Z - R; Z <= BaseCell.Z + R; ++Z)
					{
						const TArray<int32>* Bucket = HeadGrid.Cells.Find(FIntVector(X, Y, Z));
						if (!Bucket) { continue; }
						for (int32 TriIdx : *Bucket)
						{
							if (ScratchEpoch[TriIdx] == QueryEpoch) { continue; }
							ScratchEpoch[TriIdx] = QueryEpoch;
							const FAuditTriangle& Tri = HeadGrid.Tris[TriIdx];
							const FVector Q = ClosestPointOnTri(P, Tri.V0, Tri.V1, Tri.V2);
							const double DSq = FVector::DistSquared(P, Q);
							if (DSq < BestDistSq)
							{
								BestDistSq = DSq;
								OutClosestPt = Q;
								OutTriNormal = Tri.Normal;
								bFound = true;
							}
						}
					}
				}
			}
			const double MaxSafeDist = (double)R * (double)FTriSpatialGrid::CellSize;
			if (bFound && BestDistSq <= MaxSafeDist * MaxSafeDist)
			{
				break;
			}
		}

		if (bFound)
		{
			OutDistCm = FMath::Sqrt(BestDistSq);
			return true;
		}
		return false;
	}

	struct FGroomBucket
	{
		EGroomSlotKind Kind = EGroomSlotKind::None;
		TArray<FString> Slots;
		TArray<uint32> VertIndices;
		FTriSpatialGrid Grid;
	};

	static FString SerializeGroomReportJson(const FMurimGroomFitAuditReport& R)
	{
		FString J = FString::Printf(
			TEXT("{\"valid\":%s,\"overall_passed\":%s,\"worst_status\":\"%s\",\"head_verts\":%d,\"head_tris\":%d,\"categories\":["),
			R.bValidMesh ? TEXT("true") : TEXT("false"),
			R.bOverallPassed ? TEXT("true") : TEXT("false"),
			*EscapeJson(R.WorstStatus),
			R.HeadSkinVertCount,
			R.HeadSkinTriCount);

		for (int32 i = 0; i < R.Categories.Num(); ++i)
		{
			const FMurimGroomCategoryFitResult& C = R.Categories[i];
			if (i > 0) { J += TEXT(","); }
			J += FString::Printf(
				TEXT("{\"category\":\"%s\",\"status\":\"%s\",\"reason\":\"%s\",\"verts\":%d,\"tris\":%d,")
				TEXT("\"poke_verts\":%d,\"severe_poke_verts\":%d,\"max_poke_mm\":%.2f,\"p95_poke_mm\":%.2f,")
				TEXT("\"root_min_mm\":%.2f,\"root_p05_mm\":%.2f,\"root_p10_mm\":%.2f,\"root_p25_mm\":%.2f,")
				TEXT("\"buried_pct\":%.1f,\"slots\":["),
				*EscapeJson(C.Category),
				*EscapeJson(C.Status),
				*EscapeJson(C.FailureReason),
				C.GroomVertCount,
				C.GroomTriCount,
				C.PokeThroughVertCount,
				C.SeverePokeVertCount,
				C.MaxPokeDepthMm,
				C.P95PokeDepthMm,
				C.RootMinDistMm,
				C.RootP05DistMm,
				C.RootP10DistMm,
				C.RootP25DistMm,
				C.BuriedGroomPct);
			for (int32 s = 0; s < C.MaterialSlots.Num(); ++s)
			{
				if (s > 0) { J += TEXT(","); }
				J += FString::Printf(TEXT("\"%s\""), *EscapeJson(C.MaterialSlots[s]));
			}
			J += TEXT("]}");
		}
		J += TEXT("]}");
		return J;
	}
}
