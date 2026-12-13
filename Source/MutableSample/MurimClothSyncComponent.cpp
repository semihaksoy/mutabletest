// Copyright Epic Games, Inc. All Rights Reserved.

#include "MurimClothSyncComponent.h"
#include "MurimMutableTestLibrary.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "MuCO/CustomizableObjectInstance.h"
#include "MuCO/CustomizableSkeletalComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogMurimClothSync, Log, All);

namespace
{
	// P2.3 Staggered Multi-NPC Cloth Sync Frame Budget:
	// Prevents simultaneous 3-5 NPC spawns from invoking multiple FlushRenderingCommands() on the same frame!
	static TAutoConsoleVariable<int32> CVarMurimClothMaxSyncsPerFrame(
		TEXT("murim.ClothMaxSyncsPerFrame"),
		1,
		TEXT("Max simultaneous NPC SyncClothToReshapedMutableMesh calls per GameThread frame (1 = smooth staggered default, 0 = unlimited)."),
		ECVF_Default);

	static uint64 GLastClothSyncFrameNumber = MAX_uint64;
	static int32 GClothSyncsThisFrame = 0;

	static bool TryConsumeFrameSyncSlot(bool bForce)
	{
		if (bForce)
		{
			return true;
		}
		const int32 MaxPerFrame = CVarMurimClothMaxSyncsPerFrame.GetValueOnGameThread();
		if (MaxPerFrame <= 0)
		{
			return true;
		}
		if (GLastClothSyncFrameNumber != GFrameCounter)
		{
			GLastClothSyncFrameNumber = GFrameCounter;
			GClothSyncsThisFrame = 0;
		}
		if (GClothSyncsThisFrame >= MaxPerFrame)
		{
			return false;
		}
		++GClothSyncsThisFrame;
		return true;
	}
}

UMurimClothSyncComponent::UMurimClothSyncComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

void UMurimClothSyncComponent::BeginPlay()
{
	Super::BeginPlay();
	ResolveAndBindComponents();
	SyncIfNeeded(false);
}

void UMurimClothSyncComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UCustomizableObjectInstance* COI = BoundInstance.Get())
	{
		COI->UpdatedDelegate.RemoveDynamic(this, &UMurimClothSyncComponent::HandleMutableInstanceUpdated);
	}
	BoundInstance.Reset();
	Super::EndPlay(EndPlayReason);
}

void UMurimClothSyncComponent::ResolveAndBindComponents()
{
	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}

	if (!CachedBodyComp.IsValid())
	{
		TArray<USkeletalMeshComponent*> SkelComps;
		Owner->GetComponents<USkeletalMeshComponent>(SkelComps);
		USkeletalMeshComponent* Fallback = nullptr;
		for (USkeletalMeshComponent* C : SkelComps)
		{
			if (!C) { continue; }
			if (!Fallback) { Fallback = C; }
			if (!BodyComponentName.IsNone() && C->GetFName() == BodyComponentName)
			{
				CachedBodyComp = C;
				break;
			}
		}
		if (!CachedBodyComp.IsValid() && Fallback)
		{
			CachedBodyComp = Fallback;
		}
	}

	if (!CachedMutComp.IsValid())
	{
		TArray<UCustomizableSkeletalComponent*> MutComps;
		Owner->GetComponents<UCustomizableSkeletalComponent>(MutComps);
		UCustomizableSkeletalComponent* Fallback = nullptr;
		for (UCustomizableSkeletalComponent* MC : MutComps)
		{
			if (!MC) { continue; }
			if (!Fallback) { Fallback = MC; }
			if (!MutableComponentName.IsNone() && MC->GetFName() == MutableComponentName)
			{
				CachedMutComp = MC;
				break;
			}
		}
		if (!CachedMutComp.IsValid() && Fallback)
		{
			CachedMutComp = Fallback;
		}
	}

	UCustomizableSkeletalComponent* MutComp = CachedMutComp.Get();
	UCustomizableObjectInstance* LiveCOI = MutComp ? MutComp->GetCustomizableObjectInstance() : nullptr;
	if (LiveCOI && BoundInstance.Get() != LiveCOI)
	{
		if (UCustomizableObjectInstance* OldCOI = BoundInstance.Get())
		{
			OldCOI->UpdatedDelegate.RemoveDynamic(this, &UMurimClothSyncComponent::HandleMutableInstanceUpdated);
		}
		LiveCOI->UpdatedDelegate.AddUniqueDynamic(this, &UMurimClothSyncComponent::HandleMutableInstanceUpdated);
		BoundInstance = LiveCOI;
		UE_LOG(LogMurimClothSync, Display, TEXT("Bound MurimClothSyncComponent on '%s' -> COI '%s' (Body='%s')."),
			*Owner->GetName(), *LiveCOI->GetName(), CachedBodyComp.IsValid() ? *CachedBodyComp->GetName() : TEXT("None"));
	}
}

void UMurimClothSyncComponent::HandleMutableInstanceUpdated(UCustomizableObjectInstance* Instance)
{
	SyncIfNeeded(false);
}

bool UMurimClothSyncComponent::SyncIfNeeded(bool bForce)
{
	ResolveAndBindComponents();
	USkeletalMeshComponent* BodyComp = CachedBodyComp.Get();
	if (!BodyComp)
	{
		return false;
	}
	USkeletalMesh* CurMesh = BodyComp->GetSkeletalMeshAsset();
	if (!CurMesh || CurMesh->GetMeshClothingAssets().IsEmpty())
	{
		return false;
	}

	int32 ProxyMode = 1;
	int32 ColliderMode = 0;
	int32 PresetMode = -1;
	int32 GarmentMode = -1;
	int32 SelfColMode = -1;
	int32 WindScaleInt = 100;
	if (IConsoleVariable* CVarProxy = IConsoleManager::Get().FindConsoleVariable(TEXT("murim.ClothUseProxySimMesh")))
	{
		ProxyMode = CVarProxy->GetInt();
	}
	if (IConsoleVariable* CVarCol = IConsoleManager::Get().FindConsoleVariable(TEXT("murim.ClothUseSkinnedMeshCollider")))
	{
		ColliderMode = CVarCol->GetInt();
	}
	if (IConsoleVariable* CVarPreset = IConsoleManager::Get().FindConsoleVariable(TEXT("murim.ClothFabricPreset")))
	{
		PresetMode = CVarPreset->GetInt();
	}
	if (IConsoleVariable* CVarGarment = IConsoleManager::Get().FindConsoleVariable(TEXT("murim.ClothGarmentType")))
	{
		GarmentMode = CVarGarment->GetInt();
	}
	if (IConsoleVariable* CVarSC = IConsoleManager::Get().FindConsoleVariable(TEXT("murim.ClothSelfCollision")))
	{
		SelfColMode = CVarSC->GetInt();
	}
	if (IConsoleVariable* CVarWind = IConsoleManager::Get().FindConsoleVariable(TEXT("murim.ClothWindScale")))
	{
		WindScaleInt = FMath::RoundToInt(CVarWind->GetFloat() * 100.0f);
	}
	uint32 ConfigHash = HashCombine(GetTypeHash(ProxyMode), GetTypeHash(ColliderMode));
	ConfigHash = HashCombine(ConfigHash, GetTypeHash(PresetMode));
	ConfigHash = HashCombine(ConfigHash, GetTypeHash(GarmentMode));
	ConfigHash = HashCombine(ConfigHash, GetTypeHash(SelfColMode));
	ConfigHash = HashCombine(ConfigHash, GetTypeHash(WindScaleInt));

	if (!bForce
		&& LastSyncedMesh.Get() == CurMesh
		&& LastSyncedProxyMode == ProxyMode
		&& LastSyncedColliderMode == ColliderMode
		&& LastSyncedConfigHash == ConfigHash)
	{
		bPendingDeferredSync = false;
		return false;
	}

	if (!TryConsumeFrameSyncSlot(bForce))
	{
		bPendingDeferredSync = true;
		return false;
	}

	const double StartSec = FPlatformTime::Seconds();
	const bool bSynced = UMurimMutableTestLibrary::SyncClothToReshapedMutableMesh(BodyComp);
	const float ElapsedMs = (float)((FPlatformTime::Seconds() - StartSec) * 1000.0);
	if (bSynced)
	{
		BodyComp->ForceClothNextUpdateTeleportAndReset();
		LastSyncedMesh = CurMesh;
		LastSyncedProxyMode = ProxyMode;
		LastSyncedColliderMode = ColliderMode;
		LastSyncedConfigHash = ConfigHash;
		LastSyncDurationMs = ElapsedMs;
		bPendingDeferredSync = false;
		++SyncCount;
		return true;
	}
	bPendingDeferredSync = false;
	return false;
}

void UMurimClothSyncComponent::SetMountedMotionMode(bool bMounted)
{
	bIsMountedMode = bMounted;
	if (USkeletalMeshComponent* BodyComp = CachedBodyComp.Get())
	{
		// Raise teleport threshold during fast horseback gallop so 700-1000 cm/s travel never triggers snap-reset,
		// while preserving strict 150 cm guard on foot.
		BodyComp->SetTeleportDistanceThreshold(bMounted ? 320.0f : 150.0f);
		BodyComp->SetTeleportRotationThreshold(bMounted ? 90.0f : 60.0f);
	}
}

void UMurimClothSyncComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// Re-bind cleanly if Mutable COI was assigned post-BeginPlay (e.g., spawned NPC or Lobby switch)
	if (!BoundInstance.IsValid() || !CachedBodyComp.IsValid())
	{
		ResolveAndBindComponents();
	}

	USkeletalMeshComponent* BodyComp = CachedBodyComp.Get();
	if (!BodyComp)
	{
		return;
	}

	// Ensure newly generated transient mesh (or deferred staggered frame slot) gets synced cleanly
	USkeletalMesh* CurMesh = BodyComp->GetSkeletalMeshAsset();
	if (CurMesh && (bPendingDeferredSync || LastSyncedMesh.Get() != CurMesh) && !CurMesh->GetMeshClothingAssets().IsEmpty())
	{
		SyncIfNeeded(false);
	}

	// 0. Ragdoll / Death physics-transition guard & high-speed mounted gallop auto-adaptation
	const bool bIsSimPhys = BodyComp->IsSimulatingPhysics();
	if (bIsSimPhys != bWasSimulatingPhysics)
	{
		// Single clean cloth reset on ragdoll entry/exit prevents impulse blowup on sudden pelvis/limb acceleration
		BodyComp->ForceClothNextUpdateTeleportAndReset();
		bWasSimulatingPhysics = bIsSimPhys;
	}
	if (AActor* Owner = GetOwner())
	{
		const FVector CurLoc = Owner->GetActorLocation();
		if (bHasPrevActorLocation && DeltaTime > 1e-4f)
		{
			const float SpeedCmPerSec = FVector::Dist(CurLoc, PrevActorLocation) / DeltaTime;
			const bool bHighSpeed = (SpeedCmPerSec > 500.0f && SpeedCmPerSec < 2500.0f);
			if (bHighSpeed && !bIsMountedMode)
			{
				BodyComp->SetTeleportDistanceThreshold(320.0f);
			}
			else if (!bHighSpeed && !bIsMountedMode && BodyComp->GetTeleportDistanceThreshold() > 160.0f)
			{
				BodyComp->SetTeleportDistanceThreshold(150.0f);
			}
		}
		PrevActorLocation = CurLoc;
		bHasPrevActorLocation = true;
	}

	// 1. Proactive Pre-Wrap Cloth Reset for looping single-node animations (zero Lobby UI dependency!)
	if (bEnableProactiveLoopReset && BodyComp->GetAnimationMode() == EAnimationMode::AnimationSingleNode)
	{
		if (UAnimSingleNodeInstance* SingleNode = BodyComp->GetSingleNodeInstance())
		{
			if (SingleNode->IsPlaying() && SingleNode->IsLooping())
			{
				const float PlayLen = SingleNode->GetLength();
				const float CurPos = SingleNode->GetCurrentTime();
				if (PlayLen > 0.25f)
				{
					if (CurPos >= PlayLen - LoopPreWrapMarginSec)
					{
						if (!bPreWrapResetArmed)
						{
							BodyComp->ForceClothNextUpdateTeleportAndReset();
							bPreWrapResetArmed = true;
						}
					}
					else if (PrevAnimPosSec > 0.0f && CurPos < PrevAnimPosSec - 0.15f)
					{
						BodyComp->ForceClothNextUpdateTeleportAndReset();
						bPreWrapResetArmed = false;
					}
					else if (CurPos < PlayLen - LoopPreWrapMarginSec * 2.0f)
					{
						bPreWrapResetArmed = false;
					}
					PrevAnimPosSec = CurPos;
				}
			}
		}
	}

	// 2. Distance / LOD1+ Automatic NPC Chaos Cloth Culling (0.00 ms CPU for distant characters)
	if (bEnableDistanceClothLOD)
	{
		DistanceCheckAccumSec += DeltaTime;
		if (DistanceCheckAccumSec >= 0.15f)
		{
			DistanceCheckAccumSec = 0.0f;
			bool bShouldDisable = false;
			if (bDisableClothOnHigherLODs)
			{
				const int32 ForcedLod = BodyComp->GetForcedLOD(); // 0=auto, 1=LOD0, 2=LOD1...
				const int32 EffectiveLod = (ForcedLod > 0) ? (ForcedLod - 1) : BodyComp->GetPredictedLODLevel();
				if (EffectiveLod >= 1)
				{
					bShouldDisable = true;
				}
			}
			if (!bShouldDisable && ClothDisableDistanceCm > 0.0f)
			{
				if (UWorld* W = GetWorld())
				{
					if (APlayerController* PC = UGameplayStatics::GetPlayerController(W, 0))
					{
						if (PC->PlayerCameraManager)
						{
							const float DistSq = FVector::DistSquared(
								PC->PlayerCameraManager->GetCameraLocation(),
								BodyComp->GetComponentLocation());
							if (DistSq > ClothDisableDistanceCm * ClothDisableDistanceCm)
							{
								bShouldDisable = true;
							}
						}
					}
				}
			}

			if (BodyComp->bDisableClothSimulation != bShouldDisable)
			{
				BodyComp->bDisableClothSimulation = bShouldDisable;
				if (!bShouldDisable)
				{
					BodyComp->ForceClothNextUpdateTeleportAndReset();
				}
			}
		}
	}
}
