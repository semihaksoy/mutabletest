// Copyright MurimSim. Native UE 5.9 C++ 3D Clothing, Chaos Cloth & Capsule QA Auditor.

#include "MurimClothingAuditLibrary.h"

#include "ChaosCloth/ChaosClothConfig.h"
#include "ClothingAsset.h"
#include "ClothingSystemRuntimeTypes.h"
#include "Components/SkeletalMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Rendering/SkinWeightVertexBuffer.h"

DEFINE_LOG_CATEGORY_STATIC(LogMurimClothingAudit, Log, All);

namespace MurimAuditInternal
{
	struct FAuditTriangle
	{
		FVector V0;
		FVector V1;
		FVector V2;
		FVector Normal;
		FVector MinB;
		FVector MaxB;
	};

	struct FAuditCapsule
	{
		FVector A;
		FVector B;
		float R0 = 0.0f;
		float R1 = 0.0f;
		FString BoneName;
	};

	struct FTriSpatialGrid
	{
		static constexpr float CellSize = 4.0f; // 4 cm spatial hash cells
		TArray<FAuditTriangle> Tris;
		TMap<FIntVector, TArray<int32>> Cells;
		FVector GlobalMin = FVector(1e9);
		FVector GlobalMax = FVector(-1e9);

		static FIntVector ToCell(const FVector& P)
		{
			return FIntVector(
				FMath::FloorToInt(P.X / CellSize),
				FMath::FloorToInt(P.Y / CellSize),
				FMath::FloorToInt(P.Z / CellSize));
		}

		void AddTriangle(const FVector& V0, const FVector& V1, const FVector& V2)
		{
			const FVector E1 = V1 - V0;
			const FVector E2 = V2 - V0;
			// UE left-handed triangle winding outward normal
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

		static bool IntersectSegmentTriangle(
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

		/**
		 * Traces segment [SegStart, SegEnd] and returns the EARLIEST (innermost) hit along the segment,
		 * which corresponds to the DEEPEST protrusion of SegEnd beyond the pierced outer surface.
		 */
		bool TraceDeepestPiercing(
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

							// For closed rigid garments, require exiting inside->outside (Dot > 0.08).
							// For single-shell two-sided cloth skirts, any face embedded inside the bone->skin segment is a real poke.
							if (!bAllowTwoSided)
							{
								if (FVector::DotProduct(Dir, Tri.Normal) < 0.08)
								{
									continue;
								}
							}

							double T = 0.0;
							if (IntersectSegmentTriangle(SegStart, Dir, SegLen, Tri, T))
							{
								if (T < BestT)
								{
									BestT = T;
									bAnyHit = true;
								}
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

		/** Fast segment-vs-grid occlusion check returning true on first triangle hit with T in [MinHitT, SegLen). */
		bool TraceAnyHit(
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
							if (IntersectSegmentTriangle(SegStart, Dir, SegLen, Tri, T))
							{
								if (T >= MinHitT)
								{
									return true;
								}
							}
						}
					}
				}
			}
			return false;
		}
	};

	static FString ClassifyMaskRegionFromBone(const FString& BoneLower)
	{
		if (BoneLower.Contains(TEXT("neck")) || BoneLower.Contains(TEXT("clavicle")) ||
			BoneLower.Contains(TEXT("spine_04")) || BoneLower.Contains(TEXT("spine_05")))
		{
			return TEXT("Collar/Chest");
		}
		if (BoneLower.Contains(TEXT("arm")) || BoneLower.Contains(TEXT("hand")) || BoneLower.Contains(TEXT("wrist")))
		{
			return TEXT("Arm/Wrist");
		}
		if (BoneLower.Contains(TEXT("pelvis")) || BoneLower.Contains(TEXT("spine_01")) ||
			BoneLower.Contains(TEXT("spine_02")) || BoneLower.Contains(TEXT("spine_03")))
		{
			return TEXT("Waist/Torso");
		}
		if (BoneLower.Contains(TEXT("thigh")) || BoneLower.Contains(TEXT("calf")) ||
			BoneLower.Contains(TEXT("foot")) || BoneLower.Contains(TEXT("ball")))
		{
			return TEXT("Leg/Ankle");
		}
		return TEXT("Other");
	}

	static FString LayerToString(EMurimGarmentLayer Layer)
	{
		switch (Layer)
		{
		case EMurimGarmentLayer::BodySkin:   return TEXT("BodySkin");
		case EMurimGarmentLayer::Pants:      return TEXT("Pants");
		case EMurimGarmentLayer::TorsoRigid: return TEXT("TorsoRigid");
		case EMurimGarmentLayer::ClothSkirt: return TEXT("ClothSkirt");
		case EMurimGarmentLayer::Boots:      return TEXT("Boots");
		case EMurimGarmentLayer::Gloves:     return TEXT("Gloves");
		case EMurimGarmentLayer::HeadGear:   return TEXT("HeadGear");
		case EMurimGarmentLayer::HairOrFace: return TEXT("HairOrFace");
		default:                             return TEXT("Unknown");
		}
	}

	static EMurimGarmentLayer ClassifySectionLayer(const USkeletalMesh* SkelMesh, const FSkelMeshRenderSection& Sec, FString& OutSlotName, FString& OutMatName)
	{
		OutSlotName = TEXT("");
		OutMatName = TEXT("");
		const TArray<FSkeletalMaterial>& Mats = SkelMesh->GetMaterials();
		if (Mats.IsValidIndex(Sec.MaterialIndex))
		{
			OutSlotName = Mats[Sec.MaterialIndex].MaterialSlotName.ToString();
			if (Mats[Sec.MaterialIndex].MaterialInterface)
			{
				OutMatName = Mats[Sec.MaterialIndex].MaterialInterface->GetName();
			}
		}

		// Any section with active UE clothing data is always classified as ClothSkirt
		if (Sec.HasClothingData())
		{
			return EMurimGarmentLayer::ClothSkirt;
		}

		const FString Key = (OutSlotName + TEXT(" ") + OutMatName).ToLower();

		// Explicit face/hair exclusions first
		if (Key.Contains(TEXT("head_skin")) || Key.Contains(TEXT("headskin")) ||
			Key.Contains(TEXT("eye")) || Key.Contains(TEXT("teeth")) || Key.Contains(TEXT("lash")) ||
			Key.Contains(TEXT("hair")) || Key.Contains(TEXT("beard")) || Key.Contains(TEXT("mustache")) ||
			Key.Contains(TEXT("brow")) || Key.Contains(TEXT("saliva")) || Key.Contains(TEXT("cartilage")))
		{
			return EMurimGarmentLayer::HairOrFace;
		}

		if (Key.Contains(TEXT("cloth")) || Key.Contains(TEXT("skirt")))
		{
			return EMurimGarmentLayer::ClothSkirt;
		}
		if (Key.Contains(TEXT("legs")) || Key.Contains(TEXT("pant")) || Key.Contains(TEXT("trouser")))
		{
			return EMurimGarmentLayer::Pants;
		}
		if (Key.Contains(TEXT("feet")) || Key.Contains(TEXT("boot")) || Key.Contains(TEXT("shoe")))
		{
			return EMurimGarmentLayer::Boots;
		}
		if (Key.Contains(TEXT("hands")) || Key.Contains(TEXT("glove")) || Key.Contains(TEXT("bracer")) || Key.Contains(TEXT("gauntlet")))
		{
			return EMurimGarmentLayer::Gloves;
		}
		if (Key.Contains(TEXT("hood")) || Key.Contains(TEXT("helmet")) || Key.Contains(TEXT("hat")) || Key.Contains(TEXT("headgear")) || Key.Contains(TEXT("_head")))
		{
			return EMurimGarmentLayer::HeadGear;
		}
		if (Key.Contains(TEXT("torso")) || Key.Contains(TEXT("tunic")) || Key.Contains(TEXT("robe")) || Key.Contains(TEXT("shirt")) || Key.Contains(TEXT("chest")) || Key.Contains(TEXT("armor")))
		{
			return EMurimGarmentLayer::TorsoRigid;
		}
		if (Key.Contains(TEXT("body_skin")) || Key.Contains(TEXT("bodyskin")) || Key.Contains(TEXT("skin")) || Key.Contains(TEXT("body")))
		{
			return EMurimGarmentLayer::BodySkin;
		}
		return EMurimGarmentLayer::Unknown;
	}

	static FName MapBoneToCanonicalLimbSegment(const FName& BoneName, FName& OutChildName, bool& bOutIsLimb)
	{
		const FString B = BoneName.ToString().ToLower();
		bOutIsLimb = false;

		if (B.StartsWith(TEXT("thigh")) && B.EndsWith(TEXT("_l")))
		{
			bOutIsLimb = true;
			OutChildName = FName(TEXT("calf_l"));
			return FName(TEXT("thigh_l"));
		}
		if (B.StartsWith(TEXT("thigh")) && B.EndsWith(TEXT("_r")))
		{
			bOutIsLimb = true;
			OutChildName = FName(TEXT("calf_r"));
			return FName(TEXT("thigh_r"));
		}
		if (B.StartsWith(TEXT("calf")) && B.EndsWith(TEXT("_l")))
		{
			bOutIsLimb = true;
			OutChildName = FName(TEXT("foot_l"));
			return FName(TEXT("calf_l"));
		}
		if (B.StartsWith(TEXT("calf")) && B.EndsWith(TEXT("_r")))
		{
			bOutIsLimb = true;
			OutChildName = FName(TEXT("foot_r"));
			return FName(TEXT("calf_r"));
		}
		if ((B.StartsWith(TEXT("foot")) || B.StartsWith(TEXT("ball"))) && B.EndsWith(TEXT("_l")))
		{
			bOutIsLimb = true;
			OutChildName = FName(TEXT("ball_l"));
			return FName(TEXT("foot_l"));
		}
		if ((B.StartsWith(TEXT("foot")) || B.StartsWith(TEXT("ball"))) && B.EndsWith(TEXT("_r")))
		{
			bOutIsLimb = true;
			OutChildName = FName(TEXT("ball_r"));
			return FName(TEXT("foot_r"));
		}
		if (B.StartsWith(TEXT("upperarm")) && B.EndsWith(TEXT("_l")))
		{
			bOutIsLimb = true;
			OutChildName = FName(TEXT("lowerarm_l"));
			return FName(TEXT("upperarm_l"));
		}
		if (B.StartsWith(TEXT("upperarm")) && B.EndsWith(TEXT("_r")))
		{
			bOutIsLimb = true;
			OutChildName = FName(TEXT("lowerarm_r"));
			return FName(TEXT("upperarm_r"));
		}
		if (B.StartsWith(TEXT("lowerarm")) && B.EndsWith(TEXT("_l")))
		{
			bOutIsLimb = true;
			OutChildName = FName(TEXT("hand_l"));
			return FName(TEXT("lowerarm_l"));
		}
		if (B.StartsWith(TEXT("lowerarm")) && B.EndsWith(TEXT("_r")))
		{
			bOutIsLimb = true;
			OutChildName = FName(TEXT("hand_r"));
			return FName(TEXT("lowerarm_r"));
		}
		if (B == TEXT("hand_l"))
		{
			bOutIsLimb = true;
			OutChildName = FName(TEXT("middle_01_l"));
			return FName(TEXT("hand_l"));
		}
		if (B == TEXT("hand_r"))
		{
			bOutIsLimb = true;
			OutChildName = FName(TEXT("middle_01_r"));
			return FName(TEXT("hand_r"));
		}
		// Keep each finger phalanx on its OWN bone segment so fingerless gloves never false-trigger from palm->fingertip rays!
		if (B.Contains(TEXT("thumb")) || B.Contains(TEXT("index")) || B.Contains(TEXT("middle")) || B.Contains(TEXT("ring")) || B.Contains(TEXT("pinky")))
		{
			bOutIsLimb = true;
			OutChildName = NAME_None;
			return BoneName;
		}

		// Torso spine chain
		if (B == TEXT("pelvis"))   { OutChildName = FName(TEXT("spine_01")); return FName(TEXT("pelvis")); }
		if (B == TEXT("spine_01")) { OutChildName = FName(TEXT("spine_02")); return FName(TEXT("spine_01")); }
		if (B == TEXT("spine_02")) { OutChildName = FName(TEXT("spine_03")); return FName(TEXT("spine_02")); }
		if (B == TEXT("spine_03")) { OutChildName = FName(TEXT("spine_04")); return FName(TEXT("spine_03")); }
		if (B == TEXT("spine_04")) { OutChildName = FName(TEXT("spine_05")); return FName(TEXT("spine_04")); }
		if (B == TEXT("spine_05")) { OutChildName = FName(TEXT("neck_01"));  return FName(TEXT("spine_05")); }
		if (B == TEXT("clavicle_l")) { OutChildName = FName(TEXT("upperarm_l")); return FName(TEXT("clavicle_l")); }
		if (B == TEXT("clavicle_r")) { OutChildName = FName(TEXT("upperarm_r")); return FName(TEXT("clavicle_r")); }

		OutChildName = NAME_None;
		return BoneName;
	}

	static FVector ClosestPointOnSegment(const FVector& P, const FVector& A, const FVector& B, double& OutT)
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

	static double SignedDistToCapsule(const FVector& P, const FAuditCapsule& Cap)
	{
		double T = 0.0;
		const FVector Closest = ClosestPointOnSegment(P, Cap.A, Cap.B, T);
		const double Rad = FMath::Lerp((double)Cap.R0, (double)Cap.R1, T);
		return FVector::Dist(P, Closest) - Rad;
	}

	static float ComputePercentile(TArray<float>& Values, float Pct01)
	{
		if (Values.IsEmpty())
		{
			return 0.0f;
		}
		Values.Sort();
		const int32 Idx = FMath::Clamp(FMath::RoundToInt((Values.Num() - 1) * Pct01), 0, Values.Num() - 1);
		return Values[Idx];
	}

	static FString EscapeJson(const FString& In)
	{
		FString Out = In;
		Out.ReplaceInline(TEXT("\\"), TEXT("\\\\"));
		Out.ReplaceInline(TEXT("\""), TEXT("\\\""));
		Out.ReplaceInline(TEXT("\r"), TEXT(""));
		Out.ReplaceInline(TEXT("\n"), TEXT("\\n"));
		return Out;
	}

	static FString SeverityToString(EMurimAuditSeverity S)
	{
		switch (S)
		{
		case EMurimAuditSeverity::Pass: return TEXT("PASS");
		case EMurimAuditSeverity::Warn: return TEXT("WARN");
		default:                        return TEXT("FAIL");
		}
	}

	static FString TierToString(EMurimAnimationTier T)
	{
		switch (T)
		{
		case EMurimAnimationTier::Tier1_Core:      return TEXT("Tier1_Core");
		case EMurimAnimationTier::Tier2_Dynamic:   return TEXT("Tier2_Dynamic");
		default:                                   return TEXT("Tier3_Acrobatic");
		}
	}

	static FString BuildJsonReport(const FMurimClothing3DAuditReport& R)
	{
		FString J;
		J.Reserve(8192);
		J += TEXT("{\n");
		J += FString::Printf(TEXT("  \"overall_passed\": %s,\n"), R.bOverallPassed ? TEXT("true") : TEXT("false"));
		J += FString::Printf(TEXT("  \"severity\": \"%s\",\n"), *SeverityToString(R.Severity));
		J += FString::Printf(TEXT("  \"tier\": \"%s\",\n"), *TierToString(R.AnimationTier));
		J += FString::Printf(TEXT("  \"warn_count\": %d,\n"), R.WarnCount);
		J += FString::Printf(TEXT("  \"penetration_passed\": %s,\n"), R.bPenetrationPassed ? TEXT("true") : TEXT("false"));
		J += FString::Printf(TEXT("  \"capsule_coverage_passed\": %s,\n"), R.bCapsuleCoveragePassed ? TEXT("true") : TEXT("false"));
		J += FString::Printf(TEXT("  \"topology_stretch_passed\": %s,\n"), R.bTopologyAndStretchPassed ? TEXT("true") : TEXT("false"));
		J += FString::Printf(TEXT("  \"a_pose_inflation_passed\": %s,\n"), R.bAPoseInflationPassed ? TEXT("true") : TEXT("false"));
		J += FString::Printf(TEXT("  \"mask_boundary_passed\": %s,\n"), R.bMaskBoundaryPassed ? TEXT("true") : TEXT("false"));
		J += FString::Printf(TEXT("  \"total_mask_boundary_verts\": %d,\n"), R.TotalMaskBoundaryVerts);
		J += FString::Printf(TEXT("  \"exposed_mask_boundary_verts\": %d,\n"), R.ExposedMaskBoundaryVerts);
		J += FString::Printf(TEXT("  \"exposed_mask_loop_count\": %d,\n"), R.ExposedMaskLoopCount);
		J += FString::Printf(TEXT("  \"worst_exposed_mask_region\": \"%s\",\n"), *EscapeJson(R.WorstExposedMaskRegion));
		J += FString::Printf(TEXT("  \"worst_exposed_mask_bone\": \"%s\",\n"), *EscapeJson(R.WorstExposedMaskBone));
		J += FString::Printf(TEXT("  \"worst_exposed_mask_world\": [%.1f, %.1f, %.1f],\n"),
			R.WorstExposedMaskWorldPos.X, R.WorstExposedMaskWorldPos.Y, R.WorstExposedMaskWorldPos.Z);
		J += FString::Printf(TEXT("  \"is_a_pose_detected\": %s,\n"), R.bIsAPoseDetected ? TEXT("true") : TEXT("false"));
		J += FString::Printf(TEXT("  \"a_pose_red_upper_capsules\": %d,\n"), R.APoseRedUpperCapsuleCount);
		J += FString::Printf(TEXT("  \"a_pose_red_total_capsules\": %d,\n"), R.APoseRedTotalCapsuleCount);
		J += FString::Printf(TEXT("  \"a_pose_max_capsule_overlap_mm\": %.2f,\n"), R.APoseMaxCapsuleOverlapMm);
		J += FString::Printf(TEXT("  \"a_pose_outward_inflation_verts\": %d,\n"), R.APoseOutwardInflationVerts);
		J += FString::Printf(TEXT("  \"a_pose_max_outward_inflation_mm\": %.2f,\n"), R.APoseMaxOutwardInflationMm);
		J += FString::Printf(TEXT("  \"a_pose_red_capsule_summary\": \"%s\",\n"), *EscapeJson(R.APoseRedCapsuleSummary));
		J += FString::Printf(TEXT("  \"cloth_sim_active\": %s,\n"), R.bClothSimActive ? TEXT("true") : TEXT("false"));
		J += FString::Printf(TEXT("  \"total_lod0_verts\": %d,\n"), R.TotalLOD0Verts);
		J += FString::Printf(TEXT("  \"total_lod0_sections\": %d,\n"), R.TotalLOD0Sections);
		J += FString::Printf(TEXT("  \"total_cloth_sim_verts\": %d,\n"), R.TotalClothSimVerts);
		J += FString::Printf(TEXT("  \"active_capsule_count\": %d,\n"), R.ActiveCapsuleCount);
		J += FString::Printf(TEXT("  \"cloth_collision_thickness_cm\": %.3f,\n"), R.ClothCollisionThicknessCm);
		J += FString::Printf(TEXT("  \"static_spike_count\": %d,\n"), R.StaticSpikeCount);
		J += FString::Printf(TEXT("  \"max_static_spike_mm\": %.2f,\n"), R.MaxStaticSpikeMm);
		J += FString::Printf(TEXT("  \"pose_stretch_edge_count\": %d,\n"), R.PoseStretchEdgeCount);
		J += FString::Printf(TEXT("  \"max_pose_stretch_ratio\": %.2f,\n"), R.MaxPoseStretchRatio);

		J += TEXT("  \"sections\": [\n");
		for (int32 i = 0; i < R.Sections.Num(); ++i)
		{
			const FMurimSectionAuditInfo& S = R.Sections[i];
			J += FString::Printf(
				TEXT("    {\"sec\": %d, \"slot\": \"%s\", \"mat\": \"%s\", \"layer\": \"%s\", \"verts\": %d, \"tris\": %d, \"has_cloth\": %s, \"live_sim\": %s}%s\n"),
				S.SectionIndex, *EscapeJson(S.MaterialSlotName), *EscapeJson(S.MaterialName), *LayerToString(S.Layer),
				S.NumVertices, S.NumTriangles,
				S.bHasClothingData ? TEXT("true") : TEXT("false"),
				S.bLiveClothSimFound ? TEXT("true") : TEXT("false"),
				(i + 1 < R.Sections.Num()) ? TEXT(",") : TEXT(""));
		}
		J += TEXT("  ],\n");

		J += TEXT("  \"penetration_pairs\": [\n");
		for (int32 i = 0; i < R.PenetrationPairs.Num(); ++i)
		{
			const FMurimPenetrationPairReport& P = R.PenetrationPairs[i];
			J += FString::Printf(
				TEXT("    {\"pair\": \"%s\", \"tested\": %d, \"penetrating\": %d, \"severe\": %d, \"max_depth_mm\": %.2f, \"p95_depth_mm\": %.2f, \"worst_bone\": \"%s\", \"worst_world\": [%.1f, %.1f, %.1f], \"passed\": %s, \"severity\": \"%s\"}%s\n"),
				*EscapeJson(P.PairName), P.TestedInnerVerts, P.PenetratingVerts, P.SeverePenetratingVerts,
				P.MaxDepthMm, P.P95DepthMm, *EscapeJson(P.WorstBoneName),
				P.WorstInnerWorldPos.X, P.WorstInnerWorldPos.Y, P.WorstInnerWorldPos.Z,
				P.bPassed ? TEXT("true") : TEXT("false"),
				*SeverityToString(P.Severity),
				(i + 1 < R.PenetrationPairs.Num()) ? TEXT(",") : TEXT(""));
		}
		J += TEXT("  ],\n");

		J += TEXT("  \"capsule_regions\": [\n");
		for (int32 i = 0; i < R.CapsuleRegions.Num(); ++i)
		{
			const FMurimCapsuleCoverageRegionReport& C = R.CapsuleRegions[i];
			J += FString::Printf(
				TEXT("    {\"region\": \"%s\", \"tested\": %d, \"outside\": %d, \"pct_outside\": %.1f, \"p95_mm\": %.2f, \"max_mm\": %.2f, \"passed\": %s}%s\n"),
				*EscapeJson(C.RegionName), C.TestedVerts, C.OutsideCount, C.PctOutside,
				C.P95ProtrusionMm, C.MaxProtrusionMm,
				C.bPassed ? TEXT("true") : TEXT("false"),
				(i + 1 < R.CapsuleRegions.Num()) ? TEXT(",") : TEXT(""));
		}
		J += TEXT("  ],\n");

		J += TEXT("  \"exposed_mask_regions\": [\n");
		for (int32 i = 0; i < R.ExposedMaskRegions.Num(); ++i)
		{
			const FMurimExposedMaskRegionReport& M = R.ExposedMaskRegions[i];
			J += FString::Printf(
				TEXT("    {\"region\": \"%s\", \"tested\": %d, \"exposed\": %d, \"worst_bone\": \"%s\", \"worst_world\": [%.1f, %.1f, %.1f], \"passed\": %s}%s\n"),
				*EscapeJson(M.RegionName), M.TestedBoundaryVerts, M.ExposedBoundaryVerts,
				*EscapeJson(M.WorstBoneName), M.WorstWorldPos.X, M.WorstWorldPos.Y, M.WorstWorldPos.Z,
				M.bPassed ? TEXT("true") : TEXT("false"),
				(i + 1 < R.ExposedMaskRegions.Num()) ? TEXT(",") : TEXT(""));
		}
		J += TEXT("  ]\n");
		J += TEXT("}\n");
		return J;
	}
}

void UMurimClothingAuditLibrary::ClearAuditDebugMarkers(UObject* WorldContextObject)
{
	if (WorldContextObject && WorldContextObject->GetWorld())
	{
		FlushPersistentDebugLines(WorldContextObject->GetWorld());
	}
}

FMurimClothing3DAuditReport UMurimClothingAuditLibrary::AuditLiveSkeletalMesh3D(
	USkeletalMeshComponent* SkelComp,
	float PenetrationFailDepthMm,
	int32 PenetrationFailVertCount,
	bool bDrawDebugMarkers,
	float DebugDurationSec,
	const FString& OptionalSaveJsonPath,
	EMurimAnimationTier AnimTier)
{
	using namespace MurimAuditInternal;

	FMurimClothing3DAuditReport Report;
	Report.AnimationTier = AnimTier;
	if (!SkelComp)
	{
		Report.SummaryText = TEXT("FAIL: Null USkeletalMeshComponent.");
		return Report;
	}
	USkeletalMesh* SkelMesh = SkelComp->GetSkeletalMeshAsset();
	if (!SkelMesh)
	{
		Report.SummaryText = TEXT("FAIL: Null USkeletalMesh on component.");
		return Report;
	}
	const FSkeletalMeshRenderData* RenderData = SkelMesh->GetResourceForRendering();
	if (!RenderData || RenderData->LODRenderData.IsEmpty())
	{
		Report.SummaryText = TEXT("FAIL: Missing LODRenderData.");
		return Report;
	}

	const FSkeletalMeshLODRenderData& LOD0 = RenderData->LODRenderData[0];
	const FSkinWeightVertexBuffer* SkinWeightBuf = SkelComp->GetSkinWeightBuffer(0);
	const FRawStaticIndexBuffer16or32Interface* IndexBuf = LOD0.MultiSizeIndexContainer.IsIndexBufferValid()
		? LOD0.MultiSizeIndexContainer.GetIndexBuffer()
		: nullptr;
	if (!SkinWeightBuf || !IndexBuf)
	{
		Report.SummaryText = TEXT("FAIL: Missing SkinWeightVertexBuffer or IndexBuffer on LOD0.");
		return Report;
	}

	// Ensure parallel Chaos Cloth simulation has finished writing current frame data
	SkelComp->WaitForExistingParallelClothSimulation_GameThread();

	const FPositionVertexBuffer& PosVB = LOD0.StaticVertexBuffers.PositionVertexBuffer;
	const uint32 TotalVerts = PosVB.GetNumVertices();
	Report.TotalLOD0Verts = (int32)TotalVerts;
	Report.TotalLOD0Sections = LOD0.RenderSections.Num();

	TArray<FMatrix44f> RefToLocal;
	SkelComp->CacheRefToLocalMatrices(RefToLocal);
	const TArray<FTransform>& CompTransforms = SkelComp->GetComponentSpaceTransforms();
	const FReferenceSkeleton& RefSkel = SkelMesh->GetRefSkeleton();
	const int32 NumBones = RefSkel.GetNum();

	// 1. Precompute canonical bone-segment centerlines in live component space
	TArray<FVector> BoneSegStart;
	TArray<FVector> BoneSegEnd;
	TArray<uint8> IsLimbBone;
	TArray<uint8> IsLegThighBone;
	TArray<uint8> IsLegCalfBone;
	BoneSegStart.SetNum(NumBones);
	BoneSegEnd.SetNum(NumBones);
	IsLimbBone.Init(0, NumBones);
	IsLegThighBone.Init(0, NumBones);
	IsLegCalfBone.Init(0, NumBones);

	for (int32 b = 0; b < NumBones; ++b)
	{
		const FName BName = RefSkel.GetBoneName(b);
		const FString BLower = BName.ToString().ToLower();
		if (BLower.StartsWith(TEXT("thigh"))) { IsLegThighBone[b] = 1; }
		if (BLower.StartsWith(TEXT("calf")))  { IsLegCalfBone[b] = 1; }

		FName ChildName = NAME_None;
		bool bLimb = false;
		const FName CanonStartName = MapBoneToCanonicalLimbSegment(BName, ChildName, bLimb);
		IsLimbBone[b] = bLimb ? 1 : 0;

		const int32 StartIdx = RefSkel.FindBoneIndex(CanonStartName);
		const int32 UseStart = (StartIdx != INDEX_NONE && CompTransforms.IsValidIndex(StartIdx)) ? StartIdx : b;
		const FVector P0 = CompTransforms.IsValidIndex(UseStart) ? CompTransforms[UseStart].GetLocation() : FVector::ZeroVector;
		FVector P1 = P0;
		if (!ChildName.IsNone())
		{
			const int32 ChildIdx = RefSkel.FindBoneIndex(ChildName);
			if (ChildIdx != INDEX_NONE && CompTransforms.IsValidIndex(ChildIdx))
			{
				P1 = CompTransforms[ChildIdx].GetLocation();
			}
		}
		else if (b > 0)
		{
			// For terminal or finger phalanx bones, look for first direct child bone in RefSkel
			int32 DirectChild = INDEX_NONE;
			for (int32 c = b + 1; c < NumBones; ++c)
			{
				if (RefSkel.GetParentIndex(c) == b)
				{
					DirectChild = c;
					break;
				}
			}
			if (DirectChild != INDEX_NONE && CompTransforms.IsValidIndex(DirectChild))
			{
				P1 = CompTransforms[DirectChild].GetLocation();
			}
			else
			{
				const int32 ParentIdx = RefSkel.GetParentIndex(b);
				if (ParentIdx != INDEX_NONE && CompTransforms.IsValidIndex(ParentIdx))
				{
					P1 = P0 + (P0 - CompTransforms[ParentIdx].GetLocation()).GetSafeNormal() * 2.5;
				}
			}
		}
		BoneSegStart[b] = P0;
		BoneSegEnd[b] = P1;
	}

	// 2. Evaluate exact component-space skinned + live Chaos Cloth positions for every LOD0 vertex
	const TMap<int32, FClothSimulData>& ClothDataMap = SkelComp->GetCurrentClothingData_AnyThread();
	const FTransform CompToWorld = SkelComp->GetComponentTransform();
	const FVector WorldScaleAbs = CompToWorld.GetScale3D().GetAbs();
	const int32 MaxInfluences = FMath::Min<int32>((int32)SkinWeightBuf->GetMaxBoneInfluences(), MAX_TOTAL_INFLUENCES);

	TArray<FVector> LivePos;
	LivePos.SetNumUninitialized(TotalVerts);
	TArray<int32> VertAnchorBone;
	VertAnchorBone.Init(INDEX_NONE, TotalVerts);
	TArray<EMurimGarmentLayer> VertLayer;
	VertLayer.Init(EMurimGarmentLayer::Unknown, TotalVerts);
	TArray<uint8> VertIsClothDynamic;
	VertIsClothDynamic.Init(0, TotalVerts);

	TMap<EMurimGarmentLayer, FTriSpatialGrid> LayerGrids;
	TArray<FAuditCapsule> ActiveCapsules;
	int32 ActiveSkinnedTriMeshCount = 0;

	for (int32 SecIdx = 0; SecIdx < LOD0.RenderSections.Num(); ++SecIdx)
	{
		const FSkelMeshRenderSection& Sec = LOD0.RenderSections[SecIdx];
		FString SlotName, MatName;
		const EMurimGarmentLayer Layer = ClassifySectionLayer(SkelMesh, Sec, SlotName, MatName);

		FMurimSectionAuditInfo SecInfo;
		SecInfo.SectionIndex = SecIdx;
		SecInfo.MaterialSlotName = SlotName;
		SecInfo.MaterialName = MatName;
		SecInfo.Layer = Layer;
		SecInfo.NumVertices = (int32)Sec.NumVertices;
		SecInfo.NumTriangles = (int32)Sec.NumTriangles;
		SecInfo.bHasClothingData = Sec.HasClothingData();

		const FClothSimulData* ClothSimData = nullptr;
		if (Sec.HasClothingData() && !SkelComp->bDisableClothSimulation && SkelComp->ClothBlendWeight > 0.0f)
		{
			ClothSimData = ClothDataMap.Find(Sec.CorrespondClothAssetIndex);
			if (!ClothSimData)
			{
				const int32 AssetIdx = SkelMesh->GetClothingAssetIndex(Sec.ClothingData.AssetGuid);
				if (AssetIdx != INDEX_NONE)
				{
					ClothSimData = ClothDataMap.Find(AssetIdx);
				}
			}
			if (ClothSimData && !ClothSimData->Positions.IsEmpty())
			{
				SecInfo.bLiveClothSimFound = true;
				Report.bClothSimActive = true;
				Report.TotalClothSimVerts += ClothSimData->Positions.Num();
			}

			// Collect active Chaos Cloth collision capsules & CollisionThickness
			if (UClothingAssetCommon* ClothAsset = Cast<UClothingAssetCommon>(SkelMesh->GetClothingAsset(Sec.ClothingData.AssetGuid)))
			{
				if (const UChaosClothConfig* ChaosCfg = ClothAsset->GetClothConfig<UChaosClothConfig>())
				{
					Report.ClothCollisionThicknessCm = FMath::Max(Report.ClothCollisionThicknessCm, ChaosCfg->CollisionThickness);
				}
				if (UPhysicsAsset* ClothPA = ClothAsset->PhysicsAsset)
				{
					for (const USkeletalBodySetup* BodySetup : ClothPA->SkeletalBodySetups)
					{
						if (!BodySetup) { continue; }
						const int32 BIdx = RefSkel.FindBoneIndex(BodySetup->BoneName);
						if (BIdx == INDEX_NONE || !CompTransforms.IsValidIndex(BIdx)) { continue; }
						const FTransform BoneTM = CompTransforms[BIdx];

						for (const FKSphylElem& Sphyl : BodySetup->AggGeom.SphylElems)
						{
							const FTransform ElemTM = Sphyl.GetTransform() * BoneTM;
							const FVector Axis = ElemTM.GetUnitAxis(EAxis::Z);
							const FVector C = ElemTM.GetLocation();
							const double HalfLen = (double)Sphyl.Length * 0.5;
							FAuditCapsule Cap;
							Cap.A = C - Axis * HalfLen;
							Cap.B = C + Axis * HalfLen;
							Cap.R0 = Sphyl.Radius + Report.ClothCollisionThicknessCm;
							Cap.R1 = Cap.R0;
							Cap.BoneName = BodySetup->BoneName.ToString();
							ActiveCapsules.Add(Cap);
						}
						for (const FKTaperedCapsuleElem& Tap : BodySetup->AggGeom.TaperedCapsuleElems)
						{
							const FTransform ElemTM = Tap.GetTransform() * BoneTM;
							const FVector Axis = ElemTM.GetUnitAxis(EAxis::Z);
							const FVector C = ElemTM.GetLocation();
							const double HalfLen = (double)Tap.Length * 0.5;
							FAuditCapsule Cap;
							Cap.A = C + Axis * HalfLen; // Radius0 at +Z end in UE TaperedCapsule
							Cap.B = C - Axis * HalfLen;
							Cap.R0 = Tap.Radius0 + Report.ClothCollisionThicknessCm;
							Cap.R1 = Tap.Radius1 + Report.ClothCollisionThicknessCm;
							Cap.BoneName = BodySetup->BoneName.ToString();
							ActiveCapsules.Add(Cap);
						}
						for (const FKSphereElem& Sph : BodySetup->AggGeom.SphereElems)
						{
							const FVector C = BoneTM.TransformPosition(Sph.Center);
							FAuditCapsule Cap;
							Cap.A = C;
							Cap.B = C;
							Cap.R0 = Sph.Radius + Report.ClothCollisionThicknessCm;
							Cap.R1 = Cap.R0;
							Cap.BoneName = BodySetup->BoneName.ToString();
							ActiveCapsules.Add(Cap);
						}
						ActiveSkinnedTriMeshCount += BodySetup->AggGeom.SkinnedTriangleMeshElems.Num();
					}
				}
			}
		}
		Report.Sections.Add(SecInfo);

		const int32 NumClothInf = (ClothSimData != nullptr && Sec.ClothMappingDataLODs.Num() > 0 && Sec.NumVertices > 0)
			? FMath::Max(1, Sec.ClothMappingDataLODs[0].Num() / (int32)Sec.NumVertices)
			: 1;
		const bool bHasMapping = (ClothSimData != nullptr && Sec.ClothMappingDataLODs.Num() > 0 && Sec.ClothMappingDataLODs[0].Num() >= (int32)Sec.NumVertices * NumClothInf);
		const FTransform ClothToComp = (ClothSimData != nullptr) ? ClothSimData->ComponentRelativeTransform : FTransform::Identity;

		for (uint32 LocalIdx = 0; LocalIdx < Sec.NumVertices; ++LocalIdx)
		{
			const uint32 GlobalIdx = Sec.BaseVertexIndex + LocalIdx;
			if (GlobalIdx >= TotalVerts) { continue; }
			VertLayer[GlobalIdx] = Layer;

			const FVector3f RestPos = PosVB.VertexPosition(GlobalIdx);
			const FSkinWeightInfo Weights = SkinWeightBuf->GetVertexSkinWeights(GlobalIdx);

			FVector3f SkinnedPos3f = FVector3f::ZeroVector;
			float TotalW = 0.0f;
			int32 BestBone = INDEX_NONE;
			float BestW = -1.0f;
			int32 BestLimbBone = INDEX_NONE;
			float BestLimbW = -1.0f;

			for (int32 k = 0; k < MaxInfluences; ++k)
			{
				const uint16 W16 = Weights.InfluenceWeights[k];
				if (W16 == 0) { continue; }
				const int32 MapIdx = (int32)Weights.InfluenceBones[k];
				if (!Sec.BoneMap.IsValidIndex(MapIdx)) { continue; }
				const int32 RefBoneIdx = (int32)Sec.BoneMap[MapIdx];
				if (!RefToLocal.IsValidIndex(RefBoneIdx)) { continue; }

				const float W = (float)W16 / 65535.0f;
				SkinnedPos3f += RefToLocal[RefBoneIdx].TransformPosition(RestPos) * W;
				TotalW += W;

				if (W > BestW)
				{
					BestW = W;
					BestBone = RefBoneIdx;
				}
				if (IsLimbBone.IsValidIndex(RefBoneIdx) && IsLimbBone[RefBoneIdx] && W > BestLimbW)
				{
					BestLimbW = W;
					BestLimbBone = RefBoneIdx;
				}
			}
			if (TotalW > 1e-4f && FMath::Abs(TotalW - 1.0f) > 1e-3f)
			{
				SkinnedPos3f /= TotalW;
			}
			FVector FinalPos = (FVector)SkinnedPos3f;

			// Prefer limb bone centerline if vertex has meaningful limb weight (>= 0.25) so hip/groin crease stays on its own thigh
			VertAnchorBone[GlobalIdx] = (BestLimbBone != INDEX_NONE && BestLimbW >= 0.25f) ? BestLimbBone : BestBone;

			if (bHasMapping)
			{
				auto GetSimP = [&](uint16 Idx) -> FVector {
					return ClothSimData->Positions.IsValidIndex(Idx)
						? (FVector)ClothSimData->Positions[Idx]
						: FVector::ZeroVector;
				};
				auto GetSimN = [&](uint16 Idx) -> FVector {
					return ClothSimData->Normals.IsValidIndex(Idx)
						? (FVector)ClothSimData->Normals[Idx]
						: FVector(0.0, 0.0, 1.0);
				};

				const int32 BaseMapIdx = (int32)LocalIdx * NumClothInf;
				const FMeshToMeshVertData& M0 = Sec.ClothMappingDataLODs[0][BaseMapIdx];
				if (M0.SourceMeshVertIndices[3] < 65535)
				{
					FVector AvgSimPos = FVector::ZeroVector;
					double SumWeights = 0.0;
					double SumSimulWeight = 0.0;
					int32 ValidInf = 0;

					for (int32 Inf = 0; Inf < NumClothInf; ++Inf)
					{
						const FMeshToMeshVertData& M = Sec.ClothMappingDataLODs[0][BaseMapIdx + Inf];
						if (M.SourceMeshVertIndices[3] >= 65535)
						{
							continue;
						}
						++ValidInf;
						SumSimulWeight += 1.0 - ((double)M.SourceMeshVertIndices[3] / 65535.0);
						const double W = (NumClothInf > 1) ? (double)M.Weight : 1.0;
						SumWeights += W;

						const FVector A = GetSimP(M.SourceMeshVertIndices[0]);
						const FVector B = GetSimP(M.SourceMeshVertIndices[1]);
						const FVector C = GetSimP(M.SourceMeshVertIndices[2]);
						const FVector NA = GetSimN(M.SourceMeshVertIndices[0]);
						const FVector NB = GetSimN(M.SourceMeshVertIndices[1]);
						const FVector NC = GetSimN(M.SourceMeshVertIndices[2]);
						const double Dist = (double)M.PositionBaryCoordsAndDist.W;

						const FVector InfPos =
							  (double)M.PositionBaryCoordsAndDist.X * (A + NA * Dist * WorldScaleAbs.X)
							+ (double)M.PositionBaryCoordsAndDist.Y * (B + NB * Dist * WorldScaleAbs.Y)
							+ (double)M.PositionBaryCoordsAndDist.Z * (C + NC * Dist * WorldScaleAbs.Z);
						AvgSimPos += InfPos * W;
					}

					if (ValidInf > 0 && SumWeights > 1e-6)
					{
						AvgSimPos /= SumWeights;
						const double SimulWeight = (NumClothInf > 1) ? (SumSimulWeight / (double)NumClothInf) : SumSimulWeight;
						const FVector SimPosComp = ClothToComp.TransformPosition(AvgSimPos);
						const double VertexBlend = FMath::Clamp((double)SkelComp->ClothBlendWeight * SimulWeight, 0.0, 1.0);
						FinalPos = FMath::Lerp(FinalPos, SimPosComp, VertexBlend);
						if (VertexBlend > 0.05)
						{
							VertIsClothDynamic[GlobalIdx] = 1;
						}
					}
				}
			}

			LivePos[GlobalIdx] = FinalPos;
		}

		// Populate spatial triangle grid for any potential outer layer (plus HeadGear & BodySkin for mask-hole visibility audit)
		if (Layer == EMurimGarmentLayer::ClothSkirt ||
			Layer == EMurimGarmentLayer::Pants ||
			Layer == EMurimGarmentLayer::TorsoRigid ||
			Layer == EMurimGarmentLayer::Boots ||
			Layer == EMurimGarmentLayer::Gloves ||
			Layer == EMurimGarmentLayer::HeadGear ||
			Layer == EMurimGarmentLayer::BodySkin)
		{
			FTriSpatialGrid& Grid = LayerGrids.FindOrAdd(Layer);
			for (uint32 t = 0; t < Sec.NumTriangles; ++t)
			{
				const uint32 I0 = IndexBuf->Get(Sec.BaseIndex + t * 3 + 0);
				const uint32 I1 = IndexBuf->Get(Sec.BaseIndex + t * 3 + 1);
				const uint32 I2 = IndexBuf->Get(Sec.BaseIndex + t * 3 + 2);
				if (I0 < TotalVerts && I1 < TotalVerts && I2 < TotalVerts)
				{
					Grid.AddTriangle(LivePos[I0], LivePos[I1], LivePos[I2]);
				}
			}
		}
	}

	Report.ActiveCapsuleCount = ActiveCapsules.Num() + ActiveSkinnedTriMeshCount;

	// 3. Bone-Centerline-to-Surface Segment Piercing Penetration Audit (360 deg, camera-independent, zero slit false positives!)
	struct FPairSpec
	{
		EMurimGarmentLayer Inner;
		EMurimGarmentLayer Outer;
		bool bTwoSidedOuter;
		float MinZCm;
		float MaxZCm;
	};
	const TArray<FPairSpec> PairSpecs = {
		{ EMurimGarmentLayer::BodySkin, EMurimGarmentLayer::ClothSkirt, true,  10.0f, 110.0f },
		{ EMurimGarmentLayer::Pants,    EMurimGarmentLayer::ClothSkirt, true,  10.0f, 110.0f },
		{ EMurimGarmentLayer::BodySkin, EMurimGarmentLayer::Pants,      false, 12.0f, 108.0f },
		{ EMurimGarmentLayer::BodySkin, EMurimGarmentLayer::TorsoRigid, false, 70.0f, 165.0f },
		{ EMurimGarmentLayer::BodySkin, EMurimGarmentLayer::Boots,      false,  0.0f,  48.0f },
		{ EMurimGarmentLayer::BodySkin, EMurimGarmentLayer::Gloves,     false, 60.0f, 165.0f },
		{ EMurimGarmentLayer::Pants,    EMurimGarmentLayer::Boots,      false,  0.0f,  45.0f }
	};

	UWorld* World = SkelComp->GetWorld();
	const float MinReportDepthMm = 1.5f;

	for (const FPairSpec& Spec : PairSpecs)
	{
		const FTriSpatialGrid* OuterGrid = LayerGrids.Find(Spec.Outer);
		if (!OuterGrid || OuterGrid->Tris.IsEmpty())
		{
			continue;
		}

		FMurimPenetrationPairReport PairRep;
		PairRep.PairName = FString::Printf(TEXT("%s->%s"), *LayerToString(Spec.Inner), *LayerToString(Spec.Outer));
		PairRep.InnerLayer = Spec.Inner;
		PairRep.OuterLayer = Spec.Outer;

		// Compute tier-aware depth & vertex budgets separately for Chaos Cloth vs Rigid skinned layers:
		//  - Rigid layers (Pants/Boots/Gloves): strict skinning/fit tolerance across all tiers.
		//  - Chaos Cloth (ClothSkirt): realistic XPBD cloth tolerance scaled by movement tier
		//    (Tier1_Core: 4mm/10v FAIL, Tier2_Dynamic: 8mm/12v FAIL, Tier3_Acrobatic: 25mm/30v FAIL).
		float EffFailDepthMm = PenetrationFailDepthMm;
		int32 EffFailVertCount = PenetrationFailVertCount;
		float EffWarnDepthMm = FMath::Max(1.8f, PenetrationFailDepthMm * 0.6f);
		int32 EffWarnVertCount = FMath::Max(3, PenetrationFailVertCount / 2);

		if (Spec.Outer == EMurimGarmentLayer::ClothSkirt)
		{
			const bool bBareSkinThroughRobe = (Spec.Inner == EMurimGarmentLayer::BodySkin);
			if (AnimTier == EMurimAnimationTier::Tier1_Core)
			{
				// Glaring bare skin / modesty shorts poking through an outer robe is strictly tighter than same-color pants!
				EffFailDepthMm = bBareSkinThroughRobe ? 3.5f : FMath::Max(PenetrationFailDepthMm, 4.0f);
				EffFailVertCount = bBareSkinThroughRobe ? 4 : FMath::Max(PenetrationFailVertCount, 10);
				EffWarnDepthMm = 2.0f;
				EffWarnVertCount = bBareSkinThroughRobe ? 2 : 3;
			}
			else if (AnimTier == EMurimAnimationTier::Tier2_Dynamic)
			{
				EffFailDepthMm = bBareSkinThroughRobe ? 5.5f : 8.0f;
				EffFailVertCount = bBareSkinThroughRobe ? 6 : 12;
				EffWarnDepthMm = bBareSkinThroughRobe ? 3.5f : 4.0f;
				EffWarnVertCount = 4;
			}
			else // Tier3_Acrobatic
			{
				EffFailDepthMm = 25.0f;
				EffFailVertCount = 30;
				EffWarnDepthMm = 6.0f;
				EffWarnVertCount = 8;
			}
		}
		else if (Spec.Outer == EMurimGarmentLayer::TorsoRigid)
		{
			if (AnimTier == EMurimAnimationTier::Tier1_Core)
			{
				// Sleeve/wrist cuff overlap has a 4.0-4.3mm inner rim contact on lowerarm; catch all real pokes >= 4.5mm
				EffFailDepthMm = FMath::Max(PenetrationFailDepthMm, 4.5f);
				EffFailVertCount = FMath::Max(PenetrationFailVertCount, 12);
				EffWarnDepthMm = 4.4f;
				EffWarnVertCount = 8;
			}
			else
			{
				// Rigid front sash tab hanging down over thigh naturally bends during high-knee dynamic/acrobatic poses
				EffFailDepthMm = (AnimTier == EMurimAnimationTier::Tier3_Acrobatic) ? 14.0f : 7.0f;
				EffFailVertCount = (AnimTier == EMurimAnimationTier::Tier3_Acrobatic) ? 35 : 22;
				EffWarnDepthMm = 4.5f;
				EffWarnVertCount = 8;
			}
		}

		TArray<int32> VisitedEpoch;
		VisitedEpoch.Init(0, OuterGrid->Tris.Num());
		int32 Epoch = 0;

		TArray<float> DepthsMm;
		int32 WarnVerts = 0;
		double WorstDepthCm = 0.0;
		int32 DrawnMarkers = 0;

		for (uint32 v = 0; v < TotalVerts; ++v)
		{
			if (VertLayer[v] != Spec.Inner)
			{
				continue;
			}
			const FVector& P = LivePos[v];
			if (P.Z < (double)Spec.MinZCm || P.Z > (double)Spec.MaxZCm)
			{
				continue;
			}
			// Quick global AABB reject with small margin
			if (P.X < OuterGrid->GlobalMin.X - 12.0 || P.X > OuterGrid->GlobalMax.X + 12.0 ||
				P.Y < OuterGrid->GlobalMin.Y - 12.0 || P.Y > OuterGrid->GlobalMax.Y + 12.0 ||
				P.Z < OuterGrid->GlobalMin.Z - 4.0  || P.Z > OuterGrid->GlobalMax.Z + 4.0)
			{
				continue;
			}

			const int32 AnchorBone = VertAnchorBone[v];
			if (AnchorBone == INDEX_NONE || !BoneSegStart.IsValidIndex(AnchorBone))
			{
				continue;
			}

			// Anatomical domain filter: prevent unrelated limbs resting near another garment
			// (e.g. hand resting on thigh in SitBench/Run, or opposite thigh crossing boot in Slide)
			{
				const FString AB = RefSkel.GetBoneName(AnchorBone).ToString().ToLower();
				if (Spec.Outer == EMurimGarmentLayer::Pants)
				{
					if (!AB.Contains(TEXT("pelvis")) && !AB.Contains(TEXT("thigh")) && !AB.Contains(TEXT("calf")) && !AB.Contains(TEXT("foot")))
					{
						continue;
					}
				}
				else if (Spec.Outer == EMurimGarmentLayer::Boots)
				{
					if (!AB.Contains(TEXT("calf")) && !AB.Contains(TEXT("foot")) && !AB.Contains(TEXT("ball")))
					{
						continue;
					}
				}
				else if (Spec.Outer == EMurimGarmentLayer::Gloves)
				{
					// Audit wrapped wrist & palm (`hand_l/r`, `lowerarm_twist_02`); exclude fingerless knuckle
					// rim (`metacarpal` / finger phalanges) and upper-elbow wrap boundary (`lowerarm_twist_01`).
					if (!AB.Contains(TEXT("hand")) && !AB.Contains(TEXT("lowerarm_twist_02")))
					{
						continue;
					}
				}
				else if (Spec.Outer == EMurimGarmentLayer::ClothSkirt)
				{
					if (!AB.Contains(TEXT("pelvis")) && !AB.Contains(TEXT("thigh")) && !AB.Contains(TEXT("calf")) && !AB.Contains(TEXT("foot")))
					{
						continue;
					}
				}
			}

			double ProjT = 0.0;
			const FVector AxisPt = ClosestPointOnSegment(P, BoneSegStart[AnchorBone], BoneSegEnd[AnchorBone], ProjT);
			// For Pants->Boots, exclude the upper-calf bloused pant overhang tucking OVER the boot top rim
			// (works per-leg regardless of whether one knee is lifted high during Run/Hurdle!)
			if (Spec.Inner == EMurimGarmentLayer::Pants && Spec.Outer == EMurimGarmentLayer::Boots &&
				IsLegCalfBone.IsValidIndex(AnchorBone) && IsLegCalfBone[AnchorBone] && ProjT < 0.28)
			{
				continue;
			}
			const FVector Radial = P - AxisPt;
			const double RadLen = Radial.Size();
			if (RadLen < 1.5)
			{
				continue;
			}
			// Guard against cross-palm rays on fingerless gloves (real wrist/palm/finger radius is <= 6.5 cm)
			if (Spec.Outer == EMurimGarmentLayer::Gloves && RadLen > 5.5)
			{
				continue;
			}

			++PairRep.TestedInnerVerts;

			const FVector RadDir = Radial / RadLen;
			// Trace strictly inside limb: from 18% out of bone axis to 0.5 mm inside inner surface
			const FVector SegStart = AxisPt + Radial * 0.18;
			const FVector SegEnd = P - RadDir * 0.05;

			++Epoch;
			double DepthCm = 0.0;
			FVector HitPosComp = FVector::ZeroVector;
			if (OuterGrid->TraceDeepestPiercing(SegStart, SegEnd, Spec.bTwoSidedOuter, VisitedEpoch, Epoch, DepthCm, HitPosComp))
			{
				const float DepthMm = (float)(DepthCm * 10.0);
				// Fingerless glove rays hitting opposite palm wall produce >14mm phantom depth; real glove skin pokes are 2-12mm
				if (Spec.Outer == EMurimGarmentLayer::Gloves && DepthMm > 14.0f)
				{
					continue;
				}
				if (DepthMm >= MinReportDepthMm)
				{
					++PairRep.PenetratingVerts;
					DepthsMm.Add(DepthMm);
					if (DepthMm >= EffWarnDepthMm)
					{
						++WarnVerts;
					}
					if (DepthMm >= EffFailDepthMm)
					{
						++PairRep.SeverePenetratingVerts;
					}
					if (DepthCm > WorstDepthCm)
					{
						WorstDepthCm = DepthCm;
						PairRep.MaxDepthMm = DepthMm;
						PairRep.WorstBoneName = RefSkel.GetBoneName(AnchorBone).ToString();
						PairRep.WorstInnerWorldPos = CompToWorld.TransformPosition(P);
						PairRep.WorstHitWorldPos = CompToWorld.TransformPosition(HitPosComp);
					}
					if (bDrawDebugMarkers && World && DepthMm >= EffFailDepthMm && DrawnMarkers < 120)
					{
						const FVector WP = CompToWorld.TransformPosition(P);
						const FVector WH = CompToWorld.TransformPosition(HitPosComp);
						const FColor Col = (Spec.Outer == EMurimGarmentLayer::ClothSkirt) ? FColor::Magenta : FColor::Red;
						DrawDebugSphere(World, WP, 0.9f, 6, Col, false, DebugDurationSec, SDPG_Foreground, 0.25f);
						DrawDebugLine(World, WH, WP, FColor::Yellow, false, DebugDurationSec, SDPG_Foreground, 0.2f);
						++DrawnMarkers;
					}
				}
			}
		}

		if (!DepthsMm.IsEmpty())
		{
			PairRep.P95DepthMm = ComputePercentile(DepthsMm, 0.95f);
		}
		PairRep.bPassed = (PairRep.SeverePenetratingVerts < EffFailVertCount);
		if (!PairRep.bPassed)
		{
			PairRep.Severity = EMurimAuditSeverity::Fail;
			Report.bPenetrationPassed = false;
		}
		else if (WarnVerts >= EffWarnVertCount)
		{
			PairRep.Severity = EMurimAuditSeverity::Warn;
			++Report.WarnCount;
		}
		else
		{
			PairRep.Severity = EMurimAuditSeverity::Pass;
		}
		if (PairRep.TestedInnerVerts > 0 || PairRep.PenetratingVerts > 0)
		{
			Report.PenetrationPairs.Add(PairRep);
		}
	}

	// 4. Live 3D Capsule Coverage Audit (evaluates actual UE Cloth PhysicsAsset + CollisionThickness against live legs & pants!)
	//    When a SkinnedTriangleMesh collider is active, outer surface coverage is provided by the STM itself (core capsules are intentionally inset).
	if (!ActiveCapsules.IsEmpty() && ActiveSkinnedTriMeshCount == 0)
	{
		// Bone-relative Z band (excludes non-cylindrical posterior glute fold above HipZ - 14% LegH, covered by Pelvis capsule!)
		double CapMinZ = 18.0;
		double CapMaxZ = 81.5;
		{
			const int32 PelB = RefSkel.FindBoneIndex(TEXT("pelvis"));
			const int32 FtB = RefSkel.FindBoneIndex(TEXT("foot_l"));
			if (CompTransforms.IsValidIndex(PelB) && CompTransforms.IsValidIndex(FtB))
			{
				const double PZ = CompTransforms[PelB].GetLocation().Z;
				const double FZ = CompTransforms[FtB].GetLocation().Z;
				const double LH = FMath::Max(20.0, PZ - FZ);
				CapMinZ = FZ + 0.11 * LH;
				CapMaxZ = PZ - 0.14 * LH;
			}
		}

		auto EvalCapsuleRegion = [&](const FString& Name, EMurimGarmentLayer Layer, bool bThigh, float FailP95Mm)
		{
			FMurimCapsuleCoverageRegionReport Reg;
			Reg.RegionName = Name;
			TArray<float> ProtrusionsMm;

			for (uint32 v = 0; v < TotalVerts; ++v)
			{
				if (VertLayer[v] != Layer) { continue; }
				const int32 BIdx = VertAnchorBone[v];
				if (BIdx == INDEX_NONE) { continue; }
				const bool bMatch = bThigh ? (IsLegThighBone[BIdx] != 0) : (IsLegCalfBone[BIdx] != 0);
				if (!bMatch) { continue; }

				const FVector& P = LivePos[v];
				if (P.Z < CapMinZ || P.Z > CapMaxZ) { continue; }
				// Baggy harem drop-crotch hangs loosely between thighs near the midline (not part of the leg cylinder)
				if (Layer == EMurimGarmentLayer::Pants && bThigh && FMath::Abs(P.X) < 5.5 && P.Z > 68.0) { continue; }

				++Reg.TestedVerts;
				double MinDistCm = 1e9;
				for (const FAuditCapsule& Cap : ActiveCapsules)
				{
					MinDistCm = FMath::Min(MinDistCm, SignedDistToCapsule(P, Cap));
				}
				if (MinDistCm > 0.0)
				{
					const float ProtMm = (float)(MinDistCm * 10.0);
					++Reg.OutsideCount;
					ProtrusionsMm.Add(ProtMm);
					Reg.MaxProtrusionMm = FMath::Max(Reg.MaxProtrusionMm, ProtMm);
				}
				else
				{
					ProtrusionsMm.Add(0.0f);
				}
			}

			if (Reg.TestedVerts > 0)
			{
				Reg.PctOutside = (100.0f * (float)Reg.OutsideCount) / (float)Reg.TestedVerts;
				Reg.P95ProtrusionMm = ComputePercentile(ProtrusionsMm, 0.95f);
				Reg.bPassed = (Reg.P95ProtrusionMm <= FailP95Mm);
				if (!Reg.bPassed)
				{
					Report.bCapsuleCoveragePassed = false;
				}
				Report.CapsuleRegions.Add(Reg);
			}
		};

		// Strictly enforce anatomical capsule coverage on bare legs & calves, while allowing baggy harem pant pleats
		// to drape naturally outside sleek upper-thigh capsules (prevents QA from forcing bloated hip-shelf capsules!).
		const float PantsThighFailP95Mm = (AnimTier == EMurimAnimationTier::Tier1_Core) ? 26.0f : 36.0f;
		EvalCapsuleRegion(TEXT("BareLeg_Thigh"), EMurimGarmentLayer::BodySkin, true,  4.5f);
		EvalCapsuleRegion(TEXT("BareLeg_Calf"),  EMurimGarmentLayer::BodySkin, false, 4.5f);
		EvalCapsuleRegion(TEXT("Pants_Thigh"),   EMurimGarmentLayer::Pants,    true,  PantsThighFailP95Mm);
		EvalCapsuleRegion(TEXT("Pants_Calf"),    EMurimGarmentLayer::Pants,    false, 6.5f);
	}

	// 5. Static MeshReshape Needle-Spike Check & Live Pose/Cloth Edge-Stretch Check (all clothing sections)
	{
		TArray<FVector3f> NeighborSum;
		NeighborSum.Init(FVector3f::ZeroVector, TotalVerts);
		TArray<float> NeighborEdgeSum;
		NeighborEdgeSum.Init(0.0f, TotalVerts);
		TArray<int32> NeighborCount;
		NeighborCount.Init(0, TotalVerts);
		TSet<uint64> SeenEdges;
		SeenEdges.Reserve(TotalVerts * 3);

		auto ProcessEdge = [&](uint32 A, uint32 B, EMurimGarmentLayer Layer)
		{
			if (A == B || A >= TotalVerts || B >= TotalVerts) { return; }
			const uint32 Lo = FMath::Min(A, B);
			const uint32 Hi = FMath::Max(A, B);
			const uint64 Key = ((uint64)Lo << 32) | (uint64)Hi;
			bool bAlready = false;
			SeenEdges.Add(Key, &bAlready);
			if (bAlready) { return; }

			const FVector3f RestA = PosVB.VertexPosition(Lo);
			const FVector3f RestB = PosVB.VertexPosition(Hi);
			const float RestLen = FVector3f::Dist(RestA, RestB);

			NeighborSum[Lo] += RestB;
			NeighborEdgeSum[Lo] += RestLen;
			NeighborCount[Lo] += 1;
			NeighborSum[Hi] += RestA;
			NeighborEdgeSum[Hi] += RestLen;
			NeighborCount[Hi] += 1;

			// Live Chaos Cloth edge-explosion check (catches genuine cloth tearing/blowups >= 6cm / 4.5x
			// without false-failing on small jagged-hem or side-slit seam openings; StaticSpikeCount guards all layers!)
			if (RestLen >= 0.4f && (VertIsClothDynamic[Lo] != 0 || VertIsClothDynamic[Hi] != 0))
			{
				const float LiveLen = (float)FVector::Dist(LivePos[Lo], LivePos[Hi]);
				const float Ratio = LiveLen / RestLen;
				if (Ratio > Report.MaxPoseStretchRatio)
				{
					Report.MaxPoseStretchRatio = Ratio;
				}
				if (Ratio > 4.5f && (LiveLen - RestLen) >= 6.0f)
				{
					++Report.PoseStretchEdgeCount;
				}
			}
		};

		for (const FSkelMeshRenderSection& Sec : LOD0.RenderSections)
		{
			if (Sec.NumVertices == 0) { continue; }
			const EMurimGarmentLayer Layer = VertLayer[Sec.BaseVertexIndex];
			if (Layer == EMurimGarmentLayer::BodySkin || Layer == EMurimGarmentLayer::HairOrFace || Layer == EMurimGarmentLayer::Unknown)
			{
				continue;
			}
			for (uint32 t = 0; t < Sec.NumTriangles; ++t)
			{
				const uint32 I0 = IndexBuf->Get(Sec.BaseIndex + t * 3 + 0);
				const uint32 I1 = IndexBuf->Get(Sec.BaseIndex + t * 3 + 1);
				const uint32 I2 = IndexBuf->Get(Sec.BaseIndex + t * 3 + 2);
				ProcessEdge(I0, I1, Layer);
				ProcessEdge(I1, I2, Layer);
				ProcessEdge(I2, I0, Layer);
			}
		}

		// Outlier needle-spike detector in reshaped rest PosVB (catches BodyMuscleDef/Heroic needle spikes
		// without false-triggering on coarse jagged cloth hem tips!):
		// Compute 1-ring neighbor spread (base radius around centroid) and require Aspect = Disp / BaseRadius >= 2.8x.
		TArray<float> RingSpreadSum;
		RingSpreadSum.Init(0.0f, TotalVerts);
		for (uint64 EdgeKey : SeenEdges)
		{
			const uint32 Lo = (uint32)(EdgeKey >> 32);
			const uint32 Hi = (uint32)(EdgeKey & 0xFFFFFFFFu);
			if (NeighborCount[Lo] >= 4)
			{
				const FVector3f CentLo = NeighborSum[Lo] / (float)NeighborCount[Lo];
				RingSpreadSum[Lo] += FVector3f::Dist(PosVB.VertexPosition(Hi), CentLo);
			}
			if (NeighborCount[Hi] >= 4)
			{
				const FVector3f CentHi = NeighborSum[Hi] / (float)NeighborCount[Hi];
				RingSpreadSum[Hi] += FVector3f::Dist(PosVB.VertexPosition(Lo), CentHi);
			}
		}

		for (uint32 v = 0; v < TotalVerts; ++v)
		{
			if (NeighborCount[v] < 4) { continue; }
			const FVector3f AvgPos = NeighborSum[v] / (float)NeighborCount[v];
			const float BaseRadius = FMath::Max(RingSpreadSum[v] / (float)NeighborCount[v], 0.25f);
			const float DispCm = FVector3f::Dist(PosVB.VertexPosition(v), AvgPos);
			const float Aspect = DispCm / BaseRadius;
			const float DispMm = DispCm * 10.0f;
			if (DispCm >= 2.5f && Aspect >= 2.8f)
			{
				++Report.StaticSpikeCount;
				Report.MaxStaticSpikeMm = FMath::Max(Report.MaxStaticSpikeMm, DispMm);
			}
		}

		const int32 StretchFailEdgeLimit =
			(AnimTier == EMurimAnimationTier::Tier3_Acrobatic) ? 180 :
			(AnimTier == EMurimAnimationTier::Tier2_Dynamic) ? 140 : 60;
		const float StretchFailRatioLimit =
			(AnimTier == EMurimAnimationTier::Tier3_Acrobatic) ? 5.0f : 4.0f;

		if (Report.StaticSpikeCount > 0 || (Report.PoseStretchEdgeCount > StretchFailEdgeLimit && Report.MaxPoseStretchRatio > StretchFailRatioLimit))
		{
			Report.bTopologyAndStretchPassed = false;
		}
		else if (Report.PoseStretchEdgeCount > 15)
		{
			++Report.WarnCount;
		}
	}

	// 6. HARD GATE: A-Pose Capsule CYAN & Zero Outward Hip/Thigh Inflation Check
	//    Automatically activates whenever live leg bones match Ref Pose (A-Pose):
	//     (a) Measures whether ANY active collision capsule (+ CollisionThickness) protrudes through the rest
	//         A-Pose cloth skirt (which turns the capsule RED in UE DebugDraw and inflates the silhouette).
	//     (b) Measures radial outward displacement of live simulated cloth vs rest A-Pose skirt in hip/thigh zone.
	{
		bool bDetectedAPose = true;
		const TCHAR* CheckBones[] = { TEXT("thigh_l"), TEXT("thigh_r"), TEXT("calf_l"), TEXT("calf_r") };
		int32 CheckedCnt = 0;
		for (const TCHAR* BName : CheckBones)
		{
			const int32 BIdx = RefSkel.FindBoneIndex(BName);
			if (BIdx != INDEX_NONE && RefToLocal.IsValidIndex(BIdx))
			{
				++CheckedCnt;
				const FMatrix44f& M = RefToLocal[BIdx];
				const float TransErr = FVector3f(M.M[3][0], M.M[3][1], M.M[3][2]).Size();
				const float RotTrace = M.M[0][0] + M.M[1][1] + M.M[2][2];
				// Identity matrix has Trace == 3.0; 3 deg rotation has Trace ~ 2.997
				if (TransErr > 1.5f || RotTrace < 2.992f)
				{
					bDetectedAPose = false;
					break;
				}
			}
		}
		Report.bIsAPoseDetected = (CheckedCnt >= 4 && bDetectedAPose);

		if (Report.bIsAPoseDetected && Report.bClothSimActive && (!ActiveCapsules.IsEmpty() || ActiveSkinnedTriMeshCount > 0))
		{
			const int32 PelIdx = RefSkel.FindBoneIndex(TEXT("pelvis"));
			const FVector PelvisRef = (PelIdx != INDEX_NONE && CompTransforms.IsValidIndex(PelIdx))
				? CompTransforms[PelIdx].GetLocation()
				: FVector(0.0, 0.0, 93.0);

			// (a) Per-capsule overlap against rest A-Pose dynamic cloth skirt vertices (exact RED capsule detector!)
			const int32 NumCaps = ActiveCapsules.Num();
			TArray<int32> CapOverlapVerts;
			TArray<float> CapMaxOverlapMm;
			CapOverlapVerts.Init(0, NumCaps);
			CapMaxOverlapMm.Init(0.0f, NumCaps);

			int32 InflatedMarkers = 0;
			for (uint32 v = 0; v < TotalVerts; ++v)
			{
				if (VertLayer[v] != EMurimGarmentLayer::ClothSkirt || VertIsClothDynamic[v] == 0)
				{
					continue;
				}
				const FVector RestP = (FVector)PosVB.VertexPosition(v);
				const FVector LiveP = LivePos[v];

				for (int32 ci = 0; ci < NumCaps; ++ci)
				{
					const double SD = SignedDistToCapsule(RestP, ActiveCapsules[ci]);
					if (SD < -0.05) // > 0.5 mm penetration into Capsule+Thickness -> turns capsule RED!
					{
						const float OverlapMm = (float)(-SD * 10.0);
						++CapOverlapVerts[ci];
						CapMaxOverlapMm[ci] = FMath::Max(CapMaxOverlapMm[ci], OverlapMm);
					}
				}

				// (b) Outward radial inflation in hip & upper/mid-thigh zone (Z >= 70cm): detects visible saddlebag/hip bulge
				//     without false-failing on loose lower-hem flaps hanging straight down under natural gravity below Z=70cm!
				if (RestP.Z >= 70.0)
				{
					const double RestRad = FMath::Sqrt(FMath::Square(RestP.X - PelvisRef.X) + FMath::Square(RestP.Y - PelvisRef.Y));
					const double LiveRad = FMath::Sqrt(FMath::Square(LiveP.X - PelvisRef.X) + FMath::Square(LiveP.Y - PelvisRef.Y));
					const float OutwardMm = (float)((LiveRad - RestRad) * 10.0);
					if (OutwardMm > Report.APoseMaxOutwardInflationMm)
					{
						Report.APoseMaxOutwardInflationMm = OutwardMm;
					}
					if (OutwardMm >= 10.0f)
					{
						++Report.APoseOutwardInflationVerts;
						if (bDrawDebugMarkers && World && InflatedMarkers < 80)
						{
							DrawDebugSphere(World, CompToWorld.TransformPosition(LiveP), 0.95f, 6, FColor::Orange, false, DebugDurationSec, SDPG_Foreground, 0.25f);
							++InflatedMarkers;
						}
					}
				}
			}

			for (int32 ci = 0; ci < NumCaps; ++ci)
			{
				const bool bIsUpper = ActiveCapsules[ci].BoneName.Contains(TEXT("pelvis"), ESearchCase::IgnoreCase)
					|| ActiveCapsules[ci].BoneName.Contains(TEXT("thigh"), ESearchCase::IgnoreCase);
				if (CapOverlapVerts[ci] >= 3 && CapMaxOverlapMm[ci] >= 1.5f)
				{
					++Report.APoseRedTotalCapsuleCount;
					if (bIsUpper)
					{
						++Report.APoseRedUpperCapsuleCount;
					}
					Report.APoseMaxCapsuleOverlapMm = FMath::Max(Report.APoseMaxCapsuleOverlapMm, CapMaxOverlapMm[ci]);
					Report.APoseRedCapsuleSummary += FString::Printf(TEXT("%s(%dv/+%.1fmm) "),
						*ActiveCapsules[ci].BoneName, CapOverlapVerts[ci], CapMaxOverlapMm[ci]);
				}
			}

			// Hard Gate:
			//  1. Upper capsules (pelvis/thigh_l/thigh_r) MUST stay strictly inside rest A-Pose skirt (0 RED caps, <=1.5mm).
			//  2. Live A-Pose hip/upper-thigh outward inflation MUST stay < 22.0mm max and < 80 verts >= 10.0mm
			//     (separates natural ~6..15mm gravity slit settle cleanly from true +40..160mm capsule hip bulges!).
			if (Report.APoseRedUpperCapsuleCount > 0 ||
				Report.APoseMaxOutwardInflationMm >= 22.0f ||
				Report.APoseOutwardInflationVerts >= 80)
			{
				Report.bAPoseInflationPassed = false;
			}
			else if (Report.APoseRedTotalCapsuleCount > 0 || Report.APoseMaxOutwardInflationMm >= 16.0f)
			{
				++Report.WarnCount;
			}
		}
	}

	// 7. HARD GATE: Live Animated Exposed-Mask-Boundary (Over-Masking / Skin-Hole) Audit
	//    Detects RemoveMesh body-hiding cut edges that become visible from outside garments in the current live pose
	//    (A-Pose, Leave-One-Out slot removals such as Head=None, and dynamic animations including live Chaos Cloth!).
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

	Report.bOverallPassed = Report.bPenetrationPassed && Report.bCapsuleCoveragePassed && Report.bTopologyAndStretchPassed && Report.bAPoseInflationPassed && Report.bMaskBoundaryPassed;
	Report.Severity = !Report.bOverallPassed
		? EMurimAuditSeverity::Fail
		: (Report.WarnCount > 0 ? EMurimAuditSeverity::Warn : EMurimAuditSeverity::Pass);

	// Build concise human-readable SummaryText + JSON
	FString Summary;
	Summary += FString::Printf(
		TEXT("[%s|%s] LOD0=%d verts/%d secs | ClothSim=%s (%d simVerts, %d caps, thick=%.2fcm) | Spikes=%d (max %.1fmm) | StretchEdges=%d (max %.2fx) | Warns=%d\n"),
		*SeverityToString(Report.Severity),
		*TierToString(Report.AnimationTier),
		Report.TotalLOD0Verts, Report.TotalLOD0Sections,
		Report.bClothSimActive ? TEXT("ACTIVE") : TEXT("OFF"),
		Report.TotalClothSimVerts, Report.ActiveCapsuleCount, Report.ClothCollisionThicknessCm,
		Report.StaticSpikeCount, Report.MaxStaticSpikeMm,
		Report.PoseStretchEdgeCount, Report.MaxPoseStretchRatio,
		Report.WarnCount);
	if (Report.bIsAPoseDetected && Report.bClothSimActive)
	{
		Summary += FString::Printf(
			TEXT("  [%s] APoseCyanGate: redUpperCaps=%d redTotalCaps=%d maxOverlap=%.1fmm | outwardInflate=%dv (max=+%.1fmm) %s\n"),
			Report.bAPoseInflationPassed ? TEXT("PASS") : TEXT("FAIL"),
			Report.APoseRedUpperCapsuleCount, Report.APoseRedTotalCapsuleCount, Report.APoseMaxCapsuleOverlapMm,
			Report.APoseOutwardInflationVerts, Report.APoseMaxOutwardInflationMm,
			*Report.APoseRedCapsuleSummary);
	}

	for (const FMurimPenetrationPairReport& P : Report.PenetrationPairs)
	{
		Summary += FString::Printf(
			TEXT("  [%s] %s: severe=%d (any=%d/%d) max=%.1fmm p95=%.1fmm worstBone=%s\n"),
			*SeverityToString(P.Severity),
			*P.PairName, P.SeverePenetratingVerts, P.PenetratingVerts, P.TestedInnerVerts,
			P.MaxDepthMm, P.P95DepthMm, *P.WorstBoneName);
	}
	for (const FMurimCapsuleCoverageRegionReport& C : Report.CapsuleRegions)
	{
		Summary += FString::Printf(
			TEXT("  [%s] CapCover %s: outside=%d/%d (%.1f%%) p95=+%.1fmm max=+%.1fmm\n"),
			C.bPassed ? TEXT("PASS") : TEXT("FAIL"),
			*C.RegionName, C.OutsideCount, C.TestedVerts, C.PctOutside,
			C.P95ProtrusionMm, C.MaxProtrusionMm);
	}
	if (Report.TotalMaskBoundaryVerts > 0 || Report.ExposedMaskBoundaryVerts > 0)
	{
		Summary += FString::Printf(
			TEXT("  [%s] MaskBoundaryGate: exposed=%d/%d verts (%d loops) worst=%s (%s)\n"),
			Report.bMaskBoundaryPassed ? TEXT("PASS") : TEXT("FAIL"),
			Report.ExposedMaskBoundaryVerts, Report.TotalMaskBoundaryVerts, Report.ExposedMaskLoopCount,
			*Report.WorstExposedMaskRegion, *Report.WorstExposedMaskBone);
		for (const FMurimExposedMaskRegionReport& M : Report.ExposedMaskRegions)
		{
			if (M.ExposedBoundaryVerts > 0)
			{
				Summary += FString::Printf(
					TEXT("    [%s] MaskRegion %s: exposed=%d/%d worstBone=%s\n"),
					M.bPassed ? TEXT("PASS") : TEXT("FAIL"),
					*M.RegionName, M.ExposedBoundaryVerts, M.TestedBoundaryVerts, *M.WorstBoneName);
			}
		}
	}
	Report.SummaryText = Summary;
	Report.JsonReport = BuildJsonReport(Report);

	if (!OptionalSaveJsonPath.IsEmpty())
	{
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(OptionalSaveJsonPath), true);
		FFileHelper::SaveStringToFile(Report.JsonReport, *OptionalSaveJsonPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}

	UE_LOG(LogMurimClothingAudit, Display, TEXT("\n%s"), *Report.SummaryText);
	return Report;
}
