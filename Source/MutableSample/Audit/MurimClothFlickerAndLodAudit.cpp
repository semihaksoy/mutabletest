#include "Audit/MurimClothStability_Internal.h"

DEFINE_LOG_CATEGORY(LogMurimClothStability);

namespace MurimClothStabilityInternal
{
	struct FFlickerFrameSample
	{
		double TimeSec = 0.0;
		TArray<FVector3f> SimPositionsComp;
		FVector PelvisPosComp = FVector::ZeroVector;
		float SeamDriftMm = 0.0f;
	};

	struct FFlickerSessionState
	{
		bool bActive = false;
		int32 ExpectedSimVerts = 0;
		TArray<uint8> IsPinnedVert;
		TArray<FVector3f> PinnedRefPosComp;
		TArray<FFlickerFrameSample> Frames;
	};

	static FFlickerSessionState GFlickerSession;

}

bool UMurimClothingAuditLibrary::BeginClothFlickerSampling(USkeletalMeshComponent* SkelComp)
{
	using namespace MurimClothStabilityInternal;
	GFlickerSession = FFlickerSessionState();

	TArray<FVector3f> Pos;
	TArray<uint8> Pinned;
	FVector PelvisPos;
	float SeamDriftMm = 0.0f;
	if (!ExtractLiveClothSimFrame(SkelComp, Pos, Pinned, PelvisPos, SeamDriftMm))
	{
		return false;
	}

	GFlickerSession.bActive = true;
	GFlickerSession.ExpectedSimVerts = Pos.Num();
	GFlickerSession.IsPinnedVert = MoveTemp(Pinned);

	FFlickerFrameSample First;
	First.TimeSec = FPlatformTime::Seconds();
	First.SimPositionsComp = MoveTemp(Pos);
	First.PelvisPosComp = PelvisPos;
	First.SeamDriftMm = SeamDriftMm;
	GFlickerSession.Frames.Add(MoveTemp(First));
	return true;
}

int32 UMurimClothingAuditLibrary::SampleClothFlickerFrame(USkeletalMeshComponent* SkelComp)
{
	using namespace MurimClothStabilityInternal;
	if (!GFlickerSession.bActive)
	{
		return 0;
	}

	TArray<FVector3f> Pos;
	TArray<uint8> Pinned;
	FVector PelvisPos;
	float SeamDriftMm = 0.0f;
	if (!ExtractLiveClothSimFrame(SkelComp, Pos, Pinned, PelvisPos, SeamDriftMm))
	{
		return GFlickerSession.Frames.Num();
	}
	if (Pos.Num() != GFlickerSession.ExpectedSimVerts)
	{
		// Topology changed mid-window (e.g., outfit swap) -> reset cleanly from this frame
		GFlickerSession.ExpectedSimVerts = Pos.Num();
		GFlickerSession.IsPinnedVert = MoveTemp(Pinned);
		GFlickerSession.Frames.Reset();
	}

	FFlickerFrameSample Frame;
	Frame.TimeSec = FPlatformTime::Seconds();
	Frame.SimPositionsComp = MoveTemp(Pos);
	Frame.PelvisPosComp = PelvisPos;
	Frame.SeamDriftMm = SeamDriftMm;
	GFlickerSession.Frames.Add(MoveTemp(Frame));
	return GFlickerSession.Frames.Num();
}

FMurimClothFlickerReport UMurimClothingAuditLibrary::FinishClothFlickerSampling(
	bool bExpectSettled,
	float MaxAllowedSettledP95SpeedCmPerSec,
	float MaxAllowedSignFlipPct,
	float MaxAllowedSkirtExtensionCm,
	const FString& OptionalSaveJsonPath)
{
	using namespace MurimClothStabilityInternal;

	FMurimClothFlickerReport Report;
	const int32 NumFrames = GFlickerSession.Frames.Num();
	const int32 NumVerts = GFlickerSession.ExpectedSimVerts;
	Report.SampleCount = NumFrames;
	Report.SimVertCount = NumVerts;

	if (!GFlickerSession.bActive || NumFrames < 4 || NumVerts <= 0)
	{
		Report.bPassed = false;
		Report.FailReason = FString::Printf(TEXT("Insufficient flicker samples (%d frames, %d verts)"), NumFrames, NumVerts);
		GFlickerSession.bActive = false;
		return Report;
	}

	Report.TotalWindowSec = (float)(GFlickerSession.Frames.Last().TimeSec - GFlickerSession.Frames[0].TimeSec);

	// Track per-frame speeds, max seam drift, max pelvis->cloth extension, and per-vertex sign-flip counts
	int32 DynamicVertCount = 0;
	for (int32 i = 0; i < NumVerts; ++i)
	{
		if (!GFlickerSession.IsPinnedVert.IsValidIndex(i) || GFlickerSession.IsPinnedVert[i] == 0)
		{
			++DynamicVertCount;
		}
	}
	DynamicVertCount = FMath::Max(1, DynamicVertCount);

	TArray<int32> VertSignFlips;
	VertSignFlips.Init(0, NumVerts);
	TArray<FVector3f> PrevVel;
	PrevVel.Init(FVector3f::ZeroVector, NumVerts);
	TArray<uint8> HasPrevVel;
	HasPrevVel.Init(0, NumVerts);

	double FirstHalfSpeedSum = 0.0;
	int32 FirstHalfSpeedN = 0;
	double SecondHalfSpeedSum = 0.0;
	int32 SecondHalfSpeedN = 0;
	TArray<float> FinalStepSpeeds;
	const int32 MidStep = (NumFrames - 1) / 2;

	for (int32 f = 0; f < NumFrames; ++f)
	{
		const FFlickerFrameSample& Cur = GFlickerSession.Frames[f];
		Report.WaistSeamMaxDriftMm = FMath::Max(Report.WaistSeamMaxDriftMm, Cur.SeamDriftMm);

		const FVector3f Pelvis3f(Cur.PelvisPosComp);
		for (int32 i = 0; i < NumVerts; ++i)
		{
			const float Ext = FVector3f::Dist(Cur.SimPositionsComp[i], Pelvis3f);
			Report.MaxSkirtExtensionCm = FMath::Max(Report.MaxSkirtExtensionCm, Ext);
		}

		if (f == 0)
		{
			continue;
		}
		const FFlickerFrameSample& Prev = GFlickerSession.Frames[f - 1];
		const float Dt = FMath::Max(0.005f, (float)(Cur.TimeSec - Prev.TimeSec));
		const bool bIsFinalSteps = (f >= NumFrames - 2);

		double FrameSpeedSum = 0.0;
		int32 FrameSpeedCount = 0;

		for (int32 i = 0; i < NumVerts; ++i)
		{
			if (GFlickerSession.IsPinnedVert.IsValidIndex(i) && GFlickerSession.IsPinnedVert[i] != 0)
			{
				continue;
			}
			const FVector3f Delta = Cur.SimPositionsComp[i] - Prev.SimPositionsComp[i];
			const float StepCm = Delta.Size();
			const float SpeedCmS = StepCm / Dt;
			Report.MaxInstantSpeedCmPerSec = FMath::Max(Report.MaxInstantSpeedCmPerSec, SpeedCmS);

			FrameSpeedSum += SpeedCmS;
			++FrameSpeedCount;
			if (bIsFinalSteps)
			{
				FinalStepSpeeds.Add(SpeedCmS);
			}

			// Detect true high-frequency sign-flip oscillation (step >= 0.30 cm = 3 mm and velocity flips > 116 deg!)
			if (StepCm >= 0.30f)
			{
				const FVector3f Dir = Delta / StepCm;
				if (HasPrevVel[i] != 0)
				{
					if (FVector3f::DotProduct(Dir, PrevVel[i]) < -0.45f)
					{
						VertSignFlips[i] += 1;
					}
				}
				PrevVel[i] = Dir;
				HasPrevVel[i] = 1;
			}
		}

		const double FrameMean = (FrameSpeedCount > 0) ? (FrameSpeedSum / FrameSpeedCount) : 0.0;
		if (f <= MidStep)
		{
			FirstHalfSpeedSum += FrameMean;
			++FirstHalfSpeedN;
		}
		else
		{
			SecondHalfSpeedSum += FrameMean;
			++SecondHalfSpeedN;
		}
	}

	Report.FirstHalfMeanSpeedCmPerSec = (FirstHalfSpeedN > 0) ? (float)(FirstHalfSpeedSum / FirstHalfSpeedN) : 0.0f;
	Report.SecondHalfMeanSpeedCmPerSec = (SecondHalfSpeedN > 0) ? (float)(SecondHalfSpeedSum / SecondHalfSpeedN) : 0.0f;
	if (!FinalStepSpeeds.IsEmpty())
	{
		FinalStepSpeeds.Sort();
		const int32 P95Idx = FMath::Clamp((int32)(FinalStepSpeeds.Num() * 0.95f), 0, FinalStepSpeeds.Num() - 1);
		Report.FinalP95SpeedCmPerSec = FinalStepSpeeds[P95Idx];
	}

	int32 FlickeringVerts = 0;
	for (int32 i = 0; i < NumVerts; ++i)
	{
		if (VertSignFlips[i] >= 3)
		{
			++FlickeringVerts;
		}
	}
	Report.SignFlipVertCount = FlickeringVerts;
	Report.SignFlipPct = 100.0f * (float)FlickeringVerts / (float)DynamicVertCount;

	// Determine failure reasons cleanly
	TArray<FString> Reasons;
	if (bExpectSettled)
	{
		if (Report.FinalP95SpeedCmPerSec > MaxAllowedSettledP95SpeedCmPerSec)
		{
			Report.bSustainedBounceLoop = true;
			Reasons.Add(FString::Printf(TEXT("SUSTAINED_MOTION(finalP95=%.1f>%.1fcm/s)"),
				Report.FinalP95SpeedCmPerSec, MaxAllowedSettledP95SpeedCmPerSec));
		}
		if (Report.SecondHalfMeanSpeedCmPerSec > Report.FirstHalfMeanSpeedCmPerSec * 1.25f &&
			Report.SecondHalfMeanSpeedCmPerSec > 12.0f)
		{
			Report.bSustainedBounceLoop = true;
			Reasons.Add(FString::Printf(TEXT("NON_DECAYING_BOUNCE(half1=%.1f->half2=%.1fcm/s)"),
				Report.FirstHalfMeanSpeedCmPerSec, Report.SecondHalfMeanSpeedCmPerSec));
		}
	}
	if (Report.SignFlipPct > MaxAllowedSignFlipPct)
	{
		Reasons.Add(FString::Printf(TEXT("HIGH_FREQ_FLICKER(%dv=%.1f%%>%.1f%%)"),
			Report.SignFlipVertCount, Report.SignFlipPct, MaxAllowedSignFlipPct));
	}
	if (Report.WaistSeamMaxDriftMm > 1.0f)
	{
		Reasons.Add(FString::Printf(TEXT("WAIST_SEAM_DRIFT(%.2fmm>1.0mm)"), Report.WaistSeamMaxDriftMm));
	}
	if (Report.MaxSkirtExtensionCm > MaxAllowedSkirtExtensionCm)
	{
		Reasons.Add(FString::Printf(TEXT("SKIRT_BLOWUP_EXT(%.1fcm>%.1fcm)"), Report.MaxSkirtExtensionCm, MaxAllowedSkirtExtensionCm));
	}

	Report.bPassed = Reasons.IsEmpty();
	Report.FailReason = FString::Join(Reasons, TEXT(" | "));

	FString J;
	J += TEXT("{\n");
	J += FString::Printf(TEXT("  \"passed\": %s,\n"), Report.bPassed ? TEXT("true") : TEXT("false"));
	J += FString::Printf(TEXT("  \"samples\": %d,\n"), Report.SampleCount);
	J += FString::Printf(TEXT("  \"sim_verts\": %d,\n"), Report.SimVertCount);
	J += FString::Printf(TEXT("  \"window_sec\": %.3f,\n"), Report.TotalWindowSec);
	J += FString::Printf(TEXT("  \"first_half_mean_speed_cms\": %.2f,\n"), Report.FirstHalfMeanSpeedCmPerSec);
	J += FString::Printf(TEXT("  \"second_half_mean_speed_cms\": %.2f,\n"), Report.SecondHalfMeanSpeedCmPerSec);
	J += FString::Printf(TEXT("  \"final_p95_speed_cms\": %.2f,\n"), Report.FinalP95SpeedCmPerSec);
	J += FString::Printf(TEXT("  \"max_instant_speed_cms\": %.2f,\n"), Report.MaxInstantSpeedCmPerSec);
	J += FString::Printf(TEXT("  \"sign_flip_verts\": %d,\n"), Report.SignFlipVertCount);
	J += FString::Printf(TEXT("  \"sign_flip_pct\": %.2f,\n"), Report.SignFlipPct);
	J += FString::Printf(TEXT("  \"sustained_bounce_loop\": %s,\n"), Report.bSustainedBounceLoop ? TEXT("true") : TEXT("false"));
	J += FString::Printf(TEXT("  \"waist_seam_max_drift_mm\": %.3f,\n"), Report.WaistSeamMaxDriftMm);
	J += FString::Printf(TEXT("  \"max_skirt_extension_cm\": %.2f,\n"), Report.MaxSkirtExtensionCm);
	J += FString::Printf(TEXT("  \"fail_reason\": \"%s\"\n"), *EscapeJson(Report.FailReason));
	J += TEXT("}\n");
	Report.JsonReport = J;

	if (!OptionalSaveJsonPath.IsEmpty())
	{
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(OptionalSaveJsonPath), true);
		FFileHelper::SaveStringToFile(Report.JsonReport, *OptionalSaveJsonPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}

	GFlickerSession.bActive = false;
	return Report;
}

FMurimLodMaterialParityReport UMurimClothingAuditLibrary::AuditLodAndMaterialParity(
	USkeletalMeshComponent* SkelComp,
	const FString& OptionalSaveJsonPath)
{
	using namespace MurimClothStabilityInternal;

	FMurimLodMaterialParityReport Report;
	if (!SkelComp || !SkelComp->GetSkeletalMeshAsset())
	{
		Report.FailReason = TEXT("Null SkelComp or SkeletalMesh");
		return Report;
	}

	USkeletalMesh* SkelMesh = SkelComp->GetSkeletalMeshAsset();
	const FSkeletalMeshRenderData* RenderData = SkelMesh->GetResourceForRendering();
	if (!RenderData || RenderData->LODRenderData.IsEmpty())
	{
		Report.FailReason = TEXT("Missing RenderData");
		return Report;
	}

	Report.NumLODs = RenderData->LODRenderData.Num();
	Report.CurrentForcedLOD = SkelComp->GetForcedLOD();
	Report.bCastShadowEnabled = SkelComp->CastShadow && SkelComp->bCastDynamicShadow;
	Report.BoundsScale = SkelComp->BoundsScale;

	FString LodDetailsJson = TEXT("[");
	int32 Lod0Tris = 0;
	int32 Lod1Tris = 0;
	int32 Lod1ClothSections = 0;
	int32 HigherLodClothSections = 0; // LOD >= 2 only (LOD 0 & LOD 1 share 700v Chaos Cloth Proxy, MaxClothLOD = 1)
	for (int32 LodIdx = 0; LodIdx < RenderData->LODRenderData.Num(); ++LodIdx)
	{
		const FSkeletalMeshLODRenderData& Lod = RenderData->LODRenderData[LodIdx];
		int32 ClothSecs = 0;
		int32 TotalTris = 0;
		for (const FSkelMeshRenderSection& Sec : Lod.RenderSections)
		{
			if (Sec.HasClothingData()) { ++ClothSecs; }
			TotalTris += (int32)Sec.NumTriangles;
		}
		if (LodIdx == 0) { Report.ActiveClothLOD0Sections = ClothSecs; Lod0Tris = TotalTris; }
		else if (LodIdx == 1) { Lod1Tris = TotalTris; Lod1ClothSections = ClothSecs; }
		else { HigherLodClothSections += ClothSecs; }
		LodDetailsJson += FString::Printf(
			TEXT("{\"lod\": %d, \"verts\": %d, \"tris\": %d, \"sections\": %d, \"cloth_sections\": %d}%s"),
			LodIdx, (int32)Lod.GetNumVertices(), TotalTris, Lod.RenderSections.Num(), ClothSecs,
			(LodIdx + 1 < RenderData->LODRenderData.Num()) ? TEXT(", ") : TEXT(""));
	}
	LodDetailsJson += TEXT("]");
	const bool bLod0CpuAccess = RenderData->LODRenderData[0].StaticVertexBuffers.PositionVertexBuffer.GetAllowCPUAccess();
	const bool bLod1CpuAccess = (RenderData->LODRenderData.Num() > 1)
		? RenderData->LODRenderData[1].StaticVertexBuffers.PositionVertexBuffer.GetAllowCPUAccess()
		: true;

	// Inspect materials on LOD0 (verify TwoSided on ClothSkirt + zero invalid/null materials)
	const TArray<FSkeletalMaterial>& Mats = SkelMesh->GetMaterials();
	bool bFoundClothSection = false;
	bool bAllClothTwoSided = true;
	const FSkeletalMeshLODRenderData& LOD0 = RenderData->LODRenderData[0];
	for (const FSkelMeshRenderSection& Sec : LOD0.RenderSections)
	{
		UMaterialInterface* Mat = SkelComp->GetMaterial(Sec.MaterialIndex);
		if (!Mat && Mats.IsValidIndex(Sec.MaterialIndex))
		{
			Mat = Mats[Sec.MaterialIndex].MaterialInterface;
		}
		if (!Mat || !Mat->GetMaterial())
		{
			++Report.InvalidMaterialCount;
			continue;
		}
		if (Sec.HasClothingData())
		{
			bFoundClothSection = true;
			if (!Mat->IsTwoSided())
			{
				bAllClothTwoSided = false;
			}
		}
	}
	Report.bClothMaterialTwoSided = bFoundClothSection ? bAllClothTwoSided : true;

	// Inspect MorphTarget LOD coverage (Mutable bakes morphs directly into LOD mesh; also inspect any remaining morphs)
	const TArray<TObjectPtr<UMorphTarget>>& Morphs = SkelMesh->GetMorphTargets();
	Report.MorphTargetCount = Morphs.Num();
	for (const UMorphTarget* MT : Morphs)
	{
		if (!MT) { continue; }
		for (int32 LodIdx = 1; LodIdx < Report.NumLODs; ++LodIdx)
		{
			if (!MT->HasDataForLOD(LodIdx))
			{
				++Report.MorphTargetsMissingHigherLOD;
				break;
			}
		}
	}

	// Universal ChaosClothConfig Physics Sanity Gate (blocks slow-motion AnimDriveDamping / over-damping / parachute drag!)
	TArray<FString> Reasons;
	Report.bPhysicsConfigSanityPassed = true;
	for (const FSkelMeshRenderSection& Sec : LOD0.RenderSections)
	{
		if (!Sec.HasClothingData())
		{
			continue;
		}
		if (UClothingAssetCommon* ClothAsset = Cast<UClothingAssetCommon>(SkelMesh->GetClothingAsset(Sec.ClothingData.AssetGuid)))
		{
			if (const UChaosClothConfig* ChaosCfg = ClothAsset->GetClothConfig<UChaosClothConfig>())
			{
				Report.ClothDensity = ChaosCfg->Density;
				Report.ClothDamping = ChaosCfg->DampingCoefficient;
				Report.ClothLocalDamping = ChaosCfg->LocalDampingCoefficient;
				Report.ClothDragLow = ChaosCfg->Drag.Low;
				Report.ClothAnimDriveDampingLow = ChaosCfg->AnimDriveDamping.Low;
				Report.ClothGravityScale = ChaosCfg->GravityScale;

				if (ChaosCfg->AnimDriveDamping.Low > 0.02f)
				{
					Report.bPhysicsConfigSanityPassed = false;
					Reasons.Add(FString::Printf(TEXT("UNMASKED_ANIM_DRIVE_DAMPING_BRAKE(Low=%.3f>0.02)"), ChaosCfg->AnimDriveDamping.Low));
				}
				if (ChaosCfg->DampingCoefficient > 0.04f || ChaosCfg->LocalDampingCoefficient > 0.08f)
				{
					Report.bPhysicsConfigSanityPassed = false;
					Reasons.Add(FString::Printf(TEXT("OVERDAMPED_UNDERWATER_CONFIG(Damp=%.3f,Local=%.3f)"),
						ChaosCfg->DampingCoefficient, ChaosCfg->LocalDampingCoefficient));
				}
				if (ChaosCfg->Density > 0.01f && (ChaosCfg->Drag.Low / ChaosCfg->Density) > 0.20f)
				{
					Report.bPhysicsConfigSanityPassed = false;
					Reasons.Add(FString::Printf(TEXT("PARACHUTE_DRAG_TO_DENSITY_RATIO(Drag=%.3f/Dens=%.3f=%.2f>0.20)"),
						ChaosCfg->Drag.Low, ChaosCfg->Density, ChaosCfg->Drag.Low / ChaosCfg->Density));
				}
				break;
			}
		}
	}

	if (Report.NumLODs < 3)
	{
		Reasons.Add(FString::Printf(TEXT("INSUFFICIENT_LODS(%d<3)"), Report.NumLODs));
	}
	else if (Lod0Tris > 0 && Lod1Tris >= (int32)(Lod0Tris * 0.90f))
	{
		Reasons.Add(FString::Printf(TEXT("LOD1_NOT_REDUCED(L0=%d,L1=%d)"), Lod0Tris, Lod1Tris));
	}
	if (HigherLodClothSections > 0)
	{
		Reasons.Add(FString::Printf(TEXT("CLOTH_ACTIVE_ON_LOD2_PLUS(%d)"), HigherLodClothSections));
	}
	if (bFoundClothSection && !bLod0CpuAccess)
	{
		Reasons.Add(TEXT("LOD0_CPU_ACCESS_DISABLED"));
	}
	if (Lod1ClothSections > 0 && !bLod1CpuAccess)
	{
		Reasons.Add(TEXT("LOD1_CPU_ACCESS_DISABLED"));
	}
	if (Report.InvalidMaterialCount > 0)
	{
		Reasons.Add(FString::Printf(TEXT("INVALID_MATS(%d)"), Report.InvalidMaterialCount));
	}
	if (bFoundClothSection && !Report.bClothMaterialTwoSided)
	{
		Reasons.Add(TEXT("CLOTH_NOT_TWOSIDED"));
	}
	if (!Report.bCastShadowEnabled)
	{
		Reasons.Add(TEXT("SHADOWS_DISABLED"));
	}
	if (Report.BoundsScale < 1.0f)
	{
		Reasons.Add(FString::Printf(TEXT("LOW_BOUNDS_SCALE(%.2f)"), Report.BoundsScale));
	}

	Report.bPassed = Reasons.IsEmpty();
	Report.FailReason = FString::Join(Reasons, TEXT(" | "));

	FString J;
	J += TEXT("{\n");
	J += FString::Printf(TEXT("  \"passed\": %s,\n"), Report.bPassed ? TEXT("true") : TEXT("false"));
	J += FString::Printf(TEXT("  \"num_lods\": %d,\n"), Report.NumLODs);
	J += FString::Printf(TEXT("  \"lod0_cpu_access\": %s,\n"), bLod0CpuAccess ? TEXT("true") : TEXT("false"));
	J += FString::Printf(TEXT("  \"forced_lod\": %d,\n"), Report.CurrentForcedLOD);
	J += FString::Printf(TEXT("  \"active_cloth_lod0_sections\": %d,\n"), Report.ActiveClothLOD0Sections);
	J += FString::Printf(TEXT("  \"cloth_material_two_sided\": %s,\n"), Report.bClothMaterialTwoSided ? TEXT("true") : TEXT("false"));
	J += FString::Printf(TEXT("  \"cast_shadow_enabled\": %s,\n"), Report.bCastShadowEnabled ? TEXT("true") : TEXT("false"));
	J += FString::Printf(TEXT("  \"bounds_scale\": %.2f,\n"), Report.BoundsScale);
	J += FString::Printf(TEXT("  \"invalid_material_count\": %d,\n"), Report.InvalidMaterialCount);
	J += FString::Printf(TEXT("  \"morph_target_count\": %d,\n"), Report.MorphTargetCount);
	J += FString::Printf(TEXT("  \"morph_targets_missing_higher_lod\": %d,\n"), Report.MorphTargetsMissingHigherLOD);
	J += FString::Printf(TEXT("  \"physics_config_sanity_passed\": %s,\n"), Report.bPhysicsConfigSanityPassed ? TEXT("true") : TEXT("false"));
	J += FString::Printf(TEXT("  \"cloth_density\": %.3f,\n"), Report.ClothDensity);
	J += FString::Printf(TEXT("  \"cloth_damping\": %.3f,\n"), Report.ClothDamping);
	J += FString::Printf(TEXT("  \"cloth_local_damping\": %.3f,\n"), Report.ClothLocalDamping);
	J += FString::Printf(TEXT("  \"cloth_drag_low\": %.3f,\n"), Report.ClothDragLow);
	J += FString::Printf(TEXT("  \"cloth_anim_drive_damping_low\": %.3f,\n"), Report.ClothAnimDriveDampingLow);
	J += FString::Printf(TEXT("  \"cloth_gravity_scale\": %.3f,\n"), Report.ClothGravityScale);
	J += FString::Printf(TEXT("  \"lods\": %s,\n"), *LodDetailsJson);
	J += FString::Printf(TEXT("  \"fail_reason\": \"%s\"\n"), *EscapeJson(Report.FailReason));
	J += TEXT("}\n");
	Report.JsonReport = J;

	if (!OptionalSaveJsonPath.IsEmpty())
	{
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(OptionalSaveJsonPath), true);
		FFileHelper::SaveStringToFile(Report.JsonReport, *OptionalSaveJsonPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}
	return Report;
}

FString UMurimClothingAuditLibrary::CollectClothObjectCountSnapshotJson(bool bForceGC)
{
	if (bForceGC)
	{
		CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
	}

	int32 PhysicsAssets = 0;
	int32 TransientPhysicsAssets = 0;
	for (TObjectIterator<UPhysicsAsset> It; It; ++It)
	{
		if (IsValid(*It))
		{
			++PhysicsAssets;
			if (It->HasAnyFlags(RF_Transient) || It->GetOuter() == GetTransientPackage())
			{
				++TransientPhysicsAssets;
			}
		}
	}

	int32 ClothAssets = 0;
	for (TObjectIterator<UClothingAssetCommon> It; It; ++It)
	{
		if (IsValid(*It)) { ++ClothAssets; }
	}

	int32 SkelMeshes = 0;
	for (TObjectIterator<USkeletalMesh> It; It; ++It)
	{
		if (IsValid(*It)) { ++SkelMeshes; }
	}

	return FString::Printf(
		TEXT("{\"physics_assets\": %d, \"transient_physics_assets\": %d, \"cloth_assets\": %d, \"skeletal_meshes\": %d}"),
		PhysicsAssets, TransientPhysicsAssets, ClothAssets, SkelMeshes);
}
