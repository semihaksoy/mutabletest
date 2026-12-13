// Copyright Epic Games, Inc. All Rights Reserved.

#include "MurimClothSyncComponent.h"
#include "MurimMutableTestLibrary.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "MuCO/CustomizableObjectInstance.h"
#include "MuCO/CustomizableSkeletalComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogMurimClothSync, Log, All);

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
	if (IConsoleVariable* CVarProxy = IConsoleManager::Get().FindConsoleVariable(TEXT("murim.ClothUseProxySimMesh")))
	{
		ProxyMode = CVarProxy->GetInt();
	}
	if (IConsoleVariable* CVarCol = IConsoleManager::Get().FindConsoleVariable(TEXT("murim.ClothUseSkinnedMeshCollider")))
	{
		ColliderMode = CVarCol->GetInt();
	}

	if (!bForce
		&& LastSyncedMesh.Get() == CurMesh
		&& LastSyncedProxyMode == ProxyMode
		&& LastSyncedColliderMode == ColliderMode)
	{
		return false;
	}

	if (UMurimMutableTestLibrary::SyncClothToReshapedMutableMesh(BodyComp))
	{
		BodyComp->ForceClothNextUpdateTeleportAndReset();
		LastSyncedMesh = CurMesh;
		LastSyncedProxyMode = ProxyMode;
		LastSyncedColliderMode = ColliderMode;
		++SyncCount;
		return true;
	}
	return false;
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

	// Ensure newly generated transient mesh gets synced even if UpdatedDelegate fired before BeginPlay
	USkeletalMesh* CurMesh = BodyComp->GetSkeletalMeshAsset();
	if (CurMesh && LastSyncedMesh.Get() != CurMesh && !CurMesh->GetMeshClothingAssets().IsEmpty())
	{
		SyncIfNeeded(false);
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
