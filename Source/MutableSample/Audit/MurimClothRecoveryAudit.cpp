#include "Audit/MurimClothStability_Internal.h"

DEFINE_LOG_CATEGORY_STATIC(LogMurimClothStability, Log, All);

namespace MurimClothStabilityInternal
{
	static FTSTicker::FDelegateHandle GSmoothMotionHandle;
	static TArray<TWeakObjectPtr<AActor>> GTempCrowdActors;
}

bool UMurimClothingAuditLibrary::StartSmoothWorldMotionTest(
	AActor* TargetActor,
	FVector VelocityCmPerSec,
	float YawRateDegPerSec,
	float DurationSec)
{
	using namespace MurimClothStabilityInternal;
	if (GSmoothMotionHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(GSmoothMotionHandle);
		GSmoothMotionHandle.Reset();
	}
	if (!TargetActor || DurationSec <= 0.0f)
	{
		return false;
	}

	TWeakObjectPtr<AActor> WeakActor(TargetActor);
	const double EndTime = FPlatformTime::Seconds() + (double)DurationSec;
	GSmoothMotionHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateLambda([WeakActor, VelocityCmPerSec, YawRateDegPerSec, EndTime](float DeltaTime) -> bool
		{
			AActor* Act = WeakActor.Get();
			if (!Act || !IsValid(Act) || FPlatformTime::Seconds() >= EndTime)
			{
				GSmoothMotionHandle.Reset();
				return false;
			}
			const float ClampedDt = FMath::Clamp(DeltaTime, 0.001f, 0.05f);
			if (!VelocityCmPerSec.IsNearlyZero())
			{
				Act->SetActorLocation(Act->GetActorLocation() + VelocityCmPerSec * ClampedDt, false, nullptr, ETeleportType::None);
			}
			if (FMath::Abs(YawRateDegPerSec) > 1e-3f)
			{
				FRotator R = Act->GetActorRotation();
				R.Yaw += YawRateDegPerSec * ClampedDt;
				Act->SetActorRotation(R, ETeleportType::None);
			}
			return true;
		}),
		0.0f);
	return true;
}

int32 UMurimClothingAuditLibrary::SpawnTemporaryClothCrowd(
	USkeletalMeshComponent* TemplateComp,
	int32 ExtraCount,
	bool bDisableDistantCloth,
	UAnimSequenceBase* WalkAnim)
{
	using namespace MurimClothStabilityInternal;
	if (!TemplateComp || !TemplateComp->GetWorld() || !TemplateComp->GetSkeletalMeshAsset())
	{
		return 0;
	}
	DestroyTemporaryClothCrowd(TemplateComp);

	UWorld* World = TemplateComp->GetWorld();
	USkeletalMesh* Mesh = TemplateComp->GetSkeletalMeshAsset();
	const FVector BaseLoc = TemplateComp->GetOwner() ? TemplateComp->GetOwner()->GetActorLocation() : TemplateComp->GetComponentLocation();

	int32 Spawned = 0;
	for (int32 i = 0; i < ExtraCount; ++i)
	{
		const float Ang = (2.0f * PI * (float)i) / FMath::Max(1, ExtraCount);
		const float Dist = (i < 2) ? 140.0f : 380.0f;
		const FVector Loc = BaseLoc + FVector(FMath::Cos(Ang) * Dist, FMath::Sin(Ang) * Dist, 0.0f);
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ASkeletalMeshActor* Cloned = World->SpawnActor<ASkeletalMeshActor>(Loc, FRotator::ZeroRotator, SP);
		if (!Cloned || !Cloned->GetSkeletalMeshComponent())
		{
			continue;
		}
		USkeletalMeshComponent* SC = Cloned->GetSkeletalMeshComponent();
		SC->SetSkeletalMeshAsset(Mesh);
		for (int32 m = 0; m < TemplateComp->GetNumMaterials(); ++m)
		{
			if (UMaterialInterface* MI = TemplateComp->GetMaterial(m))
			{
				SC->SetMaterial(m, MI);
			}
		}
		if (WalkAnim)
		{
			SC->SetAnimationMode(EAnimationMode::AnimationSingleNode);
			SC->SetAnimation(WalkAnim);
			SC->Play(true);
		}
		const bool bDisable = bDisableDistantCloth && (i >= 2);
		SC->bDisableClothSimulation = bDisable;
		GTempCrowdActors.Add(Cloned);
		++Spawned;
	}
	return Spawned;
}

int32 UMurimClothingAuditLibrary::DestroyTemporaryClothCrowd(UObject* WorldContextObject)
{
	using namespace MurimClothStabilityInternal;
	int32 Destroyed = 0;
	for (TWeakObjectPtr<AActor>& WeakA : GTempCrowdActors)
	{
		if (AActor* Act = WeakA.Get())
		{
			if (IsValid(Act))
			{
				Act->Destroy();
				++Destroyed;
			}
		}
	}
	GTempCrowdActors.Reset();
	return Destroyed;
}

namespace MurimClothRecoveryInternal
{
	struct FRecoverySample
	{
		float SimTimeSec = 0.0f;
		float SimDt = 0.0f;
		TArray<FVector3f> PositionsComp;
		float SeamDriftMm = 0.0f;
		float FlareP95Cm = 0.0f;
		float FlareMaxCm = 0.0f;
	};

	struct FRecoverySession
	{
		bool bActive = false;
		bool bCompleted = false;
		float TargetSimSec = 1.25f;
		float AccumSimSec = 0.0f;
		TWeakObjectPtr<USkeletalMeshComponent> WeakComp;
		TArray<FVector3f> RestPositionsComp;
		TArray<uint8> IsPinnedVert;
		TArray<uint8> IsLowerDynamicVert;
		TArray<FRecoverySample> Samples;
		FTSTicker::FDelegateHandle TickerHandle;
	};

	static FRecoverySession GRecovery;

	static void ComputeFlareStats(
		const TArray<FVector3f>& LivePos,
		const TArray<FVector3f>& RestPos,
		const TArray<uint8>& LowerMask,
		const FVector& PelvisComp,
		float& OutP95Cm,
		float& OutMaxCm)
	{
		// Measure outward radial flare + upward lift beyond rest A-Pose (detects stuck floating flaps & parachute drag,
		// without false-failing on natural inward/downward gravity drape of supple fabric!)
		TArray<float> Lifts;
		Lifts.Reserve(LivePos.Num());
		float MaxL = 0.0f;
		const float PelX = (float)PelvisComp.X;
		const float PelY = (float)PelvisComp.Y;
		const int32 N = FMath::Min(LivePos.Num(), RestPos.Num());
		for (int32 i = 0; i < N; ++i)
		{
			if (LowerMask.IsValidIndex(i) && LowerMask[i] != 0)
			{
				const float RestRad = FMath::Sqrt(FMath::Square(RestPos[i].X - PelX) + FMath::Square(RestPos[i].Y - PelY));
				const float LiveRad = FMath::Sqrt(FMath::Square(LivePos[i].X - PelX) + FMath::Square(LivePos[i].Y - PelY));
				const float OutRad = FMath::Max(0.0f, LiveRad - RestRad);
				const float UpLift = FMath::Max(0.0f, LivePos[i].Z - RestPos[i].Z);
				const float LiftCm = FMath::Sqrt(OutRad * OutRad + UpLift * UpLift);
				Lifts.Add(LiftCm);
				if (LiftCm > MaxL) { MaxL = LiftCm; }
			}
		}
		if (Lifts.IsEmpty())
		{
			OutP95Cm = 0.0f;
			OutMaxCm = 0.0f;
			return;
		}
		Lifts.Sort();
		OutP95Cm = Lifts[FMath::Clamp((int32)(Lifts.Num() * 0.95f), 0, Lifts.Num() - 1)];
		OutMaxCm = MaxL;
	}
}

bool UMurimClothingAuditLibrary::StartClothRecoverySampling(USkeletalMeshComponent* SkelComp, float TargetSimSec)
{
	using namespace MurimClothStabilityInternal;
	using namespace MurimClothRecoveryInternal;

	if (GRecovery.TickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(GRecovery.TickerHandle);
		GRecovery.TickerHandle.Reset();
	}
	GRecovery = FRecoverySession();

	if (!SkelComp || !SkelComp->GetSkeletalMeshAsset())
	{
		return false;
	}
	USkeletalMesh* SkelMesh = SkelComp->GetSkeletalMeshAsset();
	const FSkeletalMeshRenderData* RenderData = SkelMesh->GetResourceForRendering();
	if (!RenderData || RenderData->LODRenderData.IsEmpty())
	{
		return false;
	}

	// Extract live frame 0 + rest A-Pose positions from the active ClothAsset PhysicalMeshData
	TArray<FVector3f> Frame0Pos;
	TArray<uint8> PinnedMask;
	FVector PelvisComp;
	float SeamDriftMm = 0.0f;
	if (!ExtractLiveClothSimFrame(SkelComp, Frame0Pos, PinnedMask, PelvisComp, SeamDriftMm) || Frame0Pos.IsEmpty())
	{
		return false;
	}

	const FSkeletalMeshLODRenderData& LOD0 = RenderData->LODRenderData[0];
	TArray<FVector3f> RestPos;
	for (const FSkelMeshRenderSection& Sec : LOD0.RenderSections)
	{
		if (!Sec.HasClothingData()) { continue; }
		if (UClothingAssetCommon* ClothAsset = Cast<UClothingAssetCommon>(SkelMesh->GetClothingAsset(Sec.ClothingData.AssetGuid)))
		{
			if (ClothAsset->LodData.IsValidIndex(Sec.ClothingData.AssetLodIndex))
			{
				const FClothPhysicalMeshData& PhysMesh = ClothAsset->LodData[Sec.ClothingData.AssetLodIndex].PhysicalMeshData;
				if (PhysMesh.Vertices.Num() == Frame0Pos.Num())
				{
					RestPos = PhysMesh.Vertices;
					break;
				}
			}
		}
	}
	if (RestPos.Num() != Frame0Pos.Num())
	{
		return false;
	}

	// Identify lower-65% dynamic vertices (the hanging hem / flaps whose gravity recovery we measure!)
	float MinDynZ = 1e9f, MaxDynZ = -1e9f;
	for (int32 i = 0; i < RestPos.Num(); ++i)
	{
		if (!PinnedMask.IsValidIndex(i) || PinnedMask[i] == 0)
		{
			MinDynZ = FMath::Min(MinDynZ, RestPos[i].Z);
			MaxDynZ = FMath::Max(MaxDynZ, RestPos[i].Z);
		}
	}
	const float LowerCutoffZ = MinDynZ + (MaxDynZ - MinDynZ) * 0.65f;
	TArray<uint8> LowerMask;
	LowerMask.Init(0, RestPos.Num());
	for (int32 i = 0; i < RestPos.Num(); ++i)
	{
		if ((!PinnedMask.IsValidIndex(i) || PinnedMask[i] == 0) && RestPos[i].Z <= LowerCutoffZ)
		{
			LowerMask[i] = 1;
		}
	}

	GRecovery.bActive = true;
	GRecovery.bCompleted = false;
	GRecovery.TargetSimSec = FMath::Clamp(TargetSimSec, 0.4f, 4.0f);
	GRecovery.AccumSimSec = 0.0f;
	GRecovery.WeakComp = SkelComp;
	GRecovery.RestPositionsComp = MoveTemp(RestPos);
	GRecovery.IsPinnedVert = MoveTemp(PinnedMask);
	GRecovery.IsLowerDynamicVert = MoveTemp(LowerMask);

	FRecoverySample S0;
	S0.SimTimeSec = 0.0f;
	S0.SimDt = 0.0f;
	S0.PositionsComp = MoveTemp(Frame0Pos);
	S0.SeamDriftMm = SeamDriftMm;
	ComputeFlareStats(S0.PositionsComp, GRecovery.RestPositionsComp, GRecovery.IsLowerDynamicVert, PelvisComp, S0.FlareP95Cm, S0.FlareMaxCm);
	GRecovery.Samples.Add(MoveTemp(S0));

	GRecovery.TickerHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateLambda([](float DeltaTime) -> bool
		{
			if (!GRecovery.bActive || GRecovery.bCompleted)
			{
				GRecovery.TickerHandle.Reset();
				return false;
			}
			USkeletalMeshComponent* Comp = GRecovery.WeakComp.Get();
			if (!Comp || !IsValid(Comp))
			{
				GRecovery.bCompleted = true;
				GRecovery.TickerHandle.Reset();
				return false;
			}
			TArray<FVector3f> Pos;
			TArray<uint8> Pin;
			FVector Pelvis;
			float DriftMm = 0.0f;
			if (!ExtractLiveClothSimFrame(Comp, Pos, Pin, Pelvis, DriftMm) || Pos.Num() != GRecovery.RestPositionsComp.Num())
			{
				return true;
			}
			// Chaos Cloth clamps each tick to MaxDeltaTime = 1/30s (0.033333s) -> FPS-independent real sim clock!
			const float SimDt = FMath::Clamp(DeltaTime, 1e-4f, 1.0f / 30.0f);
			GRecovery.AccumSimSec += SimDt;

			FRecoverySample S;
			S.SimTimeSec = GRecovery.AccumSimSec;
			S.SimDt = SimDt;
			S.PositionsComp = MoveTemp(Pos);
			S.SeamDriftMm = DriftMm;
			ComputeFlareStats(S.PositionsComp, GRecovery.RestPositionsComp, GRecovery.IsLowerDynamicVert, Pelvis, S.FlareP95Cm, S.FlareMaxCm);
			GRecovery.Samples.Add(MoveTemp(S));

			if (GRecovery.AccumSimSec >= GRecovery.TargetSimSec)
			{
				GRecovery.bCompleted = true;
				GRecovery.TickerHandle.Reset();
				return false;
			}
			return true;
		}),
		0.0f);

	return true;
}

bool UMurimClothingAuditLibrary::IsClothRecoverySamplingComplete()
{
	return !MurimClothRecoveryInternal::GRecovery.bActive || MurimClothRecoveryInternal::GRecovery.bCompleted;
}

FMurimClothRecoveryReport UMurimClothingAuditLibrary::FinishClothRecoverySampling(
	float MinPeakFallSpeedCmPerSec,
	float MaxRecover85PctSimSec,
	float MaxFinalFlareP95Cm,
	float MaxAllowedSignFlipPct,
	const FString& OptionalSaveJsonPath)
{
	using namespace MurimClothStabilityInternal;
	using namespace MurimClothRecoveryInternal;

	if (GRecovery.TickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(GRecovery.TickerHandle);
		GRecovery.TickerHandle.Reset();
	}

	FMurimClothRecoveryReport Report;
	const int32 M = GRecovery.Samples.Num();
	if (M < 4)
	{
		Report.FailReason = FString::Printf(TEXT("INSUFFICIENT_RECOVERY_SAMPLES(%d)"), M);
		GRecovery.bActive = false;
		return Report;
	}

	const int32 N = GRecovery.RestPositionsComp.Num();
	Report.SimTickCount = M - 1;
	Report.TotalSimSec = GRecovery.Samples.Last().SimTimeSec;
	Report.InitialFlareP95Cm = GRecovery.Samples[0].FlareP95Cm;
	Report.FinalFlareP95Cm = GRecovery.Samples.Last().FlareP95Cm;
	Report.FinalFlareMaxCm = GRecovery.Samples.Last().FlareMaxCm;

	// Target flare threshold = drop 85% of excess above resting natural drape (~3.0cm) or reach <= MaxFinalFlareP95Cm
	const float RestBaselineCm = 3.0f;
	const float ExcessCm = FMath::Max(0.0f, Report.InitialFlareP95Cm - RestBaselineCm);
	const float TargetFlareCm = FMath::Max(MaxFinalFlareP95Cm, RestBaselineCm + ExcessCm * 0.15f);
	Report.TimeToRecover85PctSimSec = -1.0f;

	TArray<FVector3f> PrevDir;
	PrevDir.Init(FVector3f::ZeroVector, N);
	TArray<int32> FlipCounts;
	FlipCounts.Init(0, N);
	int32 LowerDynCount = 0;
	for (int32 i = 0; i < N; ++i)
	{
		if (GRecovery.IsLowerDynamicVert.IsValidIndex(i) && GRecovery.IsLowerDynamicVert[i] != 0) { ++LowerDynCount; }
	}

	// Track peak P90 falling speed across all ticks, recovery time, waist seam drift, and post-landing sign flips
	TArray<float> LastTickSpeeds;
	for (int32 f = 0; f < M; ++f)
	{
		const FRecoverySample& Cur = GRecovery.Samples[f];
		Report.WaistSeamMaxDriftMm = FMath::Max(Report.WaistSeamMaxDriftMm, Cur.SeamDriftMm);
		if (Report.TimeToRecover85PctSimSec < 0.0f && Cur.FlareP95Cm <= TargetFlareCm)
		{
			Report.TimeToRecover85PctSimSec = Cur.SimTimeSec;
		}
		if (f == 0) { continue; }

		const FRecoverySample& Prev = GRecovery.Samples[f - 1];
		const float SimDt = FMath::Max(1e-4f, Cur.SimDt);
		TArray<float> TickSpeeds;
		TickSpeeds.Reserve(LowerDynCount);

		const bool bInLateWindow = (Cur.SimTimeSec >= Report.TotalSimSec * 0.55f);
		for (int32 i = 0; i < N; ++i)
		{
			if (!GRecovery.IsLowerDynamicVert.IsValidIndex(i) || GRecovery.IsLowerDynamicVert[i] == 0) { continue; }
			const FVector3f Delta = Cur.PositionsComp[i] - Prev.PositionsComp[i];
			const float StepCm = Delta.Size();
			const float Spd = StepCm / SimDt;
			TickSpeeds.Add(Spd);

			if (bInLateWindow && StepCm >= 0.30f)
			{
				const FVector3f Dir = Delta / StepCm;
				if (!PrevDir[i].IsNearlyZero() && FVector3f::DotProduct(PrevDir[i], Dir) < -0.45f)
				{
					++FlipCounts[i];
				}
				PrevDir[i] = Dir;
			}
		}

		if (!TickSpeeds.IsEmpty())
		{
			TickSpeeds.Sort();
			const float P90Spd = TickSpeeds[FMath::Clamp((int32)(TickSpeeds.Num() * 0.90f), 0, TickSpeeds.Num() - 1)];
			if (P90Spd > Report.PeakFallSpeedCmPerSec)
			{
				Report.PeakFallSpeedCmPerSec = P90Spd;
			}
			if (f == M - 1)
			{
				LastTickSpeeds = MoveTemp(TickSpeeds);
			}
		}
	}

	if (!LastTickSpeeds.IsEmpty())
	{
		Report.FinalP95SpeedCmPerSec = LastTickSpeeds[FMath::Clamp((int32)(LastTickSpeeds.Num() * 0.95f), 0, LastTickSpeeds.Num() - 1)];
	}

	int32 FlipVerts = 0;
	for (int32 i = 0; i < N; ++i)
	{
		if (FlipCounts[i] >= 3) { ++FlipVerts; }
	}
	Report.SignFlipPct = (LowerDynCount > 0) ? (100.0f * (float)FlipVerts / (float)LowerDynCount) : 0.0f;

	TArray<FString> Reasons;
	if (Report.InitialFlareP95Cm < 6.0f)
	{
		Reasons.Add(FString::Printf(TEXT("TEST_POSE_DID_NOT_FLARE_SKIRT(init=%.1fcm<6.0cm)"), Report.InitialFlareP95Cm));
	}
	if (Report.PeakFallSpeedCmPerSec < MinPeakFallSpeedCmPerSec)
	{
		Reasons.Add(FString::Printf(TEXT("SLOWMO_OVERDAMPED_FALL(peak=%.1f<%.1fcm/s)"), Report.PeakFallSpeedCmPerSec, MinPeakFallSpeedCmPerSec));
	}
	if (Report.TimeToRecover85PctSimSec < 0.0f || Report.TimeToRecover85PctSimSec > MaxRecover85PctSimSec)
	{
		Reasons.Add(FString::Printf(TEXT("SLOW_RECOVERY_OR_STUCK_FLAP(t85=%.2fs>%.2fs,finalP95=%.1fcm)"),
			Report.TimeToRecover85PctSimSec, MaxRecover85PctSimSec, Report.FinalFlareP95Cm));
	}
	if (Report.FinalFlareP95Cm > MaxFinalFlareP95Cm)
	{
		Reasons.Add(FString::Printf(TEXT("STUCK_FLOATING_FLAP(finalP95=%.1f>%.1fcm)"), Report.FinalFlareP95Cm, MaxFinalFlareP95Cm));
	}
	if (Report.SignFlipPct > MaxAllowedSignFlipPct)
	{
		Reasons.Add(FString::Printf(TEXT("POST_LANDING_FLICKER(%.1f%%>%.1f%%)"), Report.SignFlipPct, MaxAllowedSignFlipPct));
	}
	if (Report.WaistSeamMaxDriftMm > 1.0f)
	{
		Reasons.Add(FString::Printf(TEXT("WAIST_SEAM_DRIFT(%.2fmm>1.0mm)"), Report.WaistSeamMaxDriftMm));
	}

	Report.bPassed = Reasons.IsEmpty();
	Report.FailReason = FString::Join(Reasons, TEXT(" | "));

	FString J;
	J += TEXT("{\n");
	J += FString::Printf(TEXT("  \"passed\": %s,\n"), Report.bPassed ? TEXT("true") : TEXT("false"));
	J += FString::Printf(TEXT("  \"sim_ticks\": %d,\n"), Report.SimTickCount);
	J += FString::Printf(TEXT("  \"total_sim_sec\": %.3f,\n"), Report.TotalSimSec);
	J += FString::Printf(TEXT("  \"initial_flare_p95_cm\": %.2f,\n"), Report.InitialFlareP95Cm);
	J += FString::Printf(TEXT("  \"final_flare_p95_cm\": %.2f,\n"), Report.FinalFlareP95Cm);
	J += FString::Printf(TEXT("  \"final_flare_max_cm\": %.2f,\n"), Report.FinalFlareMaxCm);
	J += FString::Printf(TEXT("  \"peak_fall_speed_cms\": %.2f,\n"), Report.PeakFallSpeedCmPerSec);
	J += FString::Printf(TEXT("  \"time_to_recover_85pct_sim_sec\": %.3f,\n"), Report.TimeToRecover85PctSimSec);
	J += FString::Printf(TEXT("  \"final_p95_speed_cms\": %.2f,\n"), Report.FinalP95SpeedCmPerSec);
	J += FString::Printf(TEXT("  \"sign_flip_pct\": %.2f,\n"), Report.SignFlipPct);
	J += FString::Printf(TEXT("  \"waist_seam_max_drift_mm\": %.3f,\n"), Report.WaistSeamMaxDriftMm);
	J += FString::Printf(TEXT("  \"fail_reason\": \"%s\"\n"), *EscapeJson(Report.FailReason));
	J += TEXT("}\n");
	Report.JsonReport = J;

	if (!OptionalSaveJsonPath.IsEmpty())
	{
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(OptionalSaveJsonPath), true);
		FFileHelper::SaveStringToFile(Report.JsonReport, *OptionalSaveJsonPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}

	GRecovery.bActive = false;
	return Report;
}
