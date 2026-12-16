// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "MurimClothSyncComponent.generated.h"

class UCustomizableObjectInstance;
class UCustomizableSkeletalComponent;
class USkeletalMesh;
class USkeletalMeshComponent;

/**
 * Runtime gameplay component that automatically binds any Mutable character or NPC to
 * UMurimMutableTestLibrary::SyncClothToReshapedMutableMesh (700v QEM Proxy + 7 tapered
 * capsules + bone-relative AnimDriveDamping weight map) with ZERO dependency on Lobby UI.
 *
 * Also handles:
 *  - Idempotent mesh-pointer dedup (never double-syncs the same Mutable mesh),
 *  - Proactive pre-wrap cloth reset for looping single-node animations,
 *  - Distance / LOD1+ automatic NPC Chaos Cloth culling (0.00 ms at distance).
 */
UCLASS(ClassGroup = (Murim), meta = (BlueprintSpawnableComponent))
class MUTABLESAMPLE_API UMurimClothSyncComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UMurimClothSyncComponent();

	/** Optional explicit component names; if empty, auto-discovers "Body" & "Body_CSK" (or first matching component). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Murim|Cloth")
	FName BodyComponentName = FName(TEXT("Body"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Murim|Cloth")
	FName MutableComponentName = FName(TEXT("Body_CSK"));

	/** Automatically disable cloth simulation when actor is on LOD1+ or farther than ClothDisableDistanceCm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Murim|Cloth")
	bool bEnableDistanceClothLOD = true;

	/** World distance (cm) beyond which Chaos Cloth simulation is paused (0.00 ms CPU). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Murim|Cloth", meta = (ClampMin = "200.0"))
	float ClothDisableDistanceCm = 1800.0f;

	/** Disable Chaos Cloth automatically whenever SkeletalMeshComponent renders coarser than MaxClothLOD. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Murim|Cloth")
	bool bDisableClothOnHigherLODs = true;

	/** Highest LOD index permitted to run Chaos Cloth simulation (0=LOD0 only, 1=LOD0+LOD1 via shared 700v proxy). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Murim|Cloth", meta = (ClampMin = "0", ClampMax = "3"))
	int32 MaxClothLOD = 1;

	/** Proactively reset cloth just before looping single-node animation wrap-around (prevents snap explosions). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Murim|Cloth")
	bool bEnableProactiveLoopReset = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Murim|Cloth", meta = (ClampMin = "0.01", ClampMax = "0.25"))
	float LoopPreWrapMarginSec = 0.045f;

	/** Force an immediate sync if the current mesh/config has not been synced yet. */
	UFUNCTION(BlueprintCallable, Category = "Murim|Cloth")
	bool SyncIfNeeded(bool bForce = false);

	/** Enable/disable high-speed mounted horseback tuning (raises teleport threshold & prevents gallop snap). */
	UFUNCTION(BlueprintCallable, Category = "Murim|Cloth")
	void SetMountedMotionMode(bool bMounted);

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Murim|Cloth")
	bool bIsMountedMode = false;

	/** Number of successful runtime cloth syncs performed by this component (diagnostic / QA). */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Murim|Cloth")
	int32 SyncCount = 0;

	/** Wall-clock GameThread duration (ms) of the last SyncClothToReshapedMutableMesh call on this actor. */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Murim|Cloth")
	float LastSyncDurationMs = 0.0f;

	/** True while waiting for the next frame slot under murim.ClothMaxSyncsPerFrame staggered NPC budget. */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Murim|Cloth")
	bool bPendingDeferredSync = false;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	UFUNCTION()
	void HandleMutableInstanceUpdated(UCustomizableObjectInstance* Instance);

	void ResolveAndBindComponents();

	UPROPERTY(Transient)
	TWeakObjectPtr<USkeletalMeshComponent> CachedBodyComp;

	UPROPERTY(Transient)
	TWeakObjectPtr<UCustomizableSkeletalComponent> CachedMutComp;

	UPROPERTY(Transient)
	TWeakObjectPtr<UCustomizableObjectInstance> BoundInstance;

	UPROPERTY(Transient)
	TWeakObjectPtr<USkeletalMesh> LastSyncedMesh;

	int32 LastSyncedProxyMode = -1;
	int32 LastSyncedColliderMode = -1;
	uint32 LastSyncedConfigHash = 0;
	bool bWasSimulatingPhysics = false;
	FVector PrevActorLocation = FVector::ZeroVector;
	bool bHasPrevActorLocation = false;
	float PrevAnimPosSec = -1.0f;
	bool bPreWrapResetArmed = false;
	float DistanceCheckAccumSec = 0.0f;
};
