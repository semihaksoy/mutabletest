#include "UI/MurimLobbyWebUI_Internal.h"

DEFINE_LOG_CATEGORY_STATIC(LogMurimWebUI, Log, All);

void UMurimLobbyWebUISubsystem::SyncLegacyStateCamera(const FString& StateName)
{
	const bool bHeadFocus =
		StateName.Contains(TEXT("Face"), ESearchCase::IgnoreCase) ||
		StateName.Contains(TEXT("Head"), ESearchCase::IgnoreCase) ||
		StateName.Contains(TEXT("Hair"), ESearchCase::IgnoreCase) ||
		StateName.Contains(TEXT("Skin"), ESearchCase::IgnoreCase) ||
		StateName.Contains(TEXT("Eye"), ESearchCase::IgnoreCase);

	if (bHeadFocus)
	{
		TargetCamDistCm = 115.0f;
		TargetCamHeightCm = 158.0f;
	}
	else
	{
		TargetCamDistCm = 365.0f;
		TargetCamHeightCm = 100.0f;
	}
	TargetPanRightCm = 0.0f;
	TargetPanUpCm = 0.0f;
}

void UMurimLobbyWebUISubsystem::SetTargetCameraOrbit(float RelYawDeg, float PitchDeg, bool bResetPan)
{
	TargetCharYawDeg = FMath::UnwindDegrees(InitialCharYaw + RelYawDeg);
	bHasTargetYawLerp = true;
	TargetOrbitPitchDeg = FMath::Clamp(PitchDeg, -38.0f, 70.0f);
	if (bResetPan)
	{
		TargetPanRightCm = 0.0f;
		TargetPanUpCm = 0.0f;
	}
}

void UMurimLobbyWebUISubsystem::AddCameraOrbitDelta(float DeltaYawDeg, float DeltaPitchDeg)
{
	bHasTargetYawLerp = false;
	if (AActor* CharActor = ResolveCharacterActor())
	{
		FRotator Rot = CharActor->GetActorRotation();
		Rot.Yaw = FMath::UnwindDegrees(Rot.Yaw + DeltaYawDeg);
		CharActor->SetActorRotation(Rot);
	}
	TargetOrbitPitchDeg = FMath::Clamp(TargetOrbitPitchDeg + DeltaPitchDeg, -38.0f, 70.0f);
}

void UMurimLobbyWebUISubsystem::ResetCameraPanTarget()
{
	TargetPanRightCm = 0.0f;
	TargetPanUpCm = 0.0f;
}

void UMurimLobbyWebUISubsystem::UpdateViewportCameraControls(float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	APlayerController* PC = World->GetFirstPlayerController();
	AActor* CharActor = ResolveCharacterActor();
	if (!PC || !CharActor)
	{
		return;
	}

	AActor* StudioCam = ResolveStudioCameraActor();
	if (StudioCam && PC->GetViewTarget() != StudioCam)
	{
		PC->SetViewTarget(StudioCam);
	}

	AActor* ViewTarget = PC->GetViewTarget();
	UCameraComponent* CamComp = ViewTarget ? ViewTarget->FindComponentByClass<UCameraComponent>() : nullptr;

	if (StudioCam && !bCapturedBaseCam)
	{
		const FVector Delta2D = StudioCam->GetActorLocation() - CharActor->GetActorLocation();
		const float InitDist = Delta2D.Size2D();
		if (InitDist > 10.0f)
		{
			BaseCamDir2D = FVector(Delta2D.X, Delta2D.Y, 0.0f).GetSafeNormal();
			TargetCamDistCm = FMath::Clamp(InitDist, 80.0f, 520.0f);
			CurrentCamDistCm = TargetCamDistCm;
		}
		const float InitZ = StudioCam->GetActorLocation().Z - CharActor->GetActorLocation().Z;
		TargetCamHeightCm = FMath::Clamp(InitZ, 50.0f, 190.0f);
		CurrentCamHeightCm = TargetCamHeightCm;
		bCapturedBaseCam = true;
	}

	float MX = 0.0f, MY = 0.0f;
	const bool bHasMouse = PC->GetMousePosition(MX, MY);
	int32 VX = 0, VY = 0;
	PC->GetViewportSize(VX, VY);
	float DpiScale = 1.0f;
	if (UGameViewportClient* GVC = World->GetGameViewport())
	{
		DpiScale = FMath::Max(0.5f, GVC->GetDPIScale());
	}
	const float LeftGuard = (bLeftCollapsed ? 76.0f : 410.0f) * DpiScale;
	const float RightGuard = static_cast<float>(VX) - (bRightCollapsed ? 76.0f : 350.0f) * DpiScale;
	const bool bInCenter = (VX <= 0) || (MX >= LeftGuard && MX <= RightGuard);

	// 1A. Native LMB/RMB Drag Orbit & Mouse Wheel Zoom in open 3D viewport
	const bool bOrbitDown = PC->IsInputKeyDown(EKeys::RightMouseButton) || PC->IsInputKeyDown(EKeys::LeftMouseButton);
	if (bOrbitDown && bHasMouse)
	{
		if (!bIsOrbitDragging)
		{
			if (bInCenter)
			{
				bIsOrbitDragging = true;
				bHasTargetYawLerp = false;
				LastOrbitMouseX = MX;
				LastOrbitMouseY = MY;
			}
		}
		else
		{
			const float DX = MX - LastOrbitMouseX;
			const float DY = MY - LastOrbitMouseY;
			LastOrbitMouseX = MX;
			LastOrbitMouseY = MY;
			FRotator Rot = CharActor->GetActorRotation();
			Rot.Yaw = FMath::UnwindDegrees(Rot.Yaw - DX * 0.38f);
			CharActor->SetActorRotation(Rot);
			TargetOrbitPitchDeg = FMath::Clamp(TargetOrbitPitchDeg + DY * 0.25f, -38.0f, 70.0f);
		}
	}
	else
	{
		bIsOrbitDragging = false;
	}

	if (bInCenter)
	{
		if (PC->WasInputKeyJustPressed(EKeys::MouseScrollUp))
		{
			TargetCamDistCm = FMath::Clamp(TargetCamDistCm * 0.88f, 65.0f, 620.0f);
		}
		else if (PC->WasInputKeyJustPressed(EKeys::MouseScrollDown))
		{
			TargetCamDistCm = FMath::Clamp(TargetCamDistCm * 1.13f, 65.0f, 620.0f);
		}
	}

	// 1B. Middle-Mouse-Button (MMB) Drag Panning in open 3D viewport
	const bool bMMBDown = PC->IsInputKeyDown(EKeys::MiddleMouseButton);
	if (bMMBDown && bHasMouse)
	{
		if (!bIsMiddleMousePanning)
		{
			if (bInCenter)
			{
				bIsMiddleMousePanning = true;
				LastPanMouseX = MX;
				LastPanMouseY = MY;
			}
		}
		else
		{
			const float DX = MX - LastPanMouseX;
			const float DY = MY - LastPanMouseY;
			LastPanMouseX = MX;
			LastPanMouseY = MY;

			const float DistCm = FMath::Clamp(CurrentCamDistCm, 60.0f, 900.0f);
			const float PanSens = 0.25f * FMath::Clamp(DistCm / 320.0f, 0.16f, 2.2f);
			TargetPanRightCm = FMath::Clamp(TargetPanRightCm - DX * PanSens, -160.0f, 160.0f);
			TargetPanUpCm = FMath::Clamp(TargetPanUpCm + DY * PanSens, -110.0f, 130.0f);
		}
	}
	else
	{
		bIsMiddleMousePanning = false;
	}

	// 2. Smoothly interpolate Character Yaw (when triggered by ViewCube face click)
	if (bHasTargetYawLerp)
	{
		FRotator CurRot = CharActor->GetActorRotation();
		const float DeltaY = FMath::FindDeltaAngleDegrees(CurRot.Yaw, TargetCharYawDeg);
		if (FMath::Abs(DeltaY) < 0.15f)
		{
			CurRot.Yaw = TargetCharYawDeg;
			bHasTargetYawLerp = false;
		}
		else
		{
			CurRot.Yaw = FMath::UnwindDegrees(CurRot.Yaw + DeltaY * FMath::Clamp(DeltaTime * 11.0f, 0.0f, 1.0f));
		}
		CharActor->SetActorRotation(CurRot);
	}

	// 3. Smoothly apply Distance, Framing Height, Pitch Orbit & Screen-Space Pan onto Studio CameraActor
	CurrentCamDistCm = FMath::FInterpTo(CurrentCamDistCm, TargetCamDistCm, DeltaTime, 10.0f);
	CurrentCamHeightCm = FMath::FInterpTo(CurrentCamHeightCm, TargetCamHeightCm, DeltaTime, 10.0f);
	CurrentPanRightCm = FMath::FInterpTo(CurrentPanRightCm, TargetPanRightCm, DeltaTime, 18.0f);
	CurrentPanUpCm = FMath::FInterpTo(CurrentPanUpCm, TargetPanUpCm, DeltaTime, 18.0f);
	CurrentOrbitPitchDeg = FMath::FInterpTo(CurrentOrbitPitchDeg, TargetOrbitPitchDeg, DeltaTime, 11.0f);

	if (StudioCam && bCapturedBaseCam)
	{
		const FVector CharPivot = CharActor->GetActorLocation() + FVector(0.0f, 0.0f, CurrentCamHeightCm);
		const FVector NewCamLoc = CharPivot + BaseCamDir2D * CurrentCamDistCm;
		StudioCam->SetActorLocationAndRotation(NewCamLoc, (CharPivot - NewCamLoc).Rotation());
	}

	if (CamComp && ViewTarget)
	{
		const float DistCm = FMath::Clamp(CurrentCamDistCm, 65.0f, 900.0f);
		const float PitchRad = FMath::DegreesToRadians(CurrentOrbitPitchDeg);
		const float SinP = FMath::Sin(PitchRad);
		const float CosP = FMath::Cos(PitchRad);

		// Orbit around character pivot at local (+DistCm, 0, 0), then offset along pitched camera Right & Up
		const float LocalX = DistCm * (1.0f - CosP) + CurrentPanUpCm * SinP;
		const float LocalY = CurrentPanRightCm;
		const float LocalZ = DistCm * SinP + CurrentPanUpCm * CosP;

		CamComp->SetRelativeLocation(FVector(LocalX, LocalY, LocalZ));
		CamComp->SetRelativeRotation(FRotator(-CurrentOrbitPitchDeg, 0.0f, 0.0f));
	}

	// 4. Compute exact live relative viewing angle (Yaw, Pitch) and stream to 3D ViewCube in RightBrowser
	float CamAzimuthDelta = 0.0f;
	if (ViewTarget)
	{
		const FVector Delta2D = ViewTarget->GetActorLocation() - CharActor->GetActorLocation();
		if (Delta2D.SizeSquared2D() > 1.0f)
		{
			const float CurAz = FMath::RadiansToDegrees(FMath::Atan2(Delta2D.Y, Delta2D.X));
			if (!bCapturedInitCamAzimuth)
			{
				InitialCamAzimuthDeg = CurAz;
				bCapturedInitCamAzimuth = true;
			}
			CamAzimuthDelta = FMath::UnwindDegrees(CurAz - InitialCamAzimuthDeg);
		}
	}

	const float RelYaw = FMath::UnwindDegrees((CharActor->GetActorRotation().Yaw - InitialCharYaw) - CamAzimuthDelta);
	const float CurPitch = CurrentOrbitPitchDeg;

	CamTelemetryAccum += DeltaTime;
	const bool bChanged =
		FMath::Abs(FMath::FindDeltaAngleDegrees(LastSentCamYaw, RelYaw)) > 0.25f ||
		FMath::Abs(LastSentCamPitch - CurPitch) > 0.20f ||
		FMath::Abs(LastSentPanX - CurrentPanRightCm) > 0.40f ||
		FMath::Abs(LastSentPanY - CurrentPanUpCm) > 0.40f;

	if (bChanged && CamTelemetryAccum >= 0.032f)
	{
		CamTelemetryAccum = 0.0f;
		LastSentCamYaw = RelYaw;
		LastSentCamPitch = CurPitch;
		LastSentPanX = CurrentPanRightCm;
		LastSentPanY = CurrentPanUpCm;

		if (RightBrowser.IsValid())
		{
			RightBrowser->ExecuteJavascript(FString::Printf(
				TEXT("window.onMurimCameraPose && window.onMurimCameraPose(%.2f, %.2f, %.1f, %.1f);"),
				RelYaw, CurPitch, CurrentPanRightCm, CurrentPanUpCm));
		}
	}
}

void UMurimLobbyWebUISubsystem::SetAnimState(int32 InIndex, bool bInPlaying, bool bInPaused, float InSpeed)
{
	CurrentAnimIndex = InIndex;
	bAnimPlaying = bInPlaying;
	bAnimPaused = bInPaused;
	AnimSpeed = InSpeed;
}

void UMurimLobbyWebUISubsystem::EnsureStudioAnimationIntact(bool bForceRestore)
{
	USkeletalMeshComponent* Body = ResolveBodyMeshComponent();
	if (!Body)
	{
		return;
	}

	USkeletalMesh* CurMesh = Body->GetSkeletalMeshAsset();
	if (!CurMesh)
	{
		return;
	}

	if (CurrentAnimIndex <= 0 || !StudioAnims.IsValidIndex(CurrentAnimIndex) || StudioAnims[CurrentAnimIndex].AssetPath.IsEmpty())
	{
		LastObservedBodyMesh = CurMesh;
		SavedAnimPosition = 0.0f;
		return;
	}

	UAnimSequence* ExpectedSeq = LoadObject<UAnimSequence>(nullptr, *StudioAnims[CurrentAnimIndex].AssetPath);
	if (!ExpectedSeq)
	{
		return;
	}

	const bool bMeshSwapped = (CurMesh != LastObservedBodyMesh.Get());
	const bool bModeWrong = (Body->GetAnimationMode() != EAnimationMode::AnimationSingleNode);
	UAnimSingleNodeInstance* SingleInst = Body->GetSingleNodeInstance();
	const bool bAssetLost = (!SingleInst || SingleInst->GetCurrentAsset() != ExpectedSeq);
	const bool bWantPlaying = (bAnimPlaying && !bAnimPaused);
	const bool bPlayStateMismatch = (SingleInst != nullptr) && (SingleInst->IsPlaying() != bWantPlaying);

	// When intact and not forced, continuously save current playback timestamp so any future Mutable mesh swap resumes seamlessly
	if (!bForceRestore && !bMeshSwapped && !bModeWrong && !bAssetLost && !bPlayStateMismatch)
	{
		SavedAnimPosition = Body->GetPosition();
		return;
	}

	const float PlayLen = FMath::Max(ExpectedSeq->GetPlayLength(), 0.001f);
	const float RestorePos = FMath::Clamp(FMath::Fmod(FMath::Max(0.0f, SavedAnimPosition), PlayLen), 0.0f, PlayLen);

	if (bForceRestore || bMeshSwapped || bModeWrong || bAssetLost)
	{
		Body->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		Body->SetAnimation(ExpectedSeq);
		Body->SetPlayRate(AnimSpeed);
		Body->SetPosition(RestorePos, false);
		if (bWantPlaying)
		{
			Body->Play(true);
		}
		else
		{
			Body->Stop();
		}
		Body->TickAnimation(0.0f, false);
		Body->RefreshBoneTransforms();
		Body->ForceClothNextUpdateTeleportAndReset();
	}
	else if (bPlayStateMismatch)
	{
		Body->SetPlayRate(AnimSpeed);
		if (bWantPlaying)
		{
			Body->Play(true);
		}
		else
		{
			Body->Stop();
		}
	}

	LastObservedBodyMesh = CurMesh;
	SavedAnimPosition = RestorePos;
}

void UMurimLobbyWebUISubsystem::SetClothToggleState(bool bInCloth, bool bInCapPhys, bool bInDrawCaps, bool bInBackstop)
{
	bClothEnabled = bInCloth;
	bCapPhysicsEnabled = bInCapPhys;
	bDrawCapsules = bInDrawCaps;
	bBackstopEnabled = bInBackstop;
}

AActor* UMurimLobbyWebUISubsystem::ResolveCharacterActor()
{
	if (CachedCharActor.IsValid())
	{
		return CachedCharActor.Get();
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* A = *It;
		if (A && A->GetClass()->GetName().Contains(TEXT("CharacterActor")))
		{
			CachedCharActor = A;
			return A;
		}
	}
	return nullptr;
}

USkeletalMeshComponent* UMurimLobbyWebUISubsystem::ResolveBodyMeshComponent()
{
	if (CachedBodyComp.IsValid())
	{
		return CachedBodyComp.Get();
	}
	AActor* CharActor = ResolveCharacterActor();
	if (!CharActor)
	{
		return nullptr;
	}
	TArray<USkeletalMeshComponent*> Comps;
	CharActor->GetComponents<USkeletalMeshComponent>(Comps);
	for (USkeletalMeshComponent* C : Comps)
	{
		if (C && C->GetName().Equals(TEXT("Body"), ESearchCase::IgnoreCase))
		{
			CachedBodyComp = C;
			return C;
		}
	}
	if (Comps.Num() > 0)
	{
		CachedBodyComp = Comps[0];
		return Comps[0];
	}
	return nullptr;
}

UCustomizableSkeletalComponent* UMurimLobbyWebUISubsystem::ResolveCustomizableComponent()
{
	if (CachedMutComp.IsValid())
	{
		return CachedMutComp.Get();
	}
	AActor* CharActor = ResolveCharacterActor();
	if (!CharActor)
	{
		return nullptr;
	}
	UCustomizableSkeletalComponent* Mut = CharActor->FindComponentByClass<UCustomizableSkeletalComponent>();
	CachedMutComp = Mut;
	return Mut;
}

UCustomizableObjectInstance* UMurimLobbyWebUISubsystem::ResolveCOInstance()
{
	if (UCustomizableSkeletalComponent* Mut = ResolveCustomizableComponent())
	{
		return Mut->GetCustomizableObjectInstance();
	}
	return nullptr;
}

AActor* UMurimLobbyWebUISubsystem::ResolveStudioCameraActor()
{
	if (CachedStudioCam.IsValid())
	{
		return CachedStudioCam.Get();
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}
	for (TActorIterator<ACameraActor> It(World); It; ++It)
	{
		if (ACameraActor* Cam = *It)
		{
			CachedStudioCam = Cam;
			return Cam;
		}
	}
	return nullptr;
}
