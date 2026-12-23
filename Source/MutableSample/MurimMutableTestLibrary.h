// Copyright MurimSim. UE 5.9 Mutable Testing Helper for MutableSample sandbox.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "MurimMutableTestLibrary.generated.h"

class AActor;
class UAnimSequence;
class UCustomizableObject;
class UCustomizableObjectInstance;
class UMaterialInterface;
class USkeletalMesh;

UENUM(BlueprintType)
enum class EMurimClothFabricPreset : uint8
{
	LinenRobe    = 0 UMETA(DisplayName = "Linen / Cotton Robe (Default)"),
	Silk         = 1 UMETA(DisplayName = "Flowing Wuxia Silk"),
	HeavyLeather = 2 UMETA(DisplayName = "Heavy Leather / Lamellar Coat"),
};

UENUM(BlueprintType)
enum class EMurimClothGarmentType : uint8
{
	Skirt           = 0 UMETA(DisplayName = "Robe Skirt (7-Capsule Leg Solver)"),
	Cloak           = 1 UMETA(DisplayName = "Cloak / Mantle (Spine + Shoulder + Leg Capsules)"),
	WideSleeves     = 2 UMETA(DisplayName = "Wide Sleeves (Arm-Axis Pin + Forearm Capsules)"),
	FullCircleHanfu = 3 UMETA(DisplayName = "Full-Circle Hanfu / Double-Panel (QEM Self-Collision)"),
};

USTRUCT(BlueprintType)
struct FMurimPhysiqueMorphWeights
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "MurimPhysique")
	float BodySkinny = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimPhysique")
	float BodyHeroic = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimPhysique")
	float BodyFat = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimPhysique")
	float BodyBulky = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimPhysique")
	float BodyMuscleDef = 0.0f;

	/** Proportionally derived facial fullness weight [-0.45 .. +0.82] (negative = inward slimming for Skinny, positive = fullness for Fat). */
	UPROPERTY(BlueprintReadOnly, Category = "MurimPhysique")
	float FaceFat = 0.0f;

	/** Proportionally derived facial gauntness weight [0.0 .. 1.60] for PhysiqueFat < 0.5 (hybrid sync). */
	UPROPERTY(BlueprintReadOnly, Category = "MurimPhysique")
	float FaceGaunt = 0.0f;
};

USTRUCT(BlueprintType)
struct FMurimGroomCategorySpec
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	FString ParamName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	FString EmptyOptionName = TEXT("None");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	TArray<TObjectPtr<USkeletalMesh>> Meshes;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	TArray<FString> OptionNames;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	int32 DefaultIndex = 0;

	/** Optional Mutable section tags applied to all sections of this groom (e.g. "Hair", "Beard", "Mustache"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	TArray<FString> SectionTags;

	/** Optional clothing enum parameter + option that automatically hides this groom (e.g. Outfit_Head == CrimsonAssassin). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	FString HideTriggerParamName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	FString HideTriggerOptionName = TEXT("CrimsonAssassin");
};

USTRUCT(BlueprintType)
struct FMurimClipMorphRule
{
	GENERATED_BODY()

	/** Clothing slot (ObjectGroup) that owns this dynamic Clip Morph Plane (e.g. "Outfit_Feet", "Outfit_Hands"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	FString OwnerSlotParamName;

	/** Option name on OwnerSlotParamName that activates this clip morph (e.g. "CrimsonAssassin"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	FString OwnerOptionName = TEXT("CrimsonAssassin");

	/** Target section tags affected by this Clip Morph Plane (e.g. {"Pants"} or {"NormalSleeves"}). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	TArray<FString> RequiredTags;

	/** Anchor bone on BaseMesh skeleton (e.g. "calf_l", "calf_r", "lowerarm_l", "lowerarm_r"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	FName BoneName;

	/** Child bone defining exact limb axis Normal = normalize(Child - Bone) (e.g. "foot_l", "hand_l"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	FName TargetChildBoneName;

	/** Optional explicit normal if TargetChildBoneName is None. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	FVector ExplicitNormal = FVector(0.0, 0.0, -1.0);

	/** Local offset along bone axes (Z = distance along Normal from bone head to morph start, in cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	FVector StartOffset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	bool bLocalStartOffset = true;

	/** Taper length (cm) from morph start to clip plane. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	float MorphLength = 6.0f;

	/** Target ellipse radii (cm) at the clip plane (tucks garment -5mm inside bare limb). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	float Radius1 = 5.4f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	float Radius2 = 5.4f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	float RotationAngle = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	float Exponent = 1.0f;

	/** Max radial distance (cm) from plane origin affected (keeps left/right limbs isolated). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	float MaxEffectRadius = 12.0f;
};

USTRUCT(BlueprintType)
struct FMurimClothingSlotSpec
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	FString ParamName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	FString OptionName = TEXT("CrimsonAssassin");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	TObjectPtr<USkeletalMesh> Mesh = nullptr;

	/** Optional native morph target on this clothing mesh (e.g. Fit_OverTorso or Fit_UnderRobe). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	FString FitMorphName;

	/** Optional float parameter name driving FitMorphName (used if AutoFitTriggerParamName is empty). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	FString FitParamName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	float FitParamDefault = 1.0f;

	/** If set (e.g. "Outfit_Torso"), automatically switches FitMorphName between 0.0 (None) and 1.0 (AutoFitTriggerOptionName)! */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	FString AutoFitTriggerParamName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	FString AutoFitTriggerOptionName = TEXT("CrimsonAssassin");

	/** Mutable section tags applied to this garment's mesh sections (e.g. "Pants", "BaggyPants", "NormalSleeves", "LongRobe"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	TArray<FString> SectionTags;

	/** If true, builds this slot as a Child ObjectGroup (COGT_ONE_OR_NONE) so it can host dynamic ClipMorph & RemoveMesh modifiers. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	bool bBuildAsChildObjectGroup = false;

	/** 0 = None, 1 = Equipped by default. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	int32 DefaultIndex = 1;
};

USTRUCT(BlueprintType)
struct FMurimParamUISpec
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	FString ParamName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	FString FriendlyName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	FString SectionName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	int32 UIOrder = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	float MinValue = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	float MaxValue = 1.0f;
};

USTRUCT(BlueprintType)
struct FMurimStateSpec
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	FString StateName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	TArray<FString> RuntimeParameters;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	bool bLiveUpdateMode = false;
};

USTRUCT(BlueprintType)
struct FMurimRemoveMeshRule
{
	GENERATED_BODY()

	/** "BaseBody" or ClothingSlot.ParamName (e.g. "Outfit_Torso", "Outfit_Legs"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	FString TargetSlot;

	/** Enum parameter controlling this mask (e.g. "Outfit_Hands", "Outfit_Feet"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	FString TriggerParamName;

	/** Enum option value that activates removal (e.g. "CrimsonAssassin"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	FString TriggerOptionName = TEXT("CrimsonAssassin");

	/** Optional section index (-1 applies to all sections of TargetSlot). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	int32 TargetSectionIndex = -1;

	/** Mask SkeletalMesh whose shared vertices define the exact faces to remove via UCONodeRemoveMesh. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimMutable")
	TObjectPtr<USkeletalMesh> RemoveMaskMesh = nullptr;
};

UCLASS()
class MUTABLESAMPLE_API UMurimMutableTestLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
#if WITH_EDITOR
	/**
	 * Builds and synchronously compiles a complete UE 5.9 Mutable UCustomizableObject for
	 * SK_Male_MH + all body/face morphs + Hair/Beard/Mustache/Eyebrows grooms +
	 * 5-piece CrimsonAssassin modular outfit deformed dynamically via UCONodeSkeletalMeshReshape
	 * with dynamic UCONodeRemoveMesh visibility rules.
	 */
	UFUNCTION(BlueprintCallable, Category = "MurimMutable")
	static UCustomizableObject* BuildAndCompileMurimCrimsonCO(
		const FString& PackagePath,
		const FString& AssetName,
		USkeletalMesh* BaseMesh,
		const TArray<FString>& BodyMorphNames,
		const TArray<FString>& FaceMorphNames,
		const TArray<FMurimGroomCategorySpec>& GroomCategories,
		const TArray<FMurimClothingSlotSpec>& ClothingSlots,
		const TArray<FMurimParamUISpec>& ParamUISpecs,
		const TArray<FMurimStateSpec>& StateSpecs,
		const TArray<FMurimRemoveMeshRule>& RemoveMeshRules,
		const TArray<FMurimClipMorphRule>& ClipMorphRules,
		bool bRecomputeReshapedNormals = true,
		bool bApplyLaplacianSmoothing = false);

	/**
	 * Configures an ASkeletalMeshActor with a persistent UCustomizableObjectInstance asset,
	 * applies float/color/enum parameters, triggers Mutable mesh generation, and optionally sets an animation.
	 */
	UFUNCTION(BlueprintCallable, Category = "MurimMutable")
	static bool ConfigureMurimMutableActor(
		AActor* TargetActor,
		UCustomizableObject* CustomizableObject,
		const TMap<FString, float>& FloatParams,
		const TMap<FString, FLinearColor>& ColorParams,
		const TMap<FString, FString>& IntEnumParams,
		UAnimSequence* OptionalAnimSequence,
		float OptionalAnimPosition,
		const FString& InstancePackagePath,
		const FString& InstanceAssetName);

	UFUNCTION(BlueprintCallable, Category = "MurimMutable")
	static int32 RefreshAllMutableActorsInWorld(UObject* WorldContextObject);

	UFUNCTION(BlueprintCallable, Category = "MurimMutable")
	static int32 CountReadyMutableActorsInWorld(UObject* WorldContextObject);

	/** Captures the active Level Editor viewport to a PNG file on disk (1920x1080 or current size). */
	UFUNCTION(BlueprintCallable, Category = "MurimMutable")
	static bool CaptureActiveViewportToPng(const FString& OutputFilePath);

	/**
	 * Creates (or replaces) a Chaos Cloth UClothingAssetCommon on a single SkeletalMesh LOD0 section
	 * (e.g. M_CrimsonAssassin_Torso_Cloth), paints a Z-based MaxDistance mask pinning everything above
	 * PinAboveZCm to 0cm and smoothly ramping down to MaxSwingCm at FullSwingZCm, configures Wuxia-tuned
	 * ChaosClothConfig, and binds it ONLY to LOD0 SectionIndex (so LOD1/LOD2 remain skin-weighted).
	 */
	UFUNCTION(BlueprintCallable, Category = "MurimMutable")
	static bool SetupSkirtChaosCloth(
		USkeletalMesh* SkeletalMesh,
		int32 SectionIndex,
		const FString& AssetName,
		UPhysicsAsset* OptionalCollisionPhysicsAsset,
		float PinAboveZCm = 84.0f,
		float FullSwingZCm = 32.0f,
		float MaxSwingCm = 15.0f,
		float CollisionThicknessCm = 1.6f);

	/**
	 * Generalized P1.3 Chaos Cloth setup supporting Skirt, Cloak, WideSleeves, and FullCircleHanfu
	 * with physically calibrated LinenRobe / Silk / HeavyLeather presets (binds to LOD0 only).
	 */
	UFUNCTION(BlueprintCallable, Category = "MurimMutable")
	static bool SetupGarmentChaosCloth(
		USkeletalMesh* SkeletalMesh,
		int32 SectionIndex,
		const FString& AssetName,
		UPhysicsAsset* OptionalCollisionPhysicsAsset,
		EMurimClothGarmentType GarmentType = EMurimClothGarmentType::Skirt,
		EMurimClothFabricPreset FabricPreset = EMurimClothFabricPreset::LinenRobe,
		float PinAboveZCm = 84.0f,
		float FullSwingZCm = 32.0f,
		float MaxSwingCm = 15.0f,
		float CollisionThicknessCm = 1.6f);

	/**
	 * Builds and saves an idempotent 6-chain KawaiiPhysics v1.22.1 PostProcess AnimBlueprint
	 * (hair_tail_01, hair_back_l_01, hair_back_r_01, hair_bang_l_01, hair_bang_r_01, hair_beard_01)
	 * with anatomical head/neck/chest/clavicle Sphere+Capsule collision limits (LODThreshold=0).
	 */
	UFUNCTION(BlueprintCallable, Category = "MurimMutable")
	static class UAnimBlueprint* BuildMurimHairKawaiiPostProcessBP(
		const FString& PackagePath,
		const FString& AssetName,
		class USkeleton* TargetSkeleton,
		int32 LodThreshold = 0);

	/**
	 * In-place surgical upgrade of an existing CustomizableObject from legacy [-1..+1] PhysiqueFat
	 * to standard UE 5.9 Mutable [0.0..1.0] (0.0 = Skinny, 0.5 = Normal Base, 1.0 = Fat):
	 * updates Curve_MurimPhysiqueFat keys, PhysiqueFat/PhysiqueMuscle DefaultValue & ParamUIMetadata,
	 * and States("Body").RuntimeParameters without disturbing any other nodes, grooms, cloth, or physics.
	 */
	UFUNCTION(BlueprintCallable, Category = "MurimPhysique")
	static bool UpgradePhysiqueFatRange01OnCO(
		UCustomizableObject* CustomizableObject,
		bool bRecompileAndSave = true);

	/**
	 * In-place surgical upgrade of an existing CustomizableObject to wire MetaHuman Face Identity Atlas
	 * parameters (FaceSkinIndex [0..MaxFaceIndex], FaceSkinMix [0..1]) onto HeadSkin section(s),
	 * optionally swapping the HeadSkin material instance (e.g. MI_MurimChar_HeadSkin_F for Female),
	 * and exposing both parameters in States("Skin & Eyes").RuntimeParameters without disturbing
	 * any existing grooms, outfits, morphs, or physics.
	 */
	UFUNCTION(BlueprintCallable, Category = "MurimMutable")
	static bool WireFaceSkinAtlasParamsOnCO(
		UCustomizableObject* CustomizableObject,
		float MaxFaceIndex = 70.0f,
		UMaterialInterface* OptionalHeadSkinOverride = nullptr,
		bool bRecompileAndSave = true);

	/**
	 * In-place surgical upgrade of an existing CustomizableObject to wire Paket 2 Detail Layers
	 * & Iris9 Eye Suite (IrisStyle, ScleraVeins, BodyTattoos 1-8, FaceTattoos 1-4, TattooInkColor,
	 * BodyHair, Freckles, Lipstick/Blush/Eyeshadow/Eyeliner) onto Eye/HeadSkin/BodySkin sections
	 * and expose them in States("Skin & Eyes").RuntimeParameters without disturbing any other nodes.
	 */
	UFUNCTION(BlueprintCallable, Category = "MurimMutable")
	static bool WirePaket2DetailsOnCO(
		UCustomizableObject* CustomizableObject,
		bool bRecompileAndSave = true);

	/**
	 * In-place surgical upgrade of an existing CustomizableObject to wire slot-split outfit dye
	 * (Upper Torso/Head Dye* vs Lower Legs/Feet/Hands LowerDye*) and procedural Fabric Pattern /
	 * Wear / Hem-Dirt variation parameters onto all outfit CONodeSkeletalMeshSection nodes.
	 */
	UFUNCTION(BlueprintCallable, Category = "MurimMutable")
	static bool WireOutfitVariationParamsOnCO(
		UCustomizableObject* CustomizableObject,
		bool bRecompileAndSave = true);
#endif

	/**
	 * Runtime helper: syncs duplicated UClothingAssetCommon simulation vertices, normals, geodesic tethers,
	 * and 5-capsule PhysicsAsset radii to match the Mutable-reshaped SkeletalMesh (BodyFat/BodyBulky/etc.),
	 * then recreates clothing actors so Chaos Cloth simulates seamlessly on ANY body morph!
	 */
	UFUNCTION(BlueprintCallable, Category = "MurimMutable")
	static bool SyncClothToReshapedMutableMesh(USkeletalMeshComponent* SkeletalMeshComponent);

	/**
	 * Single-source-of-truth 2-stat physique solver (guaranteed mutual-exclusion & strict caps):
	 *   PhysiqueFat    in [0.0 .. 1.0] (0.0 = Starving/Skinny, 0.5 = Normal Base, 1.0 = Heavy/Fat)
	 *   PhysiqueMuscle in [0.0 .. 1.0] (0.0 = Untrained, 1.0 = Peak Master)
	 * Guarantees: BodySkinny <= 0.85, BodyHeroic <= 1.00, BodyFat <= 0.85, BodyBulky <= 0.70,
	 * BodyMuscleDef <= 1.00, and total volume weight (Skinny+Heroic+Fat+Bulky) <= 1.00 always!
	 */
	UFUNCTION(BlueprintPure, Category = "MurimPhysique")
	static FMurimPhysiqueMorphWeights ComputeMurimPhysiqueWeights(float PhysiqueFat, float PhysiqueMuscle);

	/**
	 * Applies live gameplay physique stats (PhysiqueFat, PhysiqueMuscle) to a UCustomizableObjectInstance.
	 * Works seamlessly whether the CO exposes the 2-stat controller (PhysiqueFat/PhysiqueMuscle) or raw morphs.
	 * When bSyncFaceWeight is true (hybrid mode), also updates Face_Fat and Face_Gaunt proportionally to PhysiqueFat
	 * while leaving both face sliders freely editable for manual overrides afterwards.
	 */
	UFUNCTION(BlueprintCallable, Category = "MurimPhysique")
	static bool SetMurimPhysiqueOnInstance(
		UCustomizableObjectInstance* Instance,
		float PhysiqueFat,
		float PhysiqueMuscle,
		bool bTriggerAsyncUpdate = true,
		bool bSyncFaceWeight = true);
};
