// Layer classification, bone-to-limb mapping & JSON serialization for 3D Clothing QA.
#include "Audit/MurimAuditInternal.h"

namespace MurimAuditInternal
{
	FString ClassifyMaskRegionFromBone(const FString& BoneLower)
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

	FString LayerToString(EMurimGarmentLayer Layer)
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

	EMurimGarmentLayer ClassifySectionLayer(const USkeletalMesh* SkelMesh, const FSkelMeshRenderSection& Sec, FString& OutSlotName, FString& OutMatName, int32 ActiveLodIdx)
	{
		OutSlotName = TEXT("");
		OutMatName = TEXT("");
		const TArray<FSkeletalMaterial>& Mats = SkelMesh->GetMaterials();
		int32 MatIdx = Sec.MaterialIndex;
		if (const FSkeletalMeshLODInfo* LodInfo = SkelMesh->GetLODInfo(ActiveLodIdx))
		{
			if (LodInfo->LODMaterialMap.IsValidIndex(Sec.MaterialIndex) && LodInfo->LODMaterialMap[Sec.MaterialIndex] != INDEX_NONE)
			{
				MatIdx = LodInfo->LODMaterialMap[Sec.MaterialIndex];
			}
		}
		if (Mats.IsValidIndex(MatIdx))
		{
			OutSlotName = Mats[MatIdx].MaterialSlotName.ToString();
			if (Mats[MatIdx].MaterialInterface)
			{
				OutMatName = Mats[MatIdx].MaterialInterface->GetName();
			}
		}

		if (Sec.HasClothingData())
		{
			return EMurimGarmentLayer::ClothSkirt;
		}

		const FString Key = (OutSlotName + TEXT(" ") + OutMatName).ToLower();
		if (Key.Contains(TEXT("head_skin")) || Key.Contains(TEXT("headskin")) ||
			Key.Contains(TEXT("eye")) || Key.Contains(TEXT("teeth")) || Key.Contains(TEXT("lash")) ||
			Key.Contains(TEXT("hair")) || Key.Contains(TEXT("beard")) || Key.Contains(TEXT("mustache")) ||
			Key.Contains(TEXT("brow")) || Key.Contains(TEXT("saliva")) || Key.Contains(TEXT("cartilage")))
		{
			return EMurimGarmentLayer::HairOrFace;
		}
		if (Key.Contains(TEXT("cloth")) || Key.Contains(TEXT("skirt"))) return EMurimGarmentLayer::ClothSkirt;
		if (Key.Contains(TEXT("legs")) || Key.Contains(TEXT("pant")) || Key.Contains(TEXT("trouser"))) return EMurimGarmentLayer::Pants;
		if (Key.Contains(TEXT("feet")) || Key.Contains(TEXT("boot")) || Key.Contains(TEXT("shoe"))) return EMurimGarmentLayer::Boots;
		if (Key.Contains(TEXT("hands")) || Key.Contains(TEXT("glove")) || Key.Contains(TEXT("bracer")) || Key.Contains(TEXT("gauntlet"))) return EMurimGarmentLayer::Gloves;
		if (Key.Contains(TEXT("hood")) || Key.Contains(TEXT("helmet")) || Key.Contains(TEXT("hat")) || Key.Contains(TEXT("headgear")) || Key.Contains(TEXT("_head"))) return EMurimGarmentLayer::HeadGear;
		if (Key.Contains(TEXT("torso")) || Key.Contains(TEXT("tunic")) || Key.Contains(TEXT("robe")) || Key.Contains(TEXT("shirt")) || Key.Contains(TEXT("chest")) || Key.Contains(TEXT("armor"))) return EMurimGarmentLayer::TorsoRigid;
		if (Key.Contains(TEXT("body_skin")) || Key.Contains(TEXT("bodyskin")) || Key.Contains(TEXT("skin")) || Key.Contains(TEXT("body"))) return EMurimGarmentLayer::BodySkin;
		return EMurimGarmentLayer::Unknown;
	}

	FName MapBoneToCanonicalLimbSegment(const FName& BoneName, FName& OutChildName, bool& bOutIsLimb)
	{
		const FString B = BoneName.ToString().ToLower();
		bOutIsLimb = false;

		if (B.StartsWith(TEXT("thigh")) && B.EndsWith(TEXT("_l"))) { bOutIsLimb = true; OutChildName = FName(TEXT("calf_l")); return FName(TEXT("thigh_l")); }
		if (B.StartsWith(TEXT("thigh")) && B.EndsWith(TEXT("_r"))) { bOutIsLimb = true; OutChildName = FName(TEXT("calf_r")); return FName(TEXT("thigh_r")); }
		if (B.StartsWith(TEXT("calf")) && B.EndsWith(TEXT("_l")))  { bOutIsLimb = true; OutChildName = FName(TEXT("foot_l")); return FName(TEXT("calf_l")); }
		if (B.StartsWith(TEXT("calf")) && B.EndsWith(TEXT("_r")))  { bOutIsLimb = true; OutChildName = FName(TEXT("foot_r")); return FName(TEXT("calf_r")); }
		if ((B.StartsWith(TEXT("foot")) || B.StartsWith(TEXT("ball"))) && B.EndsWith(TEXT("_l"))) { bOutIsLimb = true; OutChildName = FName(TEXT("ball_l")); return FName(TEXT("foot_l")); }
		if ((B.StartsWith(TEXT("foot")) || B.StartsWith(TEXT("ball"))) && B.EndsWith(TEXT("_r"))) { bOutIsLimb = true; OutChildName = FName(TEXT("ball_r")); return FName(TEXT("foot_r")); }
		if (B.StartsWith(TEXT("upperarm")) && B.EndsWith(TEXT("_l"))) { bOutIsLimb = true; OutChildName = FName(TEXT("lowerarm_l")); return FName(TEXT("upperarm_l")); }
		if (B.StartsWith(TEXT("upperarm")) && B.EndsWith(TEXT("_r"))) { bOutIsLimb = true; OutChildName = FName(TEXT("lowerarm_r")); return FName(TEXT("upperarm_r")); }
		if (B.StartsWith(TEXT("lowerarm")) && B.EndsWith(TEXT("_l"))) { bOutIsLimb = true; OutChildName = FName(TEXT("hand_l")); return FName(TEXT("lowerarm_l")); }
		if (B.StartsWith(TEXT("lowerarm")) && B.EndsWith(TEXT("_r"))) { bOutIsLimb = true; OutChildName = FName(TEXT("hand_r")); return FName(TEXT("lowerarm_r")); }
		if (B == TEXT("hand_l")) { bOutIsLimb = true; OutChildName = FName(TEXT("middle_01_l")); return FName(TEXT("hand_l")); }
		if (B == TEXT("hand_r")) { bOutIsLimb = true; OutChildName = FName(TEXT("middle_01_r")); return FName(TEXT("hand_r")); }
		if (B.Contains(TEXT("thumb")) || B.Contains(TEXT("index")) || B.Contains(TEXT("middle")) || B.Contains(TEXT("ring")) || B.Contains(TEXT("pinky")))
		{
			bOutIsLimb = true;
			OutChildName = NAME_None;
			return BoneName;
		}

		if (B == TEXT("pelvis"))     { OutChildName = FName(TEXT("spine_01"));   return FName(TEXT("pelvis")); }
		if (B == TEXT("spine_01"))   { OutChildName = FName(TEXT("spine_02"));   return FName(TEXT("spine_01")); }
		if (B == TEXT("spine_02"))   { OutChildName = FName(TEXT("spine_03"));   return FName(TEXT("spine_02")); }
		if (B == TEXT("spine_03"))   { OutChildName = FName(TEXT("spine_04"));   return FName(TEXT("spine_03")); }
		if (B == TEXT("spine_04"))   { OutChildName = FName(TEXT("spine_05"));   return FName(TEXT("spine_04")); }
		if (B == TEXT("spine_05"))   { OutChildName = FName(TEXT("neck_01"));    return FName(TEXT("spine_05")); }
		if (B == TEXT("neck_01"))    { OutChildName = FName(TEXT("neck_02"));    return FName(TEXT("neck_01")); }
		if (B == TEXT("neck_02"))    { OutChildName = FName(TEXT("head"));       return FName(TEXT("neck_02")); }
		if (B == TEXT("clavicle_l")) { OutChildName = FName(TEXT("upperarm_l")); return FName(TEXT("clavicle_l")); }
		if (B == TEXT("clavicle_r")) { OutChildName = FName(TEXT("upperarm_r")); return FName(TEXT("clavicle_r")); }

		OutChildName = NAME_None;
		return BoneName;
	}

	FString EscapeJson(const FString& In)
	{
		FString Out = In;
		Out.ReplaceInline(TEXT("\\"), TEXT("\\\\"));
		Out.ReplaceInline(TEXT("\""), TEXT("\\\""));
		Out.ReplaceInline(TEXT("\r"), TEXT(""));
		Out.ReplaceInline(TEXT("\n"), TEXT("\\n"));
		return Out;
	}

	FString SeverityToString(EMurimAuditSeverity S)
	{
		switch (S)
		{
		case EMurimAuditSeverity::Pass: return TEXT("PASS");
		case EMurimAuditSeverity::Warn: return TEXT("WARN");
		default:                        return TEXT("FAIL");
		}
	}

	FString TierToString(EMurimAnimationTier T)
	{
		switch (T)
		{
		case EMurimAnimationTier::Tier1_Core:    return TEXT("Tier1_Core");
		case EMurimAnimationTier::Tier2_Dynamic: return TEXT("Tier2_Dynamic");
		default:                                 return TEXT("Tier3_Acrobatic");
		}
	}

	FString BuildJsonReport(const FMurimClothing3DAuditReport& R)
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
