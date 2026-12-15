#include "UI/MurimLobbyWebUI_Internal.h"

FString UMurimLobbyUIBridge::SelectAnimation(int32 AnimIndex, bool bAutoPlay)
{
	if (!OwnerSubsystem)
	{
		return TEXT("{}");
	}
	const TArray<FMurimStudioAnimEntry>& Anims = OwnerSubsystem->GetStudioAnimations();
	if (!Anims.IsValidIndex(AnimIndex))
	{
		return GetStudioStatusJson();
	}

	USkeletalMeshComponent* Body = OwnerSubsystem->ResolveBodyMeshComponent();
	if (!Body)
	{
		return GetStudioStatusJson();
	}

	const float Speed = OwnerSubsystem->GetAnimSpeed();
	if (AnimIndex == 0 || Anims[AnimIndex].AssetPath.IsEmpty())
	{
		Body->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		Body->SetAnimation(nullptr);
		Body->Stop();
		Body->SetPosition(0.0f, false);
		Body->RefreshBoneTransforms();
		Body->ForceClothNextUpdateTeleportAndReset();
		OwnerSubsystem->SetSavedAnimPosition(0.0f);
		OwnerSubsystem->SetAnimState(0, false, false, Speed);
		return GetStudioStatusJson();
	}

	UAnimSequence* Seq = LoadObject<UAnimSequence>(nullptr, *Anims[AnimIndex].AssetPath);
	if (!Seq)
	{
		UE_LOG(LogMurimWebUI, Warning, TEXT("SelectAnimation: Could not load %s"), *Anims[AnimIndex].AssetPath);
		return GetStudioStatusJson();
	}

	OwnerSubsystem->SetSavedAnimPosition(0.0f);
	OwnerSubsystem->SetAnimState(AnimIndex, bAutoPlay, false, Speed);
	OwnerSubsystem->EnsureStudioAnimationIntact(true);

	return GetStudioStatusJson();
}

FString UMurimLobbyUIBridge::PlayAnimation()
{
	if (!OwnerSubsystem)
	{
		return TEXT("{}");
	}
	int32 Idx = OwnerSubsystem->GetCurrentAnimIndex();
	if (Idx <= 0)
	{
		// Default to Walk if user hits Play while in A-Pose
		Idx = 2;
		return SelectAnimation(Idx, true);
	}

	const float Speed = OwnerSubsystem->GetAnimSpeed();
	OwnerSubsystem->SetAnimState(Idx, true, false, Speed);
	OwnerSubsystem->EnsureStudioAnimationIntact(true);
	return GetStudioStatusJson();
}

FString UMurimLobbyUIBridge::PauseAnimation()
{
	if (!OwnerSubsystem)
	{
		return TEXT("{}");
	}
	USkeletalMeshComponent* Body = OwnerSubsystem->ResolveBodyMeshComponent();
	const int32 Idx = OwnerSubsystem->GetCurrentAnimIndex();
	const float Speed = OwnerSubsystem->GetAnimSpeed();
	if (Body && Idx > 0)
	{
		if (Body->GetAnimationMode() == EAnimationMode::AnimationSingleNode && Body->GetSingleNodeInstance())
		{
			OwnerSubsystem->SetSavedAnimPosition(Body->GetPosition());
		}
		if (OwnerSubsystem->IsAnimPaused())
		{
			OwnerSubsystem->SetAnimState(Idx, true, false, Speed);
			OwnerSubsystem->EnsureStudioAnimationIntact(true);
		}
		else
		{
			OwnerSubsystem->SetAnimState(Idx, false, true, Speed);
			OwnerSubsystem->EnsureStudioAnimationIntact(true);
		}
	}
	return GetStudioStatusJson();
}

FString UMurimLobbyUIBridge::StopAnimation()
{
	if (!OwnerSubsystem)
	{
		return TEXT("{}");
	}
	const int32 Idx = OwnerSubsystem->GetCurrentAnimIndex();
	const float Speed = OwnerSubsystem->GetAnimSpeed();
	if (Idx > 0)
	{
		OwnerSubsystem->SetSavedAnimPosition(0.0f);
		OwnerSubsystem->SetAnimState(Idx, false, false, Speed);
		OwnerSubsystem->EnsureStudioAnimationIntact(true);
	}
	return GetStudioStatusJson();
}

FString UMurimLobbyUIBridge::ResetToAPose()
{
	return SelectAnimation(0, false);
}

FString UMurimLobbyUIBridge::ScrubAnimation(float NormalizedTime)
{
	if (!OwnerSubsystem)
	{
		return TEXT("{}");
	}
	const int32 Idx = OwnerSubsystem->GetCurrentAnimIndex();
	const TArray<FMurimStudioAnimEntry>& Anims = OwnerSubsystem->GetStudioAnimations();
	if (Idx <= 0 || !Anims.IsValidIndex(Idx))
	{
		return GetStudioStatusJson();
	}

	if (UAnimSequence* Seq = LoadObject<UAnimSequence>(nullptr, *Anims[Idx].AssetPath))
	{
		const float Len = FMath::Max(Seq->GetPlayLength(), 0.001f);
		const float TargetPos = FMath::Clamp(NormalizedTime, 0.0f, 1.0f) * Len;
		OwnerSubsystem->SetSavedAnimPosition(TargetPos);
		OwnerSubsystem->SetAnimState(Idx, false, true, OwnerSubsystem->GetAnimSpeed());
		OwnerSubsystem->EnsureStudioAnimationIntact(true);
	}
	return GetStudioStatusJson();
}

FString UMurimLobbyUIBridge::SetAnimSpeed(float Speed)
{
	if (!OwnerSubsystem)
	{
		return TEXT("{}");
	}
	const float Clamped = FMath::Clamp(Speed, 0.1f, 2.0f);
	OwnerSubsystem->SetAnimState(
		OwnerSubsystem->GetCurrentAnimIndex(),
		OwnerSubsystem->IsAnimPlaying(),
		OwnerSubsystem->IsAnimPaused(),
		Clamped);
	if (OwnerSubsystem->GetCurrentAnimIndex() > 0)
	{
		if (USkeletalMeshComponent* Body = OwnerSubsystem->ResolveBodyMeshComponent())
		{
			if (Body->GetAnimationMode() == EAnimationMode::AnimationSingleNode && Body->GetSingleNodeInstance())
			{
				Body->SetPlayRate(Clamped);
			}
			else
			{
				OwnerSubsystem->EnsureStudioAnimationIntact(true);
			}
		}
	}
	return GetStudioStatusJson();
}

FString UMurimLobbyUIBridge::SetClothEnabled(bool bEnabled)
{
	if (!OwnerSubsystem)
	{
		return TEXT("{}");
	}
	MurimWebUIInternal::ExecuteConsoleCmd(OwnerSubsystem->GetWorld(), bEnabled ? TEXT("p.ClothPhysics 1") : TEXT("p.ClothPhysics 0"));
	if (USkeletalMeshComponent* Body = OwnerSubsystem->ResolveBodyMeshComponent())
	{
		Body->bDisableClothSimulation = !bEnabled;
		if (bEnabled)
		{
			Body->RecreateClothingActors();
		}
	}
	OwnerSubsystem->SetClothToggleState(
		bEnabled,
		OwnerSubsystem->IsCapPhysicsEnabled(),
		OwnerSubsystem->IsDrawCapsules(),
		OwnerSubsystem->IsBackstopEnabled());
	return GetStudioStatusJson();
}

FString UMurimLobbyUIBridge::SetCapPhysicsEnabled(bool bEnabled)
{
	if (!OwnerSubsystem)
	{
		return TEXT("{}");
	}
	MurimWebUIInternal::ExecuteConsoleCmd(OwnerSubsystem->GetWorld(),
		bEnabled ? TEXT("murim.ClothCapsulesEnabled 1") : TEXT("murim.ClothCapsulesEnabled 0"));
	if (USkeletalMeshComponent* Body = OwnerSubsystem->ResolveBodyMeshComponent())
	{
		UMurimMutableTestLibrary::SyncClothToReshapedMutableMesh(Body);
	}
	OwnerSubsystem->SetClothToggleState(
		OwnerSubsystem->IsClothEnabled(),
		bEnabled,
		OwnerSubsystem->IsDrawCapsules(),
		OwnerSubsystem->IsBackstopEnabled());
	return GetStudioStatusJson();
}

FString UMurimLobbyUIBridge::SetDrawCapsules(bool bEnabled)
{
	if (!OwnerSubsystem)
	{
		return TEXT("{}");
	}
	UWorld* W = OwnerSubsystem->GetWorld();
	MurimWebUIInternal::ExecuteConsoleCmd(W, bEnabled ? TEXT("p.Chaos.DebugDraw.Enabled 1") : TEXT("p.Chaos.DebugDraw.Enabled 0"));
	MurimWebUIInternal::ExecuteConsoleCmd(W, bEnabled ? TEXT("p.ChaosCloth.DebugDrawCollision 1") : TEXT("p.ChaosCloth.DebugDrawCollision 0"));
	OwnerSubsystem->SetClothToggleState(
		OwnerSubsystem->IsClothEnabled(),
		OwnerSubsystem->IsCapPhysicsEnabled(),
		bEnabled,
		OwnerSubsystem->IsBackstopEnabled());
	return GetStudioStatusJson();
}

FString UMurimLobbyUIBridge::SetBackstopEnabled(bool bEnabled)
{
	if (!OwnerSubsystem)
	{
		return TEXT("{}");
	}
	MurimWebUIInternal::ExecuteConsoleCmd(OwnerSubsystem->GetWorld(),
		bEnabled ? TEXT("murim.ClothBackstopEnabled 1") : TEXT("murim.ClothBackstopEnabled 0"));
	if (USkeletalMeshComponent* Body = OwnerSubsystem->ResolveBodyMeshComponent())
	{
		UMurimMutableTestLibrary::SyncClothToReshapedMutableMesh(Body);
	}
	OwnerSubsystem->SetClothToggleState(
		OwnerSubsystem->IsClothEnabled(),
		OwnerSubsystem->IsCapPhysicsEnabled(),
		OwnerSubsystem->IsDrawCapsules(),
		bEnabled);
	return GetStudioStatusJson();
}

FString UMurimLobbyUIBridge::SetCameraPreset(const FString& PresetName)
{
	if (!OwnerSubsystem)
	{
		return TEXT("{}");
	}

	if (PresetName == TEXT("body"))
	{
		OwnerSubsystem->ResetCameraPanTarget();
		OwnerSubsystem->SyncLegacyStateCamera(TEXT("Outfit"));
	}
	else if (PresetName == TEXT("head"))
	{
		OwnerSubsystem->ResetCameraPanTarget();
		OwnerSubsystem->SyncLegacyStateCamera(TEXT("Face Shape"));
	}
	else if (PresetName == TEXT("reset"))
	{
		// Snap character back to InitialCharYaw BEFORE SyncLegacyStateCamera("Outfit")
		// so DGGUI reads the front CameraSocket at 0 deg instead of an old rotated yaw!
		if (AActor* CharActor = OwnerSubsystem->ResolveCharacterActor())
		{
			FRotator Rot = CharActor->GetActorRotation();
			Rot.Yaw = OwnerSubsystem->GetInitialCharacterYaw();
			CharActor->SetActorRotation(Rot);
		}
		OwnerSubsystem->SetTargetCameraOrbit(0.0f, 0.0f, true);
		OwnerSubsystem->SyncLegacyStateCamera(TEXT("Outfit"));
	}
	else if (PresetName == TEXT("front"))
	{
		OwnerSubsystem->SetTargetCameraOrbit(0.0f, 0.0f, false);
	}
	else if (PresetName == TEXT("side_l"))
	{
		OwnerSubsystem->SetTargetCameraOrbit(90.0f, 0.0f, false);
	}
	else if (PresetName == TEXT("side_r"))
	{
		OwnerSubsystem->SetTargetCameraOrbit(-90.0f, 0.0f, false);
	}
	else if (PresetName == TEXT("back"))
	{
		OwnerSubsystem->SetTargetCameraOrbit(180.0f, 0.0f, false);
	}
	else if (PresetName == TEXT("top"))
	{
		OwnerSubsystem->SetTargetCameraOrbit(OwnerSubsystem->GetCameraRelYawDeg(), 58.0f, false);
	}
	else if (PresetName == TEXT("bottom"))
	{
		OwnerSubsystem->SetTargetCameraOrbit(OwnerSubsystem->GetCameraRelYawDeg(), -30.0f, false);
	}

	OwnerSubsystem->SetCurrentCameraPreset(PresetName);
	return GetStudioStatusJson();
}

FString UMurimLobbyUIBridge::SetCameraOrbit(float YawDeg, float PitchDeg)
{
	if (!OwnerSubsystem)
	{
		return TEXT("{\"ok\":false}");
	}
	OwnerSubsystem->SetTargetCameraOrbit(YawDeg, PitchDeg, false);
	return GetStudioStatusJson();
}

FString UMurimLobbyUIBridge::OrbitCameraDelta(float DeltaYawDeg, float DeltaPitchDeg)
{
	if (!OwnerSubsystem)
	{
		return TEXT("{\"ok\":false}");
	}
	OwnerSubsystem->AddCameraOrbitDelta(DeltaYawDeg, DeltaPitchDeg);
	return TEXT("{\"ok\":true}");
}

FString UMurimLobbyUIBridge::ResetCameraPan()
{
	if (!OwnerSubsystem)
	{
		return TEXT("{\"ok\":false}");
	}
	OwnerSubsystem->ResetCameraPanTarget();
	return GetStudioStatusJson();
}

FString UMurimLobbyUIBridge::SetLightingPreset(const FString& PresetName)
{
	if (!OwnerSubsystem)
	{
		return TEXT("{\"ok\":false}");
	}
	OwnerSubsystem->ApplyLightingPreset(PresetName);
	return GetStudioStatusJson();
}

FString UMurimLobbyUIBridge::RunQuick3DAudit(bool bDrawMarkers)
{
	TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
	USkeletalMeshComponent* Body = OwnerSubsystem ? OwnerSubsystem->ResolveBodyMeshComponent() : nullptr;
	if (!Body)
	{
		Out->SetBoolField(TEXT("ok"), false);
		Out->SetStringField(TEXT("error"), TEXT("Body SkeletalMeshComponent not found"));
		return MurimWebUIInternal::SerializeJsonObject(Out);
	}

	const FMurimClothing3DAuditReport R = UMurimClothingAuditLibrary::AuditLiveSkeletalMesh3D(
		Body, 3.0f, 8, bDrawMarkers, 8.0f, TEXT(""));

	Out->SetBoolField(TEXT("ok"), true);
	Out->SetBoolField(TEXT("overallPassed"), R.bOverallPassed);
	Out->SetBoolField(TEXT("penetrationPassed"), R.bPenetrationPassed);
	Out->SetBoolField(TEXT("capsulePassed"), R.bCapsuleCoveragePassed);
	Out->SetBoolField(TEXT("topoPassed"), R.bTopologyAndStretchPassed);
	Out->SetBoolField(TEXT("clothActive"), R.bClothSimActive);
	Out->SetNumberField(TEXT("staticSpikes"), R.StaticSpikeCount);
	Out->SetNumberField(TEXT("stretchEdges"), R.PoseStretchEdgeCount);
	Out->SetNumberField(TEXT("maxStretch"), R.MaxPoseStretchRatio);

	TArray<TSharedPtr<FJsonValue>> PenArr;
	for (const FMurimPenetrationPairReport& P : R.PenetrationPairs)
	{
		if (P.SeverePenetratingVerts > 0 || !P.bPassed)
		{
			TSharedRef<FJsonObject> PObj = MakeShared<FJsonObject>();
			PObj->SetStringField(TEXT("pair"), P.PairName);
			PObj->SetNumberField(TEXT("severe"), P.SeverePenetratingVerts);
			PObj->SetNumberField(TEXT("maxMm"), P.MaxDepthMm);
			PObj->SetStringField(TEXT("bone"), P.WorstBoneName);
			PObj->SetBoolField(TEXT("passed"), P.bPassed);
			PenArr.Add(MakeShared<FJsonValueObject>(PObj));
		}
	}
	Out->SetArrayField(TEXT("penetrations"), PenArr);

	TArray<TSharedPtr<FJsonValue>> CapArr;
	for (const FMurimCapsuleCoverageRegionReport& C : R.CapsuleRegions)
	{
		TSharedRef<FJsonObject> CObj = MakeShared<FJsonObject>();
		CObj->SetStringField(TEXT("region"), C.RegionName);
		CObj->SetNumberField(TEXT("pctOut"), C.PctOutside);
		CObj->SetNumberField(TEXT("maxMm"), C.MaxProtrusionMm);
		CObj->SetBoolField(TEXT("passed"), C.bPassed);
		CapArr.Add(MakeShared<FJsonValueObject>(CObj));
	}
	Out->SetArrayField(TEXT("capsules"), CapArr);

	return MurimWebUIInternal::SerializeJsonObject(Out);
}

FString UMurimLobbyUIBridge::ClearAuditMarkers()
{
	if (OwnerSubsystem)
	{
		UMurimClothingAuditLibrary::ClearAuditDebugMarkers(OwnerSubsystem->GetWorld());
	}
	return TEXT("{\"ok\":true}");
}

void UMurimLobbyUIBridge::SetLeftPanelCollapsed(bool bCollapsed)
{
	if (OwnerSubsystem)
	{
		OwnerSubsystem->SetLeftPanelCollapsed(bCollapsed);
	}
}

void UMurimLobbyUIBridge::SetRightPanelCollapsed(bool bCollapsed)
{
	if (OwnerSubsystem)
	{
		OwnerSubsystem->SetRightPanelCollapsed(bCollapsed);
	}
}

void UMurimLobbyUIBridge::ReloadWebUI()
{
	if (OwnerSubsystem)
	{
		OwnerSubsystem->ReloadBrowsers();
	}
}

void UMurimLobbyUIBridge::ConfirmCharacter()
{
	if (!OwnerSubsystem)
	{
		return;
	}
	// Toggle clean preview mode (collapses both panels cleanly for full character inspection)
	const bool bTargetCollapse = !(OwnerSubsystem->IsLeftCollapsed() && OwnerSubsystem->IsRightCollapsed());
	OwnerSubsystem->SetLeftPanelCollapsed(bTargetCollapse);
	OwnerSubsystem->SetRightPanelCollapsed(bTargetCollapse);
	OwnerSubsystem->BroadcastJsEvent(FString::Printf(
		TEXT("window.onMurimCollapseSync && window.onMurimCollapseSync(%s, %s);"),
		bTargetCollapse ? TEXT("true") : TEXT("false"),
		bTargetCollapse ? TEXT("true") : TEXT("false")));
}

// ============================================================================
// UMurimLobbyWebUISubsystem
// ============================================================================
