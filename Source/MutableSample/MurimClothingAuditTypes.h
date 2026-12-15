// Copyright MurimSim. Native UE 5.9 C++ 3D Clothing, Chaos Cloth & Capsule QA Auditor Types.

#pragma once

#include "CoreMinimal.h"
#include "MurimClothingAuditTypes.generated.h"

UENUM(BlueprintType)
enum class EMurimAuditSeverity : uint8
{
	Pass UMETA(DisplayName = "PASS"),
	Warn UMETA(DisplayName = "WARN"),
	Fail UMETA(DisplayName = "FAIL")
};

UENUM(BlueprintType)
enum class EMurimAnimationTier : uint8
{
	/** A-Pose, StandIdle, Walk, Run, Turn180, SitBench: strict everyday cloth & rigid thresholds. */
	Tier1_Core      UMETA(DisplayName = "Tier 1 - Core"),
	/** Sprint, CrouchWalk, Katana_Combo, Slide, ClimbHigh: dynamic combat/parkour cloth budget. */
	Tier2_Dynamic   UMETA(DisplayName = "Tier 2 - Dynamic"),
	/** Hurdle, JumpRoll, GetUp: extreme acrobatics — guards against cloth blowup, severe stretch, or recovery snag. */
	Tier3_Acrobatic UMETA(DisplayName = "Tier 3 - Acrobatic")
};

UENUM(BlueprintType)
enum class EMurimGarmentLayer : uint8
{
	Unknown     UMETA(DisplayName = "Unknown"),
	BodySkin    UMETA(DisplayName = "BodySkin"),
	Pants       UMETA(DisplayName = "Pants"),
	TorsoRigid  UMETA(DisplayName = "TorsoRigid"),
	ClothSkirt  UMETA(DisplayName = "ClothSkirt"),
	Boots       UMETA(DisplayName = "Boots"),
	Gloves      UMETA(DisplayName = "Gloves"),
	HeadGear    UMETA(DisplayName = "HeadGear"),
	HairOrFace  UMETA(DisplayName = "HairOrFace")
};

USTRUCT(BlueprintType)
struct FMurimSectionAuditInfo
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	int32 SectionIndex = -1;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	FString MaterialSlotName;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	FString MaterialName;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	EMurimGarmentLayer Layer = EMurimGarmentLayer::Unknown;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	int32 NumVertices = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	int32 NumTriangles = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	bool bHasClothingData = false;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	bool bLiveClothSimFound = false;
};

USTRUCT(BlueprintType)
struct FMurimPenetrationPairReport
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	FString PairName;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	EMurimGarmentLayer InnerLayer = EMurimGarmentLayer::Unknown;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	EMurimGarmentLayer OuterLayer = EMurimGarmentLayer::Unknown;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	int32 TestedInnerVerts = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	int32 PenetratingVerts = 0;

	/** Count of inner vertices penetrating deeper than PenetrationFailDepthMm. */
	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	int32 SeverePenetratingVerts = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	float MaxDepthMm = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	float P95DepthMm = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	FString WorstBoneName;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	FVector WorstInnerWorldPos = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	FVector WorstHitWorldPos = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	bool bPassed = true;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	EMurimAuditSeverity Severity = EMurimAuditSeverity::Pass;
};

USTRUCT(BlueprintType)
struct FMurimCapsuleCoverageRegionReport
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	FString RegionName;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	int32 TestedVerts = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	int32 OutsideCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	float PctOutside = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	float MaxProtrusionMm = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	float P95ProtrusionMm = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	bool bPassed = true;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	EMurimAuditSeverity Severity = EMurimAuditSeverity::Pass;
};

USTRUCT(BlueprintType)
struct FMurimExposedMaskRegionReport
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	FString RegionName;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	int32 TestedBoundaryVerts = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	int32 ExposedBoundaryVerts = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	FString WorstBoneName;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	FVector WorstWorldPos = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	bool bPassed = true;
};

USTRUCT(BlueprintType)
struct FMurimClothing3DAuditReport
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	bool bOverallPassed = false;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	EMurimAuditSeverity Severity = EMurimAuditSeverity::Pass;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	EMurimAnimationTier AnimationTier = EMurimAnimationTier::Tier1_Core;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	int32 WarnCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	bool bPenetrationPassed = true;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	bool bCapsuleCoveragePassed = true;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	bool bTopologyAndStretchPassed = true;

	/** Hard gate: in A-Pose, capsules must stay strictly inside rest skirt (CYAN) with ZERO outward hip/thigh bulge! */
	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	bool bAPoseInflationPassed = true;

	/** Hard gate: RemoveMesh body-hiding boundary loops must remain occluded by active garments across all poses & animations. */
	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	bool bMaskBoundaryPassed = true;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	int32 TotalMaskBoundaryVerts = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	int32 ExposedMaskBoundaryVerts = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	int32 ExposedMaskLoopCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	FString WorstExposedMaskRegion;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	FString WorstExposedMaskBone;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	FVector WorstExposedMaskWorldPos = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	bool bIsAPoseDetected = false;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	int32 APoseRedUpperCapsuleCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	int32 APoseRedTotalCapsuleCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	float APoseMaxCapsuleOverlapMm = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	int32 APoseOutwardInflationVerts = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	float APoseMaxOutwardInflationMm = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	FString APoseRedCapsuleSummary;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	bool bClothSimActive = false;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	int32 TotalLOD0Verts = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	int32 TotalLOD0Sections = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	int32 TotalClothSimVerts = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	int32 ActiveCapsuleCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	float ClothCollisionThicknessCm = 0.0f;

	/** Outlier needle-spike vertices detected in static reshaped PositionVertexBuffer (e.g. BodyMuscleDef spikes). */
	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	int32 StaticSpikeCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	float MaxStaticSpikeMm = 0.0f;

	/** Edges stretched > 2.6x with >= 15 mm elongation in live pose/cloth sim (e.g. crotch stretch). */
	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	int32 PoseStretchEdgeCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	float MaxPoseStretchRatio = 1.0f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	TArray<FMurimSectionAuditInfo> Sections;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	TArray<FMurimPenetrationPairReport> PenetrationPairs;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	TArray<FMurimCapsuleCoverageRegionReport> CapsuleRegions;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	TArray<FMurimExposedMaskRegionReport> ExposedMaskRegions;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	FString SummaryText;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	FString JsonReport;
};

USTRUCT(BlueprintType)
struct FMurimClothFlickerReport
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	bool bPassed = false;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	int32 SampleCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	int32 SimVertCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	float TotalWindowSec = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	float FirstHalfMeanSpeedCmPerSec = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	float SecondHalfMeanSpeedCmPerSec = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	float FinalP95SpeedCmPerSec = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	float MaxInstantSpeedCmPerSec = 0.0f;

	/** Vertices reversing velocity direction (Dot < -0.45 with step >= 3mm) >= 3 times across window. */
	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	int32 SignFlipVertCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	float SignFlipPct = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	bool bSustainedBounceLoop = false;

	/** Max drift (mm) of waist-pinned (InvMass==0) cloth vertices from skinned rest position. */
	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	float WaistSeamMaxDriftMm = 0.0f;

	/** Max 3D distance (cm) from pelvis bone to any simulated cloth vertex (catches teleport blowups). */
	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	float MaxSkirtExtensionCm = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	FString FailReason;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	FString JsonReport;
};

USTRUCT(BlueprintType)
struct FMurimLodMaterialParityReport
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	bool bPassed = false;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	int32 NumLODs = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	int32 CurrentForcedLOD = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	int32 ActiveClothLOD0Sections = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	bool bClothMaterialTwoSided = false;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	bool bCastShadowEnabled = false;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	float BoundsScale = 1.0f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	int32 InvalidMaterialCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	int32 MorphTargetCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	int32 MorphTargetsMissingHigherLOD = 0;

	/** Universal ChaosClothConfig physics sanity gate (blocks unmasked AnimDriveDamping / underwater damping / parachute drag). */
	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	bool bPhysicsConfigSanityPassed = true;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	float ClothDensity = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	float ClothDamping = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	float ClothLocalDamping = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	float ClothDragLow = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	float ClothAnimDriveDampingLow = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	float ClothGravityScale = 1.0f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	FString FailReason;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	FString JsonReport;
};

/**
 * Universal physical cloth recovery & natural fall-speed audit report:
 * Detects underwater slow-motion over-damping, unmasked AnimDriveDamping brakes,
 * parachute drag, and stuck stiff flaps after a dynamic pose (e.g. Ground GetUp / Turn180)
 * WITHOUT cheating via ForceClothNextUpdateTeleportAndReset().
 */
USTRUCT(BlueprintType)
struct FMurimClothRecoveryReport
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	bool bPassed = false;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	int32 SimTickCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	float TotalSimSec = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	float InitialFlareP95Cm = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	float FinalFlareP95Cm = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	float FinalFlareMaxCm = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	float PeakFallSpeedCmPerSec = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	float TimeToRecover85PctSimSec = -1.0f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	float FinalP95SpeedCmPerSec = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	float SignFlipPct = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	float WaistSeamMaxDriftMm = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	FString FailReason;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	FString JsonReport;
};
