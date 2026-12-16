// Copyright Epic Games, Inc. All Rights Reserved.

#include "MurimClothSyncComponent.h"
#include "MurimMutableTestLibrary.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSequenceBase.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/Skeleton.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "MuCO/CustomizableObjectInstance.h"
#include "MuCO/CustomizableSkeletalComponent.h"
#include "UObject/ObjectKey.h"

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

	static UClass* ResolveHairKawaiiPostProcessClass()
	{
		static TWeakObjectPtr<UClass> CachedClass;
		if (CachedClass.IsValid())
		{
			return CachedClass.Get();
		}
		UClass* Loaded = StaticLoadClass(
			UAnimInstance::StaticClass(),
			nullptr,
			TEXT("/Game/MurimSim/Characters/Base/ABP_MurimHair_KawaiiPostProcess.ABP_MurimHair_KawaiiPostProcess_C"));
		if (Loaded)
		{
			CachedClass = Loaded;
		}
		return Loaded;
	}

	static void EnsureHairKawaiiPostProcess(USkeletalMeshComponent* BodyComp, USkeletalMesh* CurMesh)
	{
		if (!BodyComp || !CurMesh)
		{
			return;
		}
		const FReferenceSkeleton& RefSkel = CurMesh->GetRefSkeleton();
		const bool bHasHairPhysicsBones =
			RefSkel.FindBoneIndex(FName(TEXT("hair_tail_01")))   != INDEX_NONE ||
			RefSkel.FindBoneIndex(FName(TEXT("hair_back_l_01"))) != INDEX_NONE ||
			RefSkel.FindBoneIndex(FName(TEXT("hair_back_r_01"))) != INDEX_NONE ||
			RefSkel.FindBoneIndex(FName(TEXT("hair_bang_l_01"))) != INDEX_NONE ||
			RefSkel.FindBoneIndex(FName(TEXT("hair_bang_r_01"))) != INDEX_NONE ||
			RefSkel.FindBoneIndex(FName(TEXT("hair_beard_01")))  != INDEX_NONE;

		if (!bHasHairPhysicsBones)
		{
			return;
		}

		UClass* KawaiiClass = ResolveHairKawaiiPostProcessClass();
		if (!KawaiiClass)
		{
			return;
		}

		if (CurMesh->GetPostProcessAnimBlueprint() != KawaiiClass)
		{
			CurMesh->SetPostProcessAnimBlueprint(KawaiiClass);
		}

		UAnimInstance* CurPP = BodyComp->GetPostProcessInstance();
		if (!CurPP || CurPP->GetClass() != KawaiiClass)
		{
			BodyComp->SetDisablePostProcessBlueprint(false);
			BodyComp->SetOverridePostProcessAnimBP(KawaiiClass);
		}
	}

	static bool IsAnimLoopDiscontinuous(const UAnimSequenceBase* AnimAsset)
	{
		if (!AnimAsset)
		{
			return false;
		}
		static TMap<FObjectKey, bool> GLoopSeamCache;
		const FObjectKey Key(AnimAsset);
		if (const bool* Cached = GLoopSeamCache.Find(Key))
		{
			return *Cached;
		}

		bool bDiscontinuous = false;
		if (const UAnimSequence* Seq = Cast<UAnimSequence>(AnimAsset))
		{
			const USkeleton* Skel = Seq->GetSkeleton();
			const double PlayLen = static_cast<double>(Seq->GetPlayLength());
			if (Skel && PlayLen > 0.25)
			{
				const FReferenceSkeleton& RefSkel = Skel->GetReferenceSkeleton();
				const FAnimExtractContext CtxStart(0.0, false);
				const FAnimExtractContext CtxEnd(PlayLen, false);

				// In-place locomotion loops (Walk/Run/Sprint/CrouchWalk) often author root travel
				// with bForceRootLock=true so root stays locked at origin during playback.
				const bool bCheckRoot = (!Seq->bForceRootLock && !Seq->bEnableRootMotion);
				static const FName ProbeBones[] = {
					FName(TEXT("root")),
					FName(TEXT("pelvis")),
					FName(TEXT("thigh_l")),
					FName(TEXT("thigh_r")),
					FName(TEXT("calf_l")),
					FName(TEXT("calf_r")),
					FName(TEXT("spine_02")),
				};

				for (int32 i = 0; i < UE_ARRAY_COUNT(ProbeBones); ++i)
				{
					if (i == 0 && !bCheckRoot)
					{
						continue;
					}
					const int32 SkelBoneIdx = RefSkel.FindBoneIndex(ProbeBones[i]);
					if (SkelBoneIdx == INDEX_NONE)
					{
						continue;
					}
					FTransform T0 = FTransform::Identity;
					FTransform T1 = FTransform::Identity;
					Seq->GetBoneTransform(T0, FSkeletonPoseBoneIndex(SkelBoneIdx), CtxStart, false);
					Seq->GetBoneTransform(T1, FSkeletonPoseBoneIndex(SkelBoneIdx), CtxEnd, false);

					const double PosDeltaCm = FVector::Dist(T0.GetLocation(), T1.GetLocation());
					const double RotDeltaDeg = FMath::RadiansToDegrees(T0.GetRotation().AngularDistance(T1.GetRotation()));
					if (PosDeltaCm > 5.0 || RotDeltaDeg > 15.0)
					{
						bDiscontinuous = true;
						break;
					}
				}
			}
		}

		GLoopSeamCache.Add(Key, bDiscontinuous);
		UE_LOG(LogMurimClothSync, Display, TEXT("Anim loop seam check '%s': %s"),
			*AnimAsset->GetName(),
			bDiscontinuous ? TEXT("DISCONTINUOUS (reset on wrap)") : TEXT("SEAMLESS (continuous cloth, no wrap reset)"));
		return bDiscontinuous;
	}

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
	if (!CurMesh)
	{
		return false;
	}

	// Mutable creates transient SkeletalMeshes that do not inherit ReferenceSkeletalMesh->PostProcessAnimBlueprint.
	// Re-bind KawaiiPhysics hair/beard PostProcessAnimBP automatically on every Mutable update (even when shirtless!).
	EnsureHairKawaiiPostProcess(BodyComp, CurMesh);

	if (CurMesh->GetMeshClothingAssets().IsEmpty())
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
	if (CurMesh && !BodyComp->GetPostProcessInstance())
	{
		EnsureHairKawaiiPostProcess(BodyComp, CurMesh);
	}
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

	// 1. Proactive Pre-Wrap Cloth Reset ONLY for genuinely discontinuous looping single-node animations.
	// Seamless loops (StandIdle, Walk, Run, Sprint, CrouchWalk, SitBench, etc.) have ~0 cm / ~0 deg
	// start-to-end pose delta and MUST NOT call ForceClothNextUpdateTeleportAndReset() on loop wrap
	// (resetting mid-stride snaps the skirt into the leg capsules and launches it upward!).
	if (bEnableProactiveLoopReset && BodyComp->GetAnimationMode() == EAnimationMode::AnimationSingleNode)
	{
		if (UAnimSingleNodeInstance* SingleNode = BodyComp->GetSingleNodeInstance())
		{
			const UAnimSequenceBase* CurAnim = Cast<UAnimSequenceBase>(SingleNode->GetCurrentAsset());
			if (SingleNode->IsPlaying() && SingleNode->IsLooping() && IsAnimLoopDiscontinuous(CurAnim))
			{
				const float PlayLen = SingleNode->GetLength();
				const float CurPos = SingleNode->GetCurrentTime();
				const float PlayRate = FMath::Max(0.25f, FMath::Abs(SingleNode->GetPlayRate()));
				const float PreWrapMargin = FMath::Max(LoopPreWrapMarginSec, DeltaTime * 2.0f * PlayRate);
				if (PlayLen > 0.25f)
				{
					if (CurPos >= PlayLen - PreWrapMargin)
					{
						if (!bPreWrapResetArmed)
						{
							// Wrap cleanly to t=0 right now, refresh bones, and perform ONE cloth reset
							// so the cloth never experiences a 1-frame supersonic snap OR a double reset.
							BodyComp->SetPosition(0.0f, false);
							BodyComp->TickAnimation(0.0f, false);
							BodyComp->RefreshBoneTransforms();
							BodyComp->ForceClothNextUpdateTeleportAndReset();
							bPreWrapResetArmed = true;
							PrevAnimPosSec = 0.0f;
						}
					}
					else if (PrevAnimPosSec > 0.0f && CurPos < PrevAnimPosSec - 0.15f)
					{
						if (!bPreWrapResetArmed)
						{
							BodyComp->ForceClothNextUpdateTeleportAndReset();
						}
						bPreWrapResetArmed = false;
						PrevAnimPosSec = CurPos;
					}
					else
					{
						if (CurPos < PlayLen - PreWrapMargin * 2.0f)
						{
							bPreWrapResetArmed = false;
						}
						PrevAnimPosSec = CurPos;
					}
				}
			}
			else
			{
				PrevAnimPosSec = -1.0f;
				bPreWrapResetArmed = false;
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
				if (EffectiveLod > MaxClothLOD)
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
