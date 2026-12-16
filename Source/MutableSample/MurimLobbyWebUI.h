// Copyright MurimSim. WebBrowserWidget (HTML/CSS/JS) Character Creator & Refactored Studio Panel.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "UObject/Object.h"
#include "MurimLobbyWebUI.generated.h"

class AActor;
class SBox;
class SWebBrowser;
class SWidget;
class UAnimSequence;
class UCustomizableObjectInstance;
class UCustomizableSkeletalComponent;
class UMurimLobbyWebUISubsystem;
class USkeletalMeshComponent;
class UUserWidget;

/**
 * Animation entry shown in the refactored right-hand Studio panel.
 */
struct FMurimStudioAnimEntry
{
	int32 Index = 0;
	FString Id;
	FString DisplayName;
	FString Category;
	FString AssetPath;
};

/**
 * UObject bridge exposed to JavaScript inside both WebBrowser panels as `window.ue.murim`.
 * Note: UE's WebBrowser JS bridge lowercases all UFUNCTION names automatically.
 */
UCLASS()
class MUTABLESAMPLE_API UMurimLobbyUIBridge : public UObject
{
	GENERATED_BODY()

public:
	void Initialize(UMurimLobbyWebUISubsystem* InOwner);

	// --- Initial State & Synchronization ---

	/** Returns full JSON snapshot of Mutable states, parameters, physique weights, and studio status. */
	UFUNCTION()
	FString GetFullStateJson();

	/** Returns lightweight studio animation/physics telemetry JSON for live timeline scrubbing. */
	UFUNCTION()
	FString GetStudioStatusJson();

	// --- Left Panel: Character Creator & Mutable Parameters ---

	/** Switches active Mutable state tab and updates camera framing socket cleanly. */
	UFUNCTION()
	FString SwitchState(const FString& StateName);

	/**
	 * Infinite wrap-around enum cycler: Delta = +1 or -1 wraps seamlessly from last -> 0 and 0 -> last.
	 * Returns JSON { ok, param, index, count, option }.
	 */
	UFUNCTION()
	FString CycleEnumParam(const FString& ParamName, int32 Delta);

	/** Directly selects an enum option by name. Returns JSON { ok, param, index, count, option }. */
	UFUNCTION()
	FString SetEnumParam(const FString& ParamName, const FString& OptionName);

	/** Sets a float parameter (clamped to UI metadata min/max). Returns JSON with updated physique breakdown if applicable. */
	UFUNCTION()
	FString SetFloatParam(const FString& ParamName, float Value);

	/** Atomically sets 2-stat physique (PhysiqueFat in [0,1] where 0.5=Normal, PhysiqueMuscle in [0,1]). */
	UFUNCTION()
	FString SetPhysique(float PhysiqueFat, float PhysiqueMuscle);

	/** Sets character height via Uniform Actor Scale [0.92 .. 1.08] (keeps Mutable, capsules & Chaos Cloth 100% synced). */
	UFUNCTION()
	FString SetHeightScale(float HeightScale);

	/** Switches live lobby character between Male (`CO_MurimMale_CrimsonTest`) and Female (`CO_MurimFemale_CrimsonTest`). */
	UFUNCTION()
	FString SetGender(const FString& Gender);

	/** Atomically applies 3-channel RGB Outfit Dye preset (sRGB [0..1] channels + Strength) in a single Mutable update. */
	UFUNCTION()
	FString ApplyDyePreset(float Strength, float R1, float G1, float B1, float R2, float G2, float B2, float R3, float G3, float B3);

	/** Sets a color parameter from sRGB [0..1] channels (converted to linear for UE Mutable materials). */
	UFUNCTION()
	FString SetColorParam(const FString& ParamName, float R, float G, float B, float A);

	/** Sets a boolean parameter. */
	UFUNCTION()
	FString SetBoolParam(const FString& ParamName, bool bValue);

	/** Applies a quick outfit combo preset: full, bare_legs, shirtless, undress. */
	UFUNCTION()
	FString ApplyOutfitPreset(const FString& PresetId);

	/** Resets all parameters belonging to StateName back to CO defaults. */
	UFUNCTION()
	FString ResetStateParams(const FString& StateName);

	/** Resets all character customization parameters to defaults. */
	UFUNCTION()
	FString ResetAllParams();

	/** Tastefully randomizes parameters within the current state tab. */
	UFUNCTION()
	FString RandomizeState(const FString& StateName);

	/** Deterministic Paket 3 Regional x Archetype NPC Generator (switches gender if needed, applies atomically, returns full state + lastDna). */
	UFUNCTION()
	FString GenerateRandomNpc(const FString& Region, const FString& Archetype, const FString& GenderChoice, int32 Seed, float Chaos, bool bIncludeOutfit);

	/** Player-Mode 1-click coherent hero randomizer (keeps current gender & attire, generates a fresh playable hero). */
	UFUNCTION()
	FString QuickPlayerRandomize();

	// --- Right Panel: Refactored Animation, Cloth Physics, Camera & 3D Audit Studio ---

	/** Selects animation by index (0 = A-Pose). Optionally starts playback immediately. */
	UFUNCTION()
	FString SelectAnimation(int32 AnimIndex, bool bAutoPlay);

	UFUNCTION()
	FString PlayAnimation();

	UFUNCTION()
	FString PauseAnimation();

	UFUNCTION()
	FString StopAnimation();

	UFUNCTION()
	FString ResetToAPose();

	/** Scrubs active animation to normalized time [0..1] and pauses cleanly for frame inspection. */
	UFUNCTION()
	FString ScrubAnimation(float NormalizedTime);

	/** Sets playback speed multiplier (0.25 .. 2.0). */
	UFUNCTION()
	FString SetAnimSpeed(float Speed);

	UFUNCTION()
	FString SetClothEnabled(bool bEnabled);

	UFUNCTION()
	FString SetCapPhysicsEnabled(bool bEnabled);

	UFUNCTION()
	FString SetDrawCapsules(bool bEnabled);

	UFUNCTION()
	FString SetBackstopEnabled(bool bEnabled);

	/** Camera & character turn presets: front, side_l, side_r, back, top, bottom, body, head, reset. */
	UFUNCTION()
	FString SetCameraPreset(const FString& PresetName);

	/** Directly sets character turntable yaw (deg relative to front) and camera elevation pitch (deg) from 3D ViewCube. */
	UFUNCTION()
	FString SetCameraOrbit(float YawDeg, float PitchDeg);

	/** Applies smooth interactive drag delta (degrees) from the 3D ViewCube gizmo. */
	UFUNCTION()
	FString OrbitCameraDelta(float DeltaYawDeg, float DeltaPitchDeg);

	/** Resets middle-click viewport pan offset back to center. */
	UFUNCTION()
	FString ResetCameraPan();

	/** Switches studio lookdev lighting & backdrop preset: studio, daylight, lantern. */
	UFUNCTION()
	FString SetLightingPreset(const FString& PresetName);

	/** Forces character skeletal mesh LOD (-1 = Auto, 0..3 = LOD0..LOD3) and returns updated Studio JSON with live tri/DC stats. */
	UFUNCTION()
	FString SetForcedLod(int32 LodMode);

	/** Toggles Teeth material section visibility on active character (for LOD0 dialogue/expression testing). */
	UFUNCTION()
	FString SetTeethVisible(bool bVisible);

	/** Runs native C++ 3D Clothing & Capsule QA Auditor live on current character pose. */
	UFUNCTION()
	FString RunQuick3DAudit(bool bDrawMarkers);

	UFUNCTION()
	FString ClearAuditMarkers();

	// --- Layout & Utility ---

	UFUNCTION()
	void SetLeftPanelCollapsed(bool bCollapsed);

	UFUNCTION()
	void SetRightPanelCollapsed(bool bCollapsed);

	UFUNCTION()
	void ReloadWebUI();

	UFUNCTION()
	void ConfirmCharacter();

private:
	UPROPERTY()
	TObjectPtr<UMurimLobbyWebUISubsystem> OwnerSubsystem;
};

/**
 * WorldSubsystem that automatically mounts the MurimSim HTML/CSS WebBrowser UI on Lvl_MurimLobby
 * (leaving the center 3D viewport completely open for LobbyPawn right-click orbit & scroll zoom)
 * and suppresses the legacy MutableSample BasicMenu / HUD / DGGUI visuals.
 */
UCLASS()
class MUTABLESAMPLE_API UMurimLobbyWebUISubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	void SetLeftPanelCollapsed(bool bCollapsed);
	void SetRightPanelCollapsed(bool bCollapsed);
	void ReloadBrowsers();

	// Internal accessors for UMurimLobbyUIBridge
	AActor* ResolveCharacterActor();
	AActor* ResolveStudioCameraActor();
	USkeletalMeshComponent* ResolveBodyMeshComponent();
	UCustomizableSkeletalComponent* ResolveCustomizableComponent();
	UCustomizableObjectInstance* ResolveCOInstance();

	const TArray<FMurimStudioAnimEntry>& GetStudioAnimations() const { return StudioAnims; }
	int32 GetCurrentAnimIndex() const { return CurrentAnimIndex; }
	bool IsAnimPlaying() const { return bAnimPlaying; }
	bool IsAnimPaused() const { return bAnimPaused; }
	float GetAnimSpeed() const { return AnimSpeed; }
	bool IsClothEnabled() const { return bClothEnabled; }
	bool IsCapPhysicsEnabled() const { return bCapPhysicsEnabled; }
	bool IsDrawCapsules() const { return bDrawCapsules; }
	bool IsBackstopEnabled() const { return bBackstopEnabled; }
	bool IsLeftCollapsed() const { return bLeftCollapsed; }
	bool IsRightCollapsed() const { return bRightCollapsed; }
	const FString& GetCurrentCameraPreset() const { return CurrentCamPreset; }
	const FString& GetCurrentLightingPreset() const { return CurrentLightingPreset; }
	bool ApplyLightingPreset(const FString& PresetName);
	int32 GetForcedLodMode() const { return ForcedLodMode; }
	bool IsTeethVisible() const { return bTeethVisible; }
	void ApplyForcedLod(int32 LodMode);
	void ApplyTeethVisibility(bool bVisible);
	void EnsureStudioLodAndTeethIntact();
	void AppendLodTelemetryToJson(TSharedRef<class FJsonObject> StudioObj);
	float GetInitialCharacterYaw() const { return InitialCharYaw; }
	float GetCameraRelYawDeg() const { return LastSentCamYaw; }
	float GetCameraOrbitPitchDeg() const { return CurrentOrbitPitchDeg; }
	float GetCameraPanRightCm() const { return CurrentPanRightCm; }
	float GetCameraPanUpCm() const { return CurrentPanUpCm; }

	void SetAnimState(int32 InIndex, bool bInPlaying, bool bInPaused, float InSpeed);
	void SetSavedAnimPosition(float InPos) { SavedAnimPosition = FMath::Max(0.0f, InPos); }
	float GetSavedAnimPosition() const { return SavedAnimPosition; }
	/** Ensures Body SkeletalMeshComponent retains active SingleNode animation & timestamp across Mutable mesh rebuilds. */
	void EnsureStudioAnimationIntact(bool bForceRestore = false);
	void SetClothToggleState(bool bInCloth, bool bInCapPhys, bool bInDrawCaps, bool bInBackstop);
	void SetCurrentCameraPreset(const FString& InPreset) { CurrentCamPreset = InPreset; }
	void SetTargetCameraOrbit(float RelYawDeg, float PitchDeg, bool bResetPan = false);
	void AddCameraOrbitDelta(float DeltaYawDeg, float DeltaPitchDeg);
	void ResetCameraPanTarget();

	/** Smoothly frames the native Studio CameraActor for Outfit/Body vs Face/Head states. */
	void SyncLegacyStateCamera(const FString& StateName);

	/** Executes a JS notification on both browser panels safely. */
	UFUNCTION(BlueprintCallable, Category = "Murim|LobbyUI")
	void BroadcastJsEvent(const FString& JsCode);

	/** Exposes the live UI bridge object for Blueprint/Python QA automation. */
	UFUNCTION(BlueprintCallable, Category = "Murim|LobbyUI")
	UMurimLobbyUIBridge* GetBridge() const { return BridgeObject; }

	/** Captures the live Left or Right SWebBrowser panel offscreen via FWidgetRenderer (focus-independent) to a PNG. */
	UFUNCTION(BlueprintCallable, Category = "Murim|LobbyUI")
	bool CaptureWebPanelToPng(bool bRightPanel, const FString& OutputFilePath, int32 HeightPx = 860);

	/** Stores/reads the last Paket 3 generated DNA JSON summary for WebUI sync. */
	void SetLastDnaJson(const FString& InJson) { LastDnaJson = InJson; }
	const FString& GetLastDnaJson() const { return LastDnaJson; }

private:
	void TryActivateOnLobbyWorld();
	void MountWebOverlay();
	void UnmountWebOverlay();
	void UpdateViewportCameraControls(float DeltaTime);
	bool IsMurimLobbyWorld() const;
	void PopulateStudioAnimations();
	FString BuildHtmlFileUrl(const FString& RelativeFilename) const;

	bool bLobbyDetected = false;
	bool bOverlayMounted = false;

	// Native Studio Camera: LMB/RMB Orbit, Wheel Zoom, MMB Pan & 3D ViewCube Sync
	bool bIsOrbitDragging = false;
	float LastOrbitMouseX = 0.0f;
	float LastOrbitMouseY = 0.0f;
	bool bCapturedBaseCam = false;
	FVector BaseCamDir2D = FVector(0.0f, 1.0f, 0.0f);
	float TargetCamDistCm = 365.0f;
	float CurrentCamDistCm = 365.0f;
	float TargetCamHeightCm = 100.0f;
	float CurrentCamHeightCm = 100.0f;
	bool bIsMiddleMousePanning = false;
	float LastPanMouseX = 0.0f;
	float LastPanMouseY = 0.0f;
	float TargetPanRightCm = 0.0f;
	float TargetPanUpCm = 0.0f;
	float CurrentPanRightCm = 0.0f;
	float CurrentPanUpCm = 0.0f;

	float TargetOrbitPitchDeg = 0.0f;
	float CurrentOrbitPitchDeg = 0.0f;
	bool bHasTargetYawLerp = false;
	float TargetCharYawDeg = 0.0f;
	bool bCapturedInitCamAzimuth = false;
	float InitialCamAzimuthDeg = 90.0f;
	float LastSentCamYaw = 0.0f;
	float LastSentCamPitch = 0.0f;
	float LastSentPanX = 0.0f;
	float LastSentPanY = 0.0f;
	float CamTelemetryAccum = 0.0f;

	bool bLeftCollapsed = false;
	bool bRightCollapsed = false;
	FString LastDnaJson;

	// Studio state
	TArray<FMurimStudioAnimEntry> StudioAnims;
	int32 CurrentAnimIndex = 0;
	bool bAnimPlaying = false;
	bool bAnimPaused = false;
	float AnimSpeed = 1.0f;
	float SavedAnimPosition = 0.0f;
	float LastPolledAnimPos = -1.0f;
	TWeakObjectPtr<class USkeletalMesh> LastObservedBodyMesh;

	bool bClothEnabled = true;
	bool bCapPhysicsEnabled = true;
	bool bDrawCapsules = false;
	bool bBackstopEnabled = true;
	FString CurrentCamPreset = TEXT("front");
	FString CurrentLightingPreset = TEXT("studio");
	int32 ForcedLodMode = -1;
	bool bTeethVisible = true;
	TWeakObjectPtr<class USkeletalMesh> LastObservedLodMesh;
	int32 LastObservedActiveLod = -1;
	float LastObservedLodDistM = -1.0f;
	bool bCapturedInitialYaw = false;
	float InitialCharYaw = 0.0f;

	TWeakObjectPtr<AActor> CachedCharActor;
	TWeakObjectPtr<AActor> CachedStudioCam;
	TWeakObjectPtr<USkeletalMeshComponent> CachedBodyComp;
	TWeakObjectPtr<UCustomizableSkeletalComponent> CachedMutComp;

	UPROPERTY()
	TObjectPtr<UMurimLobbyUIBridge> BridgeObject;

	TSharedPtr<SWidget> RootOverlayWidget;
	TSharedPtr<SBox> LeftPanelBox;
	TSharedPtr<SBox> RightPanelBox;
	TSharedPtr<SWebBrowser> LeftBrowser;
	TSharedPtr<SWebBrowser> RightBrowser;
};
