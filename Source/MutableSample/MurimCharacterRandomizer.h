// Copyright MurimSim. UE 5.9 Native Deterministic Regional & Archetype Character Randomizer (Paket 3).

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "MurimCharacterRandomizer.generated.h"

class AActor;
class UCustomizableObjectInstance;

UENUM(BlueprintType)
enum class EMurimRegion : uint8
{
	Any                = 0 UMETA(DisplayName = "Any Region"),
	Jiangnan           = 1 UMETA(DisplayName = "Jiangnan (Refined East)"),
	CentralPlains      = 2 UMETA(DisplayName = "Central Plains (Zhongyuan)"),
	Sichuan            = 3 UMETA(DisplayName = "Sichuan Highlands"),
	NorthernFrostlands = 4 UMETA(DisplayName = "Northern Frostlands"),
	WesternDesert      = 5 UMETA(DisplayName = "Western Desert (Xiyu)"),
	SouthernJungle     = 6 UMETA(DisplayName = "Southern Jungle (Nanjiang)"),
	PirateCoast        = 7 UMETA(DisplayName = "Pirate Coast (Cosmopolitan)")
};

UENUM(BlueprintType)
enum class EMurimArchetype : uint8
{
	SectDisciple  = 0 UMETA(DisplayName = "Sect Disciple"),
	IronBodyBrute = 1 UMETA(DisplayName = "Iron Body Brute"),
	SwiftAssassin = 2 UMETA(DisplayName = "Swift Assassin"),
	Scholar       = 3 UMETA(DisplayName = "Scholar"),
	AgedElder     = 4 UMETA(DisplayName = "Aged Elder (Grandmaster)")
};

UENUM(BlueprintType)
enum class EMurimGenderChoice : uint8
{
	KeepCurrent = 0 UMETA(DisplayName = "Keep Current"),
	Male        = 1 UMETA(DisplayName = "Male"),
	Female      = 2 UMETA(DisplayName = "Female"),
	Any         = 3 UMETA(DisplayName = "Any (Seeded)")
};

USTRUCT(BlueprintType)
struct FMurimNpcGenRequest
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimRandomizer")
	int32 Seed = 42;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimRandomizer")
	EMurimRegion Region = EMurimRegion::CentralPlains;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimRandomizer")
	EMurimArchetype Archetype = EMurimArchetype::SectDisciple;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimRandomizer")
	EMurimGenderChoice Gender = EMurimGenderChoice::KeepCurrent;

	/** Controls sculpt & facial asymmetry variation intensity [0.25 .. 1.50]. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimRandomizer", meta = (ClampMin = "0.25", ClampMax = "1.50"))
	float Chaos = 1.0f;

	/** If true, also randomizes Outfit slots & Wuxia dye palette; if false, preserves current attire. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimRandomizer")
	bool bIncludeOutfit = false;

	/** If true, selects coherent Hair, Eyebrows, Beard/Mustache (Male) & Hair Tint. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimRandomizer")
	bool bIncludeGrooms = true;

	/** If true, applies Paket 2 details (Iris9, Tattoos, Freckles, Male Body Hair, Female Makeup). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MurimRandomizer")
	bool bIncludeDetails = true;
};

USTRUCT(BlueprintType)
struct FMurimGeneratedDnaSummary
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "MurimRandomizer")
	int32 Seed = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MurimRandomizer")
	FString Gender;

	UPROPERTY(BlueprintReadOnly, Category = "MurimRandomizer")
	FString Region;

	UPROPERTY(BlueprintReadOnly, Category = "MurimRandomizer")
	FString Archetype;

	UPROPERTY(BlueprintReadOnly, Category = "MurimRandomizer")
	float Chaos = 1.0f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimRandomizer")
	float HeightScale = 1.0f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimRandomizer")
	float HeightCm = 180.0f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimRandomizer")
	float AgeWeight = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimRandomizer")
	FString AgeStage;

	UPROPERTY(BlueprintReadOnly, Category = "MurimRandomizer")
	float PhysiqueFat = 0.5f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimRandomizer")
	float PhysiqueMuscle = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimRandomizer")
	float Melanin = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimRandomizer")
	FString PrimaryHeritage;

	UPROPERTY(BlueprintReadOnly, Category = "MurimRandomizer")
	float PrimaryWeight = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimRandomizer")
	FString SecondaryHeritage;

	UPROPERTY(BlueprintReadOnly, Category = "MurimRandomizer")
	float SecondaryWeight = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimRandomizer")
	int32 ComplexionIndex = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MurimRandomizer")
	int32 WrinkleStyle = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MurimRandomizer")
	int32 IrisStyle = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MurimRandomizer")
	int32 BodyTattooStyle = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MurimRandomizer")
	int32 FaceTattooStyle = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MurimRandomizer")
	FString HairStyle;

	UPROPERTY(BlueprintReadOnly, Category = "MurimRandomizer")
	FString BeardStyle;

	UPROPERTY(BlueprintReadOnly, Category = "MurimRandomizer")
	FString EyebrowsStyle;

	UPROPERTY(BlueprintReadOnly, Category = "MurimRandomizer")
	int32 FloatsApplied = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MurimRandomizer")
	int32 ColorsApplied = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MurimRandomizer")
	int32 EnumsApplied = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MurimRandomizer")
	bool bInvariantsPassed = false;
};

/**
 * Deterministic UE 5.9 native C++ Character & NPC Randomizer for MurimSim.
 * Produces 100% reproducible Mutable characters across 7 Murim regions x 5 archetypes
 * while enforcing every geometric, morph-sum, modesty-clothing, and Elder75 invariant.
 */
UCLASS()
class MUTABLESAMPLE_API UMurimCharacterRandomizerLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Deterministically resolves whether an EMurimGenderChoice + Seed should target Female. */
	UFUNCTION(BlueprintPure, Category = "MurimRandomizer")
	static bool ResolveIsFemaleForRequest(EMurimGenderChoice GenderChoice, int32 Seed, bool bCurrentIsFemale);

	/** Applies a complete, deterministic Regional x Archetype NPC profile atomically onto COI + optional Character Actor. */
	UFUNCTION(BlueprintCallable, Category = "MurimRandomizer")
	static FMurimGeneratedDnaSummary ApplyRandomNpcToInstance(
		UCustomizableObjectInstance* COI,
		AActor* OptionalCharActor,
		const FMurimNpcGenRequest& Request,
		bool bTriggerMeshUpdate = true);

	/** Converts RPG combat stats [0..100] + Cultivation Realm [0..4] to 2-Stat Physique (Fat [0..1], Muscle [0..1]). */
	UFUNCTION(BlueprintPure, Category = "MurimRandomizer")
	static void StatsTo2StatPhysique(
		int32 Strength,
		int32 Toughness,
		int32 Dexterity,
		int32 Endurance,
		int32 Athletics,
		int32 RealmTier,
		float& OutPhysiqueFat,
		float& OutPhysiqueMuscle);

	/** Serializes FMurimGeneratedDnaSummary into compact JSON for WebUI / logging / persistence. */
	UFUNCTION(BlueprintPure, Category = "MurimRandomizer")
	static FString BuildDnaSummaryJson(const FMurimGeneratedDnaSummary& Summary);

	UFUNCTION(BlueprintPure, Category = "MurimRandomizer")
	static EMurimRegion ParseRegion(const FString& RegionName);

	UFUNCTION(BlueprintPure, Category = "MurimRandomizer")
	static FString RegionToString(EMurimRegion Region);

	UFUNCTION(BlueprintPure, Category = "MurimRandomizer")
	static EMurimArchetype ParseArchetype(const FString& ArchetypeName);

	UFUNCTION(BlueprintPure, Category = "MurimRandomizer")
	static FString ArchetypeToString(EMurimArchetype Archetype);

	UFUNCTION(BlueprintPure, Category = "MurimRandomizer")
	static EMurimGenderChoice ParseGenderChoice(const FString& GenderName);
};
