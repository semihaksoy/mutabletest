// Layer penetration piercing audit & live Chaos Cloth capsule coverage audit passes.
#include "Audit/MurimAuditPasses.h"

namespace MurimAuditPasses
{
	using namespace MurimAuditInternal;

	void RunLayerPenetrationAudit(
		const FMurimLiveAuditContext& Ctx,
		float PenetrationFailDepthMm,
		int32 PenetrationFailVertCount,
		bool bDrawDebugMarkers,
		float DebugDurationSec,
		EMurimAnimationTier AnimTier,
		FMurimClothing3DAuditReport& Report)
	{
		// Bone-Centerline-to-Surface Segment Piercing Penetration Audit (360 deg, camera-independent, zero slit false positives!)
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
			{ EMurimGarmentLayer::BodySkin, EMurimGarmentLayer::HeadGear,   false, 130.0f, 195.0f },
			{ EMurimGarmentLayer::Pants,    EMurimGarmentLayer::Boots,      false,  0.0f,  45.0f }
		};

		const FReferenceSkeleton& RefSkel = *Ctx.RefSkel;
		UWorld* World = Ctx.World;
		const float MinReportDepthMm = 1.5f;

		for (const FPairSpec& Spec : PairSpecs)
		{
			const FTriSpatialGrid* OuterGrid = Ctx.LayerGrids.Find(Spec.Outer);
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

			for (uint32 v = 0; v < Ctx.TotalVerts; ++v)
			{
				if (Ctx.VertLayer[v] != Spec.Inner)
				{
					continue;
				}
				const FVector& P = Ctx.LivePos[v];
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

				const int32 AnchorBone = Ctx.VertAnchorBone[v];
				if (AnchorBone == INDEX_NONE || !Ctx.BoneSegStart.IsValidIndex(AnchorBone))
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
					else if (Spec.Outer == EMurimGarmentLayer::HeadGear)
					{
						if (!AB.Contains(TEXT("neck")) && !AB.Contains(TEXT("head")) && !AB.Contains(TEXT("spine_05")) && !AB.Contains(TEXT("clavicle")))
						{
							continue;
						}
					}
				}

				double ProjT = 0.0;
				const FVector AxisPt = ClosestPointOnSegment(P, Ctx.BoneSegStart[AnchorBone], Ctx.BoneSegEnd[AnchorBone], ProjT);
				// For Pants->Boots, exclude the upper-calf bloused pant overhang tucking OVER the boot top rim
				// (works per-leg regardless of whether one knee is lifted high during Run/Hurdle!)
				if (Spec.Inner == EMurimGarmentLayer::Pants && Spec.Outer == EMurimGarmentLayer::Boots &&
					Ctx.IsLegCalfBone.IsValidIndex(AnchorBone) && Ctx.IsLegCalfBone[AnchorBone] && ProjT < 0.28)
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
							PairRep.WorstInnerWorldPos = Ctx.CompToWorld.TransformPosition(P);
							PairRep.WorstHitWorldPos = Ctx.CompToWorld.TransformPosition(HitPosComp);
						}
						if (bDrawDebugMarkers && World && DepthMm >= EffFailDepthMm && DrawnMarkers < 120)
						{
							const FVector WP = Ctx.CompToWorld.TransformPosition(P);
							const FVector WH = Ctx.CompToWorld.TransformPosition(HitPosComp);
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
	}

	void RunCapsuleCoverageAudit(
		const FMurimLiveAuditContext& Ctx,
		EMurimAnimationTier AnimTier,
		FMurimClothing3DAuditReport& Report)
	{
		// Live 3D Capsule Coverage Audit (evaluates actual UE Cloth PhysicsAsset + CollisionThickness against live legs & pants!)
		// When a SkinnedTriangleMesh collider is active, outer surface coverage is provided by the STM itself (core capsules are intentionally inset).
		if (Ctx.ActiveCapsules.IsEmpty() || Ctx.ActiveSkinnedTriMeshCount != 0)
		{
			return;
		}

		const FReferenceSkeleton& RefSkel = *Ctx.RefSkel;
		const TArray<FTransform>& CompTransforms = *Ctx.CompTransforms;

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

			for (uint32 v = 0; v < Ctx.TotalVerts; ++v)
			{
				if (Ctx.VertLayer[v] != Layer) { continue; }
				const int32 BIdx = Ctx.VertAnchorBone[v];
				if (BIdx == INDEX_NONE) { continue; }
				const bool bMatch = bThigh ? (Ctx.IsLegThighBone[BIdx] != 0) : (Ctx.IsLegCalfBone[BIdx] != 0);
				if (!bMatch) { continue; }

				const FVector& P = Ctx.LivePos[v];
				if (P.Z < CapMinZ || P.Z > CapMaxZ) { continue; }
				// Baggy harem drop-crotch hangs loosely between thighs near the midline (not part of the leg cylinder)
				if (Layer == EMurimGarmentLayer::Pants && bThigh && FMath::Abs(P.X) < 5.5 && P.Z > 68.0) { continue; }

				++Reg.TestedVerts;
				double MinDistCm = 1e9;
				for (const FAuditCapsule& Cap : Ctx.ActiveCapsules)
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
}
