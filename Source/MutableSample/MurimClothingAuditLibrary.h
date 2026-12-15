// Copyright MurimSim. Native UE 5.9 C++ 3D Clothing, Chaos Cloth & Capsule QA Auditor.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "MurimClothingAuditTypes.h"
#include "MurimGroomAuditTypes.h"
#include "MurimClothingAuditLibrary.generated.h"

class UAnimSequenceBase;
class UCustomizableObject;
class USkeletalMeshComponent;

UCLASS()
class MUTABLESAMPLE_API UMurimClothingAuditLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Performs a full 360-degree camera-independent 3D geometric audit directly on a live USkeletalMeshComponent:
	 *  1. Evaluates exact component-space skinned vertices for all body & garment sections (including Mutable morphs).
	 *  2. Evaluates exact live Chaos Cloth simulation vertices via GetCurrentClothingData_AnyThread() + ClothMappingDataLODs.
	 *  3. Runs bone-centerline-to-surface segment-vs-triangle piercing tests (zero false positives on open slits!)
	 *     across BodySkin->ClothSkirt, Pants->ClothSkirt, BodySkin->Pants, BodySkin->TorsoRigid, BodySkin->Boots,
	 *     BodySkin->Gloves, and Pants->Boots.
	 *  4. Evaluates live Cloth PhysicsAsset collision capsules (+ CollisionThickness) against bare legs & pants.
	 *  5. Checks static MeshReshape needle spikes and live pose/cloth edge stretching.
	 *  6. Optionally draws 3D debug spheres/lines at exact detected clipping points in PIE.
	 */
	UFUNCTION(BlueprintCallable, Category = "MurimQA")
	static FMurimClothing3DAuditReport AuditLiveSkeletalMesh3D(
		USkeletalMeshComponent* SkelComp,
		float PenetrationFailDepthMm = 3.0f,
		int32 PenetrationFailVertCount = 8,
		bool bDrawDebugMarkers = false,
		float DebugDurationSec = 6.0f,
		const FString& OptionalSaveJsonPath = TEXT(""),
		EMurimAnimationTier AnimTier = EMurimAnimationTier::Tier1_Core);

	UFUNCTION(BlueprintCallable, Category = "MurimQA")
	static void ClearAuditDebugMarkers(UObject* WorldContextObject);

	/** Start a multi-frame time-series flicker, bounce-loop & waist-seam sampling window on live Chaos Cloth. */
	UFUNCTION(BlueprintCallable, Category = "MurimQA")
	static bool BeginClothFlickerSampling(USkeletalMeshComponent* SkelComp);

	/** Append one live frame of component-space simulated cloth vertices to the active sampling window. */
	UFUNCTION(BlueprintCallable, Category = "MurimQA")
	static int32 SampleClothFlickerFrame(USkeletalMeshComponent* SkelComp);

	/** Analyze all sampled frames for sign-flip jitter, non-decaying bounce loops, seam drift & teleport stretch. */
	UFUNCTION(BlueprintCallable, Category = "MurimQA")
	static FMurimClothFlickerReport FinishClothFlickerSampling(
		bool bExpectSettled = true,
		float MaxAllowedSettledP95SpeedCmPerSec = 22.0f,
		float MaxAllowedSignFlipPct = 6.0f,
		float MaxAllowedSkirtExtensionCm = 125.0f,
		const FString& OptionalSaveJsonPath = TEXT(""));

	/** Audit LOD0..LODn structure, morph target LOD presence, TwoSided cloth material, shadows & bounds scale. */
	UFUNCTION(BlueprintCallable, Category = "MurimQA")
	static FMurimLodMaterialParityReport AuditLodAndMaterialParity(
		USkeletalMeshComponent* SkelComp,
		const FString& OptionalSaveJsonPath = TEXT(""));

	/** CollectGarbage + return live transient object counts (PhysicsAsset / ClothingAsset / SkeletalMesh) for churn leak checks. */
	UFUNCTION(BlueprintCallable, Category = "MurimQA")
	static FString CollectClothObjectCountSnapshotJson(bool bForceGC = true);

	/** Drive smooth per-engine-tick world-space locomotion & yaw rotation on an actor for DurationSec (no RPC jackhammer!). */
	UFUNCTION(BlueprintCallable, Category = "MurimQA")
	static bool StartSmoothWorldMotionTest(
		AActor* TargetActor,
		FVector VelocityCmPerSec,
		float YawRateDegPerSec,
		float DurationSec);

	/** Spawn ExtraCount temporary clothed SkeletalMeshActors in the live PIE world for crowd Cloth LOD CPU testing. */
	UFUNCTION(BlueprintCallable, Category = "MurimQA")
	static int32 SpawnTemporaryClothCrowd(
		USkeletalMeshComponent* TemplateComp,
		int32 ExtraCount,
		bool bDisableDistantCloth,
		UAnimSequenceBase* WalkAnim);

	/** Destroy all temporary crowd actors spawned by SpawnTemporaryClothCrowd. */
	UFUNCTION(BlueprintCallable, Category = "MurimQA")
	static int32 DestroyTemporaryClothCrowd(UObject* WorldContextObject);

	/**
	 * Start per-engine-tick physical cloth recovery recording (FPS-independent Chaos sim time).
	 * Call immediately when transitioning from a flared pose (e.g. Ground GetUp) to standing WITHOUT cloth reset!
	 */
	UFUNCTION(BlueprintCallable, Category = "MurimQA")
	static bool StartClothRecoverySampling(USkeletalMeshComponent* SkelComp, float TargetSimSec = 1.25f);

	/** Returns true once StartClothRecoverySampling has accumulated TargetSimSec of simulated Chaos Cloth time. */
	UFUNCTION(BlueprintCallable, Category = "MurimQA")
	static bool IsClothRecoverySamplingComplete();

	/** Stop recovery sampling and evaluate natural fall speed, recovery time, stuck-flap flare & post-landing stability. */
	UFUNCTION(BlueprintCallable, Category = "MurimQA")
	static FMurimClothRecoveryReport FinishClothRecoverySampling(
		float MinPeakFallSpeedCmPerSec = 45.0f,
		float MaxRecover85PctSimSec = 0.90f,
		float MaxFinalFlareP95Cm = 4.5f,
		float MaxAllowedSignFlipPct = 8.0f,
		const FString& OptionalSaveJsonPath = TEXT(""));

	/**
	 * Returns JSON diagnostics for the active LOD0 cloth asset on SkelComp:
	 * ChaosClothConfig preset params (density, bending, drag, lift, self_collision),
	 * PhysicsAsset capsule count + bone list, and live simulated cloth vertex centroid/bounds/NaN count.
	 */
	UFUNCTION(BlueprintCallable, Category = "MurimQA")
	static FString GetActiveClothDiagnosticsJson(USkeletalMeshComponent* SkelComp);

	/**
	 * Spawns/updates a real AWindDirectionalSource in the active PIE/Game world for open-world wind cloth QA.
	 * Pass Strength <= 0.0f to destroy the temporary wind source cleanly.
	 */
	UFUNCTION(BlueprintCallable, Category = "MurimQA")
	static bool SetTemporaryWindSource(
		UObject* WorldContextObject,
		FRotator WindDirection = FRotator(0.0f, 0.0f, 0.0f),
		float Strength = 3.0f,
		float Speed = 2.5f);

	/**
	 * P2.1 / P2.3 QA Helper: Spawns a real independent Mutable NPC actor (ASkeletalMeshActor + UCustomizableSkeletalComponent
	 * + UMurimClothSyncComponent) with its own UCustomizableObjectInstance, custom PhysiqueFat/Muscle & Dye color.
	 */
	UFUNCTION(BlueprintCallable, Category = "MurimQA")
	static AActor* SpawnMutableTestNpc(
		UObject* WorldContextObject,
		UCustomizableObject* CustomizableObject,
		FVector Location,
		FRotator Rotation,
		float PhysiqueFat = 0.5f,
		float PhysiqueMuscle = 0.0f,
		FLinearColor DyePrimary = FLinearColor(1.0f, 1.0f, 1.0f, 1.0f),
		float DyeStrength = 0.0f,
		UAnimSequenceBase* OptionalAnim = nullptr);

	/** Destroys all temporary Mutable NPC actors spawned by SpawnMutableTestNpc. */
	UFUNCTION(BlueprintCallable, Category = "MurimQA")
	static int32 DestroyMutableTestNpcs(UObject* WorldContextObject);

	/**
	 * P2.2 QA Helper: Measures exact 3D component-space neck seam gap (mm) between HeadSkin and BodySkin
	 * boundary rings around neck_01 (under any active Face Morph + HeadTurn animation).
	 */
	UFUNCTION(BlueprintCallable, Category = "MurimQA")
	static FString MeasureNeckSeamGapMmJson(USkeletalMeshComponent* SkelComp);

	/** P2.3 QA Helper: Starts per-frame GameThread delta-time profiling for multi-NPC spawn hitch measurement. */
	UFUNCTION(BlueprintCallable, Category = "MurimQA")
	static bool StartFrameHitchProfiler();

	/** P2.3 QA Helper: Stops frame hitch profiler and returns JSON (frames, mean_ms, p95_ms, max_frame_ms, hitch_gt33ms, hitch_gt50ms). */
	UFUNCTION(BlueprintCallable, Category = "MurimQA")
	static FString StopFrameHitchProfilerJson();

	/**
	 * Native 3D Groom Fit Auditor (Hair, Beard, Mustache, Eyebrows vs live morphed HeadSkin).
	 * Dual-ray surface-normal piercing detects exposed scalp/face poke-through with zero false positives on
	 * naturally bald regions, ears, or normal root embed, plus root distance percentiles for floating grooms.
	 */
	UFUNCTION(BlueprintCallable, Category = "MurimQA")
	static FMurimGroomFitAuditReport AuditLiveGroomFit3D(
		USkeletalMeshComponent* SkelComp,
		float PokeFailDepthMm = 3.0f,
		int32 PokeFailVertCount = 12,
		float FloatFailP10Mm = 5.5f,
		bool bDrawDebugMarkers = false,
		float DebugDurationSec = 6.0f);
};
