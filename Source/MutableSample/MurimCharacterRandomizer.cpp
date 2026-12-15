// Copyright MurimSim. UE 5.9 Native Deterministic Regional & Archetype Character Randomizer (Paket 3).

#include "MurimCharacterRandomizer.h"

#include "MurimMutableTestLibrary.h"

#include "Components/SkeletalMeshComponent.h"
#include "Dom/JsonObject.h"
#include "GameFramework/Actor.h"
#include "MuCO/CustomizableObject.h"
#include "MuCO/CustomizableObjectInstance.h"
#include "MuCO/CustomizableObjectParameterTypeDefinitions.h"
#include "MuCO/CustomizableObjectUIData.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace MurimRandInternal
{
	struct FSkinToneEntry
	{
		FLinearColor Tint;
		float BaseMelanin;
	};

	// 12 calibrated Head<->Body skin tones (matches murim_mutable_randomizer.py)
	static const FSkinToneEntry GSkinTones[12] =
	{
		{ FLinearColor(1.06f, 1.03f, 1.01f, 1.0f), 0.00f }, // 0 Porcelain
		{ FLinearColor(1.03f, 0.98f, 0.96f, 1.0f), 0.02f }, // 1 Fair Warm
		{ FLinearColor(1.00f, 1.00f, 1.00f, 1.0f), 0.04f }, // 2 Neutral East Asian
		{ FLinearColor(0.98f, 0.97f, 0.90f, 1.0f), 0.08f }, // 3 Light Olive
		{ FLinearColor(1.00f, 0.94f, 0.87f, 1.0f), 0.12f }, // 4 Warm Wheat
		{ FLinearColor(0.96f, 0.91f, 0.82f, 1.0f), 0.18f }, // 5 Golden Wheat
		{ FLinearColor(0.92f, 0.88f, 0.78f, 1.0f), 0.24f }, // 6 Steppe Olive
		{ FLinearColor(0.96f, 0.84f, 0.72f, 1.0f), 0.30f }, // 7 Sun-Weathered Bronze
		{ FLinearColor(0.90f, 0.78f, 0.68f, 1.0f), 0.40f }, // 8 Medium Bronze
		{ FLinearColor(0.86f, 0.74f, 0.64f, 1.0f), 0.54f }, // 9 Deep Tan
		{ FLinearColor(0.82f, 0.70f, 0.62f, 1.0f), 0.72f }, // 10 Rich Umber
		{ FLinearColor(0.76f, 0.66f, 0.60f, 1.0f), 0.86f }, // 11 Deep Ebony
	};

	// 10 calibrated linear iris colors
	static const FLinearColor GIrisColors[10] =
	{
		FLinearColor(0.11f, 0.055f, 0.026f, 1.0f), // 0 Obsidian / Dark Brown
		FLinearColor(0.16f, 0.085f, 0.042f, 1.0f), // 1 Espresso
		FLinearColor(0.24f, 0.130f, 0.058f, 1.0f), // 2 Warm Brown
		FLinearColor(0.32f, 0.195f, 0.082f, 1.0f), // 3 Light Brown
		FLinearColor(0.38f, 0.240f, 0.070f, 1.0f), // 4 Amber
		FLinearColor(0.24f, 0.215f, 0.095f, 1.0f), // 5 Hazel
		FLinearColor(0.14f, 0.230f, 0.115f, 1.0f), // 6 Natural Green
		FLinearColor(0.11f, 0.210f, 0.330f, 1.0f), // 7 Deep Blue
		FLinearColor(0.19f, 0.240f, 0.275f, 1.0f), // 8 Steel Grey
		FLinearColor(0.24f, 0.340f, 0.310f, 1.0f), // 9 Jade Mist
	};

	// Regional hair tints (linear RGB calibrated for Marschner hair shader)
	static const FLinearColor GHairDarkPalette[4] =
	{
		FLinearColor(0.014f, 0.013f, 0.014f, 1.0f), // Jet Black
		FLinearColor(0.020f, 0.017f, 0.015f, 1.0f), // Charcoal Black
		FLinearColor(0.036f, 0.024f, 0.017f, 1.0f), // Deep Espresso
		FLinearColor(0.058f, 0.035f, 0.022f, 1.0f), // Dark Chestnut
	};

	static const FLinearColor GHairNorthernPalette[5] =
	{
		FLinearColor(0.020f, 0.017f, 0.015f, 1.0f), // Charcoal
		FLinearColor(0.055f, 0.034f, 0.020f, 1.0f), // Chestnut
		FLinearColor(0.110f, 0.068f, 0.036f, 1.0f), // Warm Brown
		FLinearColor(0.165f, 0.115f, 0.065f, 1.0f), // Ash / Dark Blonde
		FLinearColor(0.125f, 0.042f, 0.025f, 1.0f), // Deep Auburn
	};

	static const TCHAR* GSubIdPools[6][4] =
	{
		{ TEXT("SubId_EARef_01"),  TEXT("SubId_EARef_02"),  TEXT("SubId_EARef_03"),  TEXT("SubId_EARef_04") },  // 0 EARef
		{ TEXT("SubId_EAStr_01"),  TEXT("SubId_EAStr_02"),  TEXT("SubId_EAStr_03"),  TEXT("SubId_EAStr_04") },  // 1 EAStr
		{ TEXT("SubId_Steppe_01"), TEXT("SubId_Steppe_02"), TEXT("SubId_Steppe_03"), TEXT("SubId_Steppe_04") }, // 2 Steppe
		{ TEXT("SubId_Med_01"),    TEXT("SubId_Med_02"),    TEXT("SubId_Med_03"),    TEXT("SubId_Med_04") },    // 3 Med
		{ TEXT("SubId_NEuro_01"),  TEXT("SubId_NEuro_02"),  TEXT("SubId_NEuro_03"),  TEXT("SubId_NEuro_04") },  // 4 NEuro
		{ TEXT("SubId_Afr_01"),    TEXT("SubId_Afr_02"),    TEXT("SubId_Afr_03"),    TEXT("SubId_Afr_04") },    // 5 Afr
	};

	static const TCHAR* GSculptMorphs[14] =
	{
		TEXT("Sculpt_BrowRidge"),
		TEXT("Sculpt_EyeSize"),
		TEXT("Sculpt_EyeTilt"),
		TEXT("Sculpt_EyeSpacing"),
		TEXT("Sculpt_NoseLength"),
		TEXT("Sculpt_NoseWidth"),
		TEXT("Sculpt_NoseBridge"),
		TEXT("Sculpt_LipFullness"),
		TEXT("Sculpt_MouthWidth"),
		TEXT("Sculpt_Cheekbone"),
		TEXT("Sculpt_JawWidth"),
		TEXT("Sculpt_ChinLength"),
		TEXT("Sculpt_ChinProjection"),
		TEXT("Sculpt_EarSize"),
	};

	static FLinearColor SRGBHexToLinear(uint8 R, uint8 G, uint8 B)
	{
		return FLinearColor(FColor(R, G, B, 255));
	}

	static FString AgeStageLabel(float AgeWeight)
	{
		if (AgeWeight < 0.22f) return TEXT("Young");
		if (AgeWeight < 0.52f) return TEXT("Mature");
		if (AgeWeight < 0.80f) return TEXT("Elder");
		return TEXT("Grandmaster");
	}
}

bool UMurimCharacterRandomizerLibrary::ResolveIsFemaleForRequest(EMurimGenderChoice GenderChoice, int32 Seed, bool bCurrentIsFemale)
{
	switch (GenderChoice)
	{
	case EMurimGenderChoice::Male:   return false;
	case EMurimGenderChoice::Female: return true;
	case EMurimGenderChoice::Any:
		{
			FRandomStream GenderRng(Seed ^ 0x51A73F21);
			return GenderRng.GetFraction() < 0.45f;
		}
	case EMurimGenderChoice::KeepCurrent:
	default:
		return bCurrentIsFemale;
	}
}

void UMurimCharacterRandomizerLibrary::StatsTo2StatPhysique(
	int32 Strength,
	int32 Toughness,
	int32 Dexterity,
	int32 Endurance,
	int32 Athletics,
	int32 RealmTier,
	float& OutPhysiqueFat,
	float& OutPhysiqueMuscle)
{
	const float StrN = FMath::Clamp(Strength / 100.0f, 0.0f, 1.0f);
	const float TghN = FMath::Clamp(Toughness / 100.0f, 0.0f, 1.0f);
	const float DexN = FMath::Clamp(Dexterity / 100.0f, 0.0f, 1.0f);
	const float EndN = FMath::Clamp(Endurance / 100.0f, 0.0f, 1.0f);
	const float AthN = FMath::Clamp(Athletics / 100.0f, 0.0f, 1.0f);
	const float RealmN = FMath::Clamp(RealmTier / 4.0f, 0.0f, 1.0f);

	OutPhysiqueMuscle = FMath::Clamp(StrN * 0.60f + TghN * 0.25f + RealmN * 0.15f, 0.0f, 1.0f);
	const float SignedFat = FMath::Clamp((TghN * 0.35f + EndN * 0.35f - DexN * 0.45f - AthN * 0.45f) * 1.4f, -1.0f, 1.0f);
	OutPhysiqueFat = (SignedFat + 1.0f) * 0.5f;
}

FMurimGeneratedDnaSummary UMurimCharacterRandomizerLibrary::ApplyRandomNpcToInstance(
	UCustomizableObjectInstance* COI,
	AActor* OptionalCharActor,
	const FMurimNpcGenRequest& Request,
	bool bTriggerMeshUpdate)
{
	FMurimGeneratedDnaSummary Out;
	Out.Seed = Request.Seed;
	Out.Chaos = FMath::Clamp(Request.Chaos, 0.25f, 1.50f);

	const UCustomizableObject* CO = COI ? COI->GetCustomizableObject() : nullptr;
	if (!COI || !CO)
	{
		return Out;
	}

	const bool bIsFemale = CO->GetName().Contains(TEXT("Female"), ESearchCase::IgnoreCase);
	Out.Gender = bIsFemale ? TEXT("Female") : TEXT("Male");

	FRandomStream Rng(Request.Seed);

	// Resolve Region (if Any, pick one of the 7 concrete regions deterministically)
	EMurimRegion EffectiveRegion = Request.Region;
	if (EffectiveRegion == EMurimRegion::Any)
	{
		EffectiveRegion = static_cast<EMurimRegion>(Rng.RandRange(1, 7));
	}
	Out.Region = RegionToString(EffectiveRegion);
	Out.Archetype = ArchetypeToString(Request.Archetype);

	const bool bIsElder = (Request.Archetype == EMurimArchetype::AgedElder);
	const float Chaos = Out.Chaos;

	auto SetFloatClamped = [&](const TCHAR* Name, float Value) -> float
	{
		if (!CO->ContainsParameter(Name))
		{
			return Value;
		}
		const FMutableParamUIMetadata UI = CO->GetParameterUIMetadata(Name);
		const float MinV = (UI.MaximumValue > UI.MinimumValue) ? UI.MinimumValue : 0.0f;
		const float MaxV = (UI.MaximumValue > UI.MinimumValue) ? UI.MaximumValue : 1.0f;
		const float C = FMath::Clamp(Value, MinV, MaxV);
		COI->SetFloatParameterSelectedOption(Name, C);
		Out.FloatsApplied++;
		return C;
	};

	auto SetColorSafe = [&](const TCHAR* Name, const FLinearColor& Col)
	{
		if (!CO->ContainsParameter(Name))
		{
			return;
		}
		COI->SetColorParameterSelectedOption(Name, Col);
		Out.ColorsApplied++;
	};

	auto SetEnumSafe = [&](const TCHAR* Name, const FString& Option) -> bool
	{
		if (!CO->ContainsParameter(Name))
		{
			return false;
		}
		const int32 N = CO->GetEnumParameterNumValues(Name);
		for (int32 i = 0; i < N; ++i)
		{
			if (CO->GetEnumParameterValue(Name, i) == Option)
			{
				COI->SetEnumParameterSelectedOption(Name, Option);
				Out.EnumsApplied++;
				return true;
			}
		}
		return false;
	};

	// ------------------------------------------------------------------------
	// 0. Clear previous SubId_*, Scan_*, Sculpt_*, Expr_* cleanly for determinism
	// ------------------------------------------------------------------------
	const int32 TotalParams = CO->GetParameterCount();
	for (int32 i = 0; i < TotalParams; ++i)
	{
		const FString PName = CO->GetParameterName(i);
		if (CO->GetParameterTypeByName(PName) != EMutableParameterType::Float)
		{
			continue;
		}
		if (PName.StartsWith(TEXT("SubId_")) || PName.StartsWith(TEXT("Scan_")) ||
			PName.StartsWith(TEXT("Sculpt_")) || PName.StartsWith(TEXT("Expr_")) ||
			PName.StartsWith(TEXT("EyeBlink")))
		{
			COI->SetFloatParameterSelectedOption(PName, 0.0f);
		}
	}
	if (CO->ContainsParameter(TEXT("Face_Layer1_Mix")))
	{
		COI->SetFloatParameterSelectedOption(TEXT("Face_Layer1_Mix"), 0.0f);
	}
	if (CO->ContainsParameter(TEXT("UseModestyShorts")))
	{
		COI->SetFloatParameterSelectedOption(TEXT("UseModestyShorts"), 1.0f);
	}

	// ------------------------------------------------------------------------
	// 1. Regional SubId pools, SkinTone range & Iris range
	// ------------------------------------------------------------------------
	int32 PrimaryPool = 0;
	int32 SecondaryPool = 1;
	int32 ToneMin = 1, ToneMax = 6, IrisMax = 4;
	bool bNorthernHairPalette = false;

	switch (EffectiveRegion)
	{
	case EMurimRegion::Jiangnan:
		PrimaryPool = 0; // EARef
		SecondaryPool = 1; // EAStr
		ToneMin = 0; ToneMax = 4; IrisMax = 3;
		break;
	case EMurimRegion::CentralPlains:
	case EMurimRegion::Sichuan:
		PrimaryPool = (Rng.GetFraction() < 0.55f) ? 0 : 1; // EARef / EAStr
		SecondaryPool = (PrimaryPool == 0) ? 1 : 2;        // EAStr / Steppe
		ToneMin = 1; ToneMax = 6; IrisMax = 4;
		break;
	case EMurimRegion::NorthernFrostlands:
		PrimaryPool = (Rng.GetFraction() < 0.60f) ? 2 : 4; // Steppe / NEuro
		SecondaryPool = (Rng.GetFraction() < 0.50f) ? 1 : 3; // EAStr / Med
		ToneMin = 0; ToneMax = 7; IrisMax = 8;
		bNorthernHairPalette = true;
		break;
	case EMurimRegion::WesternDesert:
		PrimaryPool = (Rng.GetFraction() < 0.52f) ? 3 : 2; // Med / Steppe
		SecondaryPool = (Rng.GetFraction() < 0.50f) ? 4 : 1; // NEuro / EAStr
		ToneMin = 3; ToneMax = 9; IrisMax = 8;
		bNorthernHairPalette = (Rng.GetFraction() < 0.45f);
		break;
	case EMurimRegion::SouthernJungle:
		PrimaryPool = (Rng.GetFraction() < 0.60f) ? 1 : 2; // EAStr / Steppe
		SecondaryPool = (Rng.GetFraction() < 0.50f) ? 3 : 5; // Med / Afr
		ToneMin = 4; ToneMax = 9; IrisMax = 5;
		break;
	case EMurimRegion::PirateCoast:
	default:
		PrimaryPool = Rng.RandRange(0, 5);
		SecondaryPool = (PrimaryPool + Rng.RandRange(1, 5)) % 6;
		if (PrimaryPool == 5) { ToneMin = 8; ToneMax = 11; IrisMax = 2; }
		else if (PrimaryPool == 4) { ToneMin = 0; ToneMax = 4; IrisMax = 8; bNorthernHairPalette = true; }
		else if (PrimaryPool == 3) { ToneMin = 3; ToneMax = 8; IrisMax = 6; bNorthernHairPalette = true; }
		else { ToneMin = 1; ToneMax = 7; IrisMax = 5; }
		break;
	}

	// ------------------------------------------------------------------------
	// 2. Convex 1-way or 2-way SubId_* blend (strict Sum <= 1.0)
	// ------------------------------------------------------------------------
	const int32 PrimaryIdx = bIsElder ? 3 : Rng.RandRange(0, 3);
	const int32 SecondaryIdx = Rng.RandRange(0, 3);
	const TCHAR* PrimarySub = MurimRandInternal::GSubIdPools[PrimaryPool][PrimaryIdx];
	const TCHAR* SecondarySub = MurimRandInternal::GSubIdPools[SecondaryPool][SecondaryIdx];

	float PrimaryW = Rng.FRandRange(0.58f, 0.92f);
	float SecondaryW = 0.0f;
	if (FCString::Strcmp(PrimarySub, SecondarySub) != 0 && Rng.GetFraction() < 0.72f)
	{
		SecondaryW = FMath::Min(1.0f - PrimaryW, Rng.FRandRange(0.12f, 0.40f));
	}
	const float SubSum = PrimaryW + SecondaryW;
	if (SubSum > 1.0f)
	{
		PrimaryW /= SubSum;
		SecondaryW /= SubSum;
	}
	SetFloatClamped(PrimarySub, PrimaryW);
	Out.PrimaryHeritage = FString(PrimarySub).Replace(TEXT("SubId_"), TEXT(""));
	Out.PrimaryWeight = PrimaryW;
	if (SecondaryW > 0.02f)
	{
		SetFloatClamped(SecondarySub, SecondaryW);
		Out.SecondaryHeritage = FString(SecondarySub).Replace(TEXT("SubId_"), TEXT(""));
		Out.SecondaryWeight = SecondaryW;
	}

	// ------------------------------------------------------------------------
	// 3. 14 Bimodal Sculpt_* offsets + Face_Asymmetry
	// ------------------------------------------------------------------------
	TMap<FString, float> SculptMap;
	for (int32 i = 0; i < 14; ++i)
	{
		float Val = 0.0f;
		if (Rng.GetFraction() < 0.78f)
		{
			const float Sign = (Rng.GetFraction() < 0.5f) ? -1.0f : 1.0f;
			const float Mag = Rng.FRandRange(0.10f, 0.42f) * Chaos;
			Val = FMath::Clamp(Sign * Mag, -0.50f, 0.60f);
		}
		SculptMap.Add(MurimRandInternal::GSculptMorphs[i], Val);
	}
	const float Asym = FMath::Clamp(Rng.FRandRange(0.05f, 0.45f) * Chaos, 0.0f, 0.55f);
	SetFloatClamped(TEXT("Face_Asymmetry"), Asym);

	// ------------------------------------------------------------------------
	// 4. Archetype-Driven Physique, Height, Age, Scars, Stubble
	// ------------------------------------------------------------------------
	float PFat = 0.5f, PMus = 0.35f, HScale = 1.0f, AgeW = 0.1f, ScarW = 0.0f, StubbleW = 0.0f;

	switch (Request.Archetype)
	{
	case EMurimArchetype::IronBodyBrute:
		PFat = bIsFemale ? Rng.FRandRange(0.52f, 0.78f) : Rng.FRandRange(0.60f, 0.92f);
		PMus = bIsFemale ? Rng.FRandRange(0.60f, 0.92f) : Rng.FRandRange(0.75f, 1.00f);
		HScale = Rng.FRandRange(1.02f, 1.07f);
		AgeW = Rng.FRandRange(0.18f, 0.48f);
		ScarW = Rng.FRandRange(0.35f, 0.85f);
		StubbleW = bIsFemale ? 0.0f : Rng.FRandRange(0.25f, 0.68f);
		break;
	case EMurimArchetype::SwiftAssassin:
		PFat = Rng.FRandRange(0.10f, 0.42f);
		PMus = Rng.FRandRange(0.28f, 0.68f);
		HScale = Rng.FRandRange(0.94f, 1.02f);
		AgeW = Rng.FRandRange(0.00f, 0.28f);
		ScarW = (Rng.GetFraction() < 0.45f) ? Rng.FRandRange(0.12f, 0.42f) : 0.0f;
		StubbleW = bIsFemale ? 0.0f : Rng.FRandRange(0.00f, 0.22f);
		break;
	case EMurimArchetype::Scholar:
		PFat = Rng.FRandRange(0.16f, 0.48f);
		PMus = Rng.FRandRange(0.05f, 0.32f);
		HScale = Rng.FRandRange(0.95f, 1.03f);
		AgeW = Rng.FRandRange(0.02f, 0.38f);
		ScarW = 0.0f;
		StubbleW = bIsFemale ? 0.0f : ((Rng.GetFraction() < 0.25f) ? Rng.FRandRange(0.05f, 0.22f) : 0.0f);
		break;
	case EMurimArchetype::AgedElder:
		PFat = Rng.FRandRange(0.24f, 0.68f);
		PMus = Rng.FRandRange(0.12f, 0.52f);
		HScale = Rng.FRandRange(0.95f, 1.02f);
		AgeW = Rng.FRandRange(0.68f, 0.98f);
		ScarW = (Rng.GetFraction() < 0.50f) ? Rng.FRandRange(0.12f, 0.55f) : 0.0f;
		StubbleW = bIsFemale ? 0.0f : Rng.FRandRange(0.10f, 0.40f);
		break;
	case EMurimArchetype::SectDisciple:
	default:
		PFat = Rng.FRandRange(0.26f, 0.66f);
		PMus = Rng.FRandRange(0.22f, 0.72f);
		HScale = Rng.FRandRange(0.96f, 1.04f);
		AgeW = Rng.FRandRange(0.00f, 0.32f);
		ScarW = (Rng.GetFraction() < 0.28f) ? Rng.FRandRange(0.12f, 0.38f) : 0.0f;
		StubbleW = bIsFemale ? 0.0f : ((Rng.GetFraction() < 0.40f) ? Rng.FRandRange(0.08f, 0.35f) : 0.0f);
		break;
	}

	Out.PhysiqueFat = PFat;
	Out.PhysiqueMuscle = PMus;
	Out.HeightScale = FMath::Clamp(HScale, 0.92f, 1.08f);
	const float BaseHeightCm = bIsFemale ? 168.3f : 180.0f;
	Out.HeightCm = FMath::RoundToFloat(BaseHeightCm * Out.HeightScale * 10.0f) / 10.0f;
	Out.AgeWeight = AgeW;
	Out.AgeStage = MurimRandInternal::AgeStageLabel(AgeW);

	// Apply 2-Stat Physique (body + neck-sync + base Face_Fat/Face_Gaunt)
	UMurimMutableTestLibrary::SetMurimPhysiqueOnInstance(COI, PFat, PMus, false, true);
	const FMurimPhysiqueMorphWeights PhysW = UMurimMutableTestLibrary::ComputeMurimPhysiqueWeights(PFat, PMus);

	// Apply Height Scale on Character Actor if supplied
	if (OptionalCharActor)
	{
		OptionalCharActor->SetActorScale3D(FVector(Out.HeightScale));
		TArray<USkeletalMeshComponent*> Skels;
		OptionalCharActor->GetComponents<USkeletalMeshComponent>(Skels);
		for (USkeletalMeshComponent* SK : Skels)
		{
			if (SK)
			{
				SK->ForceClothNextUpdateTeleportAndReset();
			}
		}
	}

	// ------------------------------------------------------------------------
	// 5. Elder75 Hybrid Age Profile (additive with Sculpt_* & Physique Face_Gaunt)
	// ------------------------------------------------------------------------
	const float Smooth22 = FMath::SmoothStep(0.22f, 1.0f, AgeW);
	const float Smooth28 = FMath::SmoothStep(0.28f, 1.0f, AgeW);
	const float Smooth35 = FMath::SmoothStep(0.35f, 1.0f, AgeW);
	const float Smooth40 = FMath::SmoothStep(0.40f, 1.0f, AgeW);
	const float Smooth55 = FMath::SmoothStep(0.55f, 1.0f, AgeW);
	const float FatGauntDamp = 1.0f - FMath::Clamp((PFat - 0.5f) * 2.0f, 0.0f, 1.0f) * 0.45f;

	const float SaltPepper = FMath::Clamp(Smooth28 * 0.94f + (bIsElder ? Rng.FRandRange(0.0f, 0.08f) : 0.0f), 0.0f, 1.0f);
	const float ScleraWear = FMath::Clamp(FMath::Pow(AgeW, 1.15f) * 0.58f, 0.0f, 1.0f);
	const float ScleraVeins = FMath::Clamp(0.15f + Smooth28 * 0.32f, 0.0f, 1.0f);
	const float LimbalRing = FMath::Lerp(0.68f, 0.24f, Smooth22);
	const float AgeGauntAdd = Smooth22 * 0.52f * FatGauntDamp;

	SculptMap[TEXT("Sculpt_LipFullness")] = FMath::Clamp(SculptMap[TEXT("Sculpt_LipFullness")] - 0.32f * Smooth28, -0.60f, 0.60f);
	SculptMap[TEXT("Sculpt_EarSize")]     = FMath::Clamp(SculptMap[TEXT("Sculpt_EarSize")]     + 0.20f * Smooth35, -0.50f, 0.60f);
	SculptMap[TEXT("Sculpt_NoseLength")]  = FMath::Clamp(SculptMap[TEXT("Sculpt_NoseLength")]  + 0.14f * Smooth35, -0.50f, 0.60f);
	SculptMap[TEXT("Sculpt_EyeSize")]     = FMath::Clamp(SculptMap[TEXT("Sculpt_EyeSize")]     - 0.12f * Smooth40, -0.50f, 0.60f);

	for (const TPair<FString, float>& KV : SculptMap)
	{
		SetFloatClamped(*KV.Key, KV.Value);
	}
	SetFloatClamped(TEXT("Face_Gaunt"), PhysW.FaceGaunt + AgeGauntAdd);
	SetFloatClamped(TEXT("EyeBlink"), 0.08f * Smooth55);

	// ------------------------------------------------------------------------
	// 6. Skin Tone, Complexion8, Wrinkle4, Scars, Stubble
	// ------------------------------------------------------------------------
	const int32 ToneIdx = Rng.RandRange(ToneMin, ToneMax);
	const MurimRandInternal::FSkinToneEntry& Tone = MurimRandInternal::GSkinTones[ToneIdx];
	const float Melanin = FMath::Clamp(Tone.BaseMelanin + Rng.FRandRange(-0.03f, 0.04f), 0.0f, 0.92f);
	Out.Melanin = Melanin;

	SetColorSafe(TEXT("SkinTintRGB"), Tone.Tint);
	SetFloatClamped(TEXT("Melanin"), Melanin);
	SetFloatClamped(TEXT("AgeWeight"), AgeW);
	SetFloatClamped(TEXT("AgeNormalStrength"), Rng.FRandRange(0.72f, 0.94f));
	SetFloatClamped(TEXT("SkinRoughness"), Rng.FRandRange(0.44f, 0.54f));
	SetFloatClamped(TEXT("ScarIntensity"), ScarW);
	SetFloatClamped(TEXT("StubbleIntensity"), StubbleW);
	SetFloatClamped(TEXT("SaltPepper_Mix"), SaltPepper);

	const int32 CompIdx = Rng.RandRange(0, 7);
	Out.ComplexionIndex = CompIdx;
	SetFloatClamped(TEXT("FaceSkinIndex"), static_cast<float>(CompIdx));
	SetFloatClamped(TEXT("FaceSkinMix"), (Rng.GetFraction() < 0.10f) ? 0.0f : Rng.FRandRange(0.75f, 1.0f));

	int32 WrkStyle = Rng.RandRange(0, 3);
	if (Request.Archetype == EMurimArchetype::Scholar)
	{
		WrkStyle = (Rng.GetFraction() < 0.65f) ? 3 : 0; // Gentle Mature / Balanced
	}
	else if (Request.Archetype == EMurimArchetype::IronBodyBrute)
	{
		WrkStyle = (Rng.GetFraction() < 0.65f) ? 1 : 2; // Weathered Sage / Deep Laugh
	}
	Out.WrinkleStyle = WrkStyle;
	SetFloatClamped(TEXT("WrinkleStyle"), static_cast<float>(WrkStyle));

	// ------------------------------------------------------------------------
	// 7. Eyes (Iris9 + Regional Color + Age Wear/Veins)
	// ------------------------------------------------------------------------
	const int32 IrisColIdx = (Rng.GetFraction() < 0.06f) ? 9 : Rng.RandRange(0, IrisMax); // Rare Jade Mist mystic
	SetColorSafe(TEXT("IrisColor"), MurimRandInternal::GIrisColors[IrisColIdx]);
	SetColorSafe(TEXT("ScleraColor"), FLinearColor(0.92f, 0.89f, 0.86f, 1.0f));
	SetFloatClamped(TEXT("IrisRadiusUV"), Rng.FRandRange(0.152f, 0.174f));
	SetFloatClamped(TEXT("PupilScale"), Rng.FRandRange(0.28f, 0.42f));
	SetFloatClamped(TEXT("LimbalRing"), LimbalRing);
	SetFloatClamped(TEXT("ScleraWear"), ScleraWear);
	SetFloatClamped(TEXT("ScleraVeins"), ScleraVeins);

	int32 IrisPattern = (Rng.GetFraction() < 0.88f) ? Rng.RandRange(0, 6) : Rng.RandRange(7, 8);
	Out.IrisStyle = IrisPattern;
	SetFloatClamped(TEXT("IrisStyle"), static_cast<float>(IrisPattern));

	// ------------------------------------------------------------------------
	// 8. Paket 2 Details (Tattoos, Freckles, Male Body Hair, Female Makeup)
	// ------------------------------------------------------------------------
	if (Request.bIncludeDetails)
	{
		float BodyTatProb = 0.18f;
		if (Request.Archetype == EMurimArchetype::IronBodyBrute) BodyTatProb = 0.55f;
		else if (Request.Archetype == EMurimArchetype::SwiftAssassin) BodyTatProb = 0.34f;
		else if (Request.Archetype == EMurimArchetype::Scholar) BodyTatProb = 0.04f;
		else if (bIsElder) BodyTatProb = 0.14f;
		if (EffectiveRegion == EMurimRegion::PirateCoast || EffectiveRegion == EMurimRegion::SouthernJungle)
		{
			BodyTatProb = FMath::Min(0.75f, BodyTatProb + 0.18f);
		}

		const int32 BodyTat = (Rng.GetFraction() < BodyTatProb) ? Rng.RandRange(1, 8) : 0;
		Out.BodyTattooStyle = BodyTat;
		SetFloatClamped(TEXT("BodyTattooStyle"), static_cast<float>(BodyTat));
		SetFloatClamped(TEXT("BodyTattooOpacity"), Rng.FRandRange(0.72f, 0.92f));

		float FaceTatProb = 0.10f;
		if (Request.Archetype == EMurimArchetype::SwiftAssassin) FaceTatProb = 0.22f;
		else if (bIsFemale && (EffectiveRegion == EMurimRegion::Jiangnan || Request.Archetype == EMurimArchetype::Scholar)) FaceTatProb = 0.24f;
		int32 FaceTat = 0;
		if (Rng.GetFraction() < FaceTatProb)
		{
			if (bIsFemale && Rng.GetFraction() < 0.65f) FaceTat = 1; // Forehead Lotus (Huadian)
			else if (Request.Archetype == EMurimArchetype::SwiftAssassin) FaceTat = 4; // Eye Wing Marks
			else FaceTat = Rng.RandRange(1, 4);
		}
		Out.FaceTattooStyle = FaceTat;
		SetFloatClamped(TEXT("FaceTattooStyle"), static_cast<float>(FaceTat));
		SetFloatClamped(TEXT("FaceTattooOpacity"), Rng.FRandRange(0.70f, 0.90f));

		// Coherent Ink Color (crimson/gold for Female Huadian; classic charcoal/indigo for body tattoos)
		FLinearColor InkCol = MurimRandInternal::SRGBHexToLinear(0x2E, 0x3D, 0x47);
		if (FaceTat == 1 && BodyTat == 0 && bIsFemale)
		{
			InkCol = (Rng.GetFraction() < 0.72f)
				? MurimRandInternal::SRGBHexToLinear(0x9E, 0x20, 0x26)
				: MurimRandInternal::SRGBHexToLinear(0xC4, 0x9A, 0x38);
		}
		else
		{
			const float Ir = Rng.GetFraction();
			if (Ir < 0.48f) InkCol = MurimRandInternal::SRGBHexToLinear(0x2E, 0x3D, 0x47);
			else if (Ir < 0.80f) InkCol = MurimRandInternal::SRGBHexToLinear(0x1A, 0x1C, 0x20);
			else if (Ir < 0.92f) InkCol = MurimRandInternal::SRGBHexToLinear(0x8C, 0x1F, 0x24);
			else InkCol = MurimRandInternal::SRGBHexToLinear(0x22, 0x5C, 0x4B);
		}
		SetColorSafe(TEXT("TattooInkColor"), InkCol);

		// Freckles
		float FreckleProb = 0.16f;
		if (EffectiveRegion == EMurimRegion::NorthernFrostlands || EffectiveRegion == EMurimRegion::WesternDesert || EffectiveRegion == EMurimRegion::PirateCoast)
		{
			FreckleProb = 0.34f;
		}
		const float FreckleInt = (Rng.GetFraction() < FreckleProb) ? Rng.FRandRange(0.24f, 0.65f) : 0.0f;
		SetFloatClamped(TEXT("FrecklesStyle"), static_cast<float>(Rng.RandRange(0, 3)));
		SetFloatClamped(TEXT("FrecklesIntensity"), FreckleInt);

		// Male Body Hair
		if (!bIsFemale)
		{
			float BhProb = 0.38f;
			if (Request.Archetype == EMurimArchetype::IronBodyBrute) BhProb = 0.72f;
			else if (Request.Archetype == EMurimArchetype::Scholar) BhProb = 0.15f;
			if (EffectiveRegion == EMurimRegion::Jiangnan) BhProb *= 0.60f;
			else if (EffectiveRegion == EMurimRegion::NorthernFrostlands || EffectiveRegion == EMurimRegion::WesternDesert) BhProb = FMath::Min(0.85f, BhProb + 0.22f);

			const float BhInt = (Rng.GetFraction() < BhProb) ? Rng.FRandRange(0.25f, 0.78f) : 0.0f;
			SetFloatClamped(TEXT("BodyHairStyle"), static_cast<float>(Rng.RandRange(0, 4)));
			SetFloatClamped(TEXT("BodyHairIntensity"), BhInt);
		}
		else
		{
			// Female Makeup Suite (Archetype-coherent)
			float Lip = 0.0f, Blu = 0.0f, Shd = 0.0f, Lin = 0.0f;
			FLinearColor LipC = MurimRandInternal::SRGBHexToLinear(0xAD, 0x43, 0x4E);
			FLinearColor BluC = MurimRandInternal::SRGBHexToLinear(0xD6, 0x6B, 0x6B);
			FLinearColor ShdC = MurimRandInternal::SRGBHexToLinear(0x5E, 0x3D, 0x44);
			FLinearColor LinC = MurimRandInternal::SRGBHexToLinear(0x1A, 0x1A, 0x1F);

			const float MkRoll = Rng.GetFraction();
			if (!bIsElder && Request.Archetype != EMurimArchetype::IronBodyBrute && MkRoll < 0.62f)
			{
				if (Request.Archetype == EMurimArchetype::SwiftAssassin)
				{
					Lip = Rng.FRandRange(0.35f, 0.65f); LipC = MurimRandInternal::SRGBHexToLinear(0x7A, 0x30, 0x3A);
					Blu = Rng.FRandRange(0.10f, 0.25f);
					Shd = Rng.FRandRange(0.45f, 0.72f); ShdC = MurimRandInternal::SRGBHexToLinear(0x2D, 0x28, 0x34);
					Lin = Rng.FRandRange(0.65f, 0.92f);
				}
				else if (Request.Archetype == EMurimArchetype::Scholar || EffectiveRegion == EMurimRegion::Jiangnan)
				{
					Lip = Rng.FRandRange(0.40f, 0.75f); LipC = (Rng.GetFraction() < 0.5f)
						? MurimRandInternal::SRGBHexToLinear(0xC4, 0x68, 0x68)
						: MurimRandInternal::SRGBHexToLinear(0x8F, 0x1D, 0x28);
					Blu = Rng.FRandRange(0.25f, 0.48f); BluC = MurimRandInternal::SRGBHexToLinear(0xDB, 0x8A, 0x74);
					Shd = Rng.FRandRange(0.22f, 0.48f); ShdC = MurimRandInternal::SRGBHexToLinear(0x6E, 0x46, 0x38);
					Lin = Rng.FRandRange(0.38f, 0.75f); LinC = MurimRandInternal::SRGBHexToLinear(0x3B, 0x27, 0x20);
				}
				else
				{
					Lip = Rng.FRandRange(0.25f, 0.55f);
					Blu = Rng.FRandRange(0.15f, 0.35f);
					Shd = Rng.FRandRange(0.15f, 0.42f);
					Lin = Rng.FRandRange(0.30f, 0.68f);
				}
			}
			SetFloatClamped(TEXT("LipstickIntensity"), Lip);
			SetFloatClamped(TEXT("BlushIntensity"), Blu);
			SetFloatClamped(TEXT("EyeshadowIntensity"), Shd);
			SetFloatClamped(TEXT("EyelinerIntensity"), Lin);
			SetColorSafe(TEXT("LipstickColor"), LipC);
			SetColorSafe(TEXT("BlushColor"), BluC);
			SetColorSafe(TEXT("EyeshadowColor"), ShdC);
			SetColorSafe(TEXT("EyelinerColor"), LinC);
		}
	}

	// ------------------------------------------------------------------------
	// 9. Coherent Grooms (HairStyle, EyebrowsStyle, Male Beard/Mustache) & Hair Tint
	// ------------------------------------------------------------------------
	if (Request.bIncludeGrooms)
	{
		auto PickEnumFiltered = [&](const TCHAR* ParamName, bool bAllowNone, const TCHAR* PreferredSubstr) -> FString
		{
			if (!CO->ContainsParameter(ParamName))
			{
				return FString();
			}
			const int32 N = CO->GetEnumParameterNumValues(ParamName);
			TArray<FString> NonNone;
			TArray<FString> Preferred;
			for (int32 i = 0; i < N; ++i)
			{
				const FString Opt = CO->GetEnumParameterValue(ParamName, i);
				if (Opt.Equals(TEXT("None"), ESearchCase::IgnoreCase))
				{
					continue;
				}
				NonNone.Add(Opt);
				if (PreferredSubstr && Opt.Contains(PreferredSubstr, ESearchCase::IgnoreCase))
				{
					Preferred.Add(Opt);
				}
			}
			FString Pick = TEXT("None");
			if (!bAllowNone || Rng.GetFraction() > 0.12f)
			{
				if (Preferred.Num() > 0 && Rng.GetFraction() < 0.65f)
				{
					Pick = Preferred[Rng.RandRange(0, Preferred.Num() - 1)];
				}
				else if (NonNone.Num() > 0)
				{
					Pick = NonNone[Rng.RandRange(0, NonNone.Num() - 1)];
				}
			}
			SetEnumSafe(ParamName, Pick);
			return Pick;
		};

		const bool bAllowBald = !bIsFemale && (Request.Archetype == EMurimArchetype::IronBodyBrute || bIsElder);
		const TCHAR* HairPref = (Request.Archetype == EMurimArchetype::SectDisciple || Request.Archetype == EMurimArchetype::Scholar)
			? TEXT("Ponytail") : nullptr;
		Out.HairStyle = PickEnumFiltered(TEXT("HairStyle"), bAllowBald, HairPref);
		Out.EyebrowsStyle = PickEnumFiltered(TEXT("EyebrowsStyle"), false, nullptr);

		if (!bIsFemale)
		{
			float BeardProb = 0.35f;
			if (bIsElder) BeardProb = 0.82f;
			else if (Request.Archetype == EMurimArchetype::IronBodyBrute) BeardProb = 0.70f;
			else if (Request.Archetype == EMurimArchetype::SwiftAssassin) BeardProb = 0.18f;
			else if (Request.Archetype == EMurimArchetype::Scholar) BeardProb = 0.25f;

			if (Rng.GetFraction() < BeardProb)
			{
				const TCHAR* BeardPref = bIsElder ? TEXT("_L_") : (Request.Archetype == EMurimArchetype::IronBodyBrute ? TEXT("WARRIOR") : nullptr);
				Out.BeardStyle = PickEnumFiltered(TEXT("BeardStyle"), false, BeardPref);
				if (Rng.GetFraction() < 0.55f)
				{
					PickEnumFiltered(TEXT("MustacheStyle"), false, nullptr);
				}
				else
				{
					SetEnumSafe(TEXT("MustacheStyle"), TEXT("None"));
				}
			}
			else
			{
				SetEnumSafe(TEXT("BeardStyle"), TEXT("None"));
				Out.BeardStyle = TEXT("None");
				if (Rng.GetFraction() < 0.18f)
				{
					PickEnumFiltered(TEXT("MustacheStyle"), false, nullptr);
				}
				else
				{
					SetEnumSafe(TEXT("MustacheStyle"), TEXT("None"));
				}
			}
		}

		// Regional Hair Tint
		const FLinearColor HairTint = bNorthernHairPalette
			? MurimRandInternal::GHairNorthernPalette[Rng.RandRange(0, 4)]
			: MurimRandInternal::GHairDarkPalette[Rng.RandRange(0, 3)];
		SetColorSafe(TEXT("Hair_Tint_RGB"), HairTint);
		SetColorSafe(TEXT("SaltPepper_Tint_RGB"), FLinearColor(0.55f, 0.56f, 0.60f, 1.0f));
	}

	// ------------------------------------------------------------------------
	// 10. Optional Outfit & Wuxia Dye Randomization (only if bIncludeOutfit)
	// ------------------------------------------------------------------------
	if (Request.bIncludeOutfit)
	{
		const bool bWearHood = (Request.Archetype == EMurimArchetype::SwiftAssassin) && (Rng.GetFraction() < 0.35f);
		SetEnumSafe(TEXT("Outfit_Head"), bWearHood ? TEXT("CrimsonAssassin") : TEXT("None"));
		SetEnumSafe(TEXT("Outfit_Torso"), TEXT("CrimsonAssassin"));
		SetEnumSafe(TEXT("Outfit_Hands"), (Rng.GetFraction() < 0.80f) ? TEXT("CrimsonAssassin") : TEXT("None"));
		SetEnumSafe(TEXT("Outfit_Legs"), TEXT("CrimsonAssassin"));
		SetEnumSafe(TEXT("Outfit_Feet"), TEXT("CrimsonAssassin"));

		static const FLinearColor GDyePalettes[5][3] =
		{
			{ MurimRandInternal::SRGBHexToLinear(0x2A, 0x8E, 0xA0), MurimRandInternal::SRGBHexToLinear(0xE8, 0xBC, 0x42), MurimRandInternal::SRGBHexToLinear(0x28, 0x28, 0x34) }, // Imperial Jade
			{ MurimRandInternal::SRGBHexToLinear(0xC8, 0x9B, 0x32), MurimRandInternal::SRGBHexToLinear(0x54, 0x22, 0x20), MurimRandInternal::SRGBHexToLinear(0x20, 0x1E, 0x24) }, // Sovereign Gold
			{ MurimRandInternal::SRGBHexToLinear(0x28, 0x2A, 0x32), MurimRandInternal::SRGBHexToLinear(0x9E, 0x24, 0x28), MurimRandInternal::SRGBHexToLinear(0xC9, 0xA6, 0x48) }, // Obsidian Crimson
			{ MurimRandInternal::SRGBHexToLinear(0x68, 0x3C, 0x94), MurimRandInternal::SRGBHexToLinear(0xD4, 0xB4, 0x68), MurimRandInternal::SRGBHexToLinear(0x24, 0x20, 0x2C) }, // Shadow Amethyst
			{ MurimRandInternal::SRGBHexToLinear(0x3A, 0x78, 0x4C), MurimRandInternal::SRGBHexToLinear(0xCC, 0xB2, 0x76), MurimRandInternal::SRGBHexToLinear(0x2A, 0x26, 0x22) }, // Bamboo Grove
		};
		if (Rng.GetFraction() < 0.82f)
		{
			const int32 Pal = Rng.RandRange(0, 4);
			SetFloatClamped(TEXT("DyeStrength"), 1.0f);
			SetColorSafe(TEXT("DyePrimaryRGB"), GDyePalettes[Pal][0]);
			SetColorSafe(TEXT("DyeSecondaryRGB"), GDyePalettes[Pal][1]);
			SetColorSafe(TEXT("DyeAccentRGB"), GDyePalettes[Pal][2]);
		}
		else
		{
			SetFloatClamped(TEXT("DyeStrength"), 0.0f);
		}
	}

	// ------------------------------------------------------------------------
	// 11. Invariant Self-Check & Atomic Mesh Update
	// ------------------------------------------------------------------------
	const float BodyVolSum = PhysW.BodySkinny + PhysW.BodyFat + PhysW.BodyHeroic + PhysW.BodyBulky;
	Out.bInvariantsPassed =
		(PrimaryW + SecondaryW <= 1.001f) &&
		(BodyVolSum <= 1.001f) &&
		(Out.HeightScale >= 0.92f && Out.HeightScale <= 1.08f) &&
		!(PhysW.BodySkinny > 0.0f && (PhysW.BodyFat > 0.0f || PhysW.BodyBulky > 0.0f));

	if (bTriggerMeshUpdate)
	{
		COI->UpdateSkeletalMeshAsync(true, true);
	}
	return Out;
}

FString UMurimCharacterRandomizerLibrary::BuildDnaSummaryJson(const FMurimGeneratedDnaSummary& S)
{
	TSharedRef<FJsonObject> Obj = MakeShared<FJsonObject>();
	Obj->SetNumberField(TEXT("seed"), S.Seed);
	Obj->SetStringField(TEXT("gender"), S.Gender);
	Obj->SetStringField(TEXT("region"), S.Region);
	Obj->SetStringField(TEXT("archetype"), S.Archetype);
	Obj->SetNumberField(TEXT("chaos"), S.Chaos);
	Obj->SetNumberField(TEXT("heightScale"), S.HeightScale);
	Obj->SetNumberField(TEXT("heightCm"), S.HeightCm);
	Obj->SetNumberField(TEXT("ageWeight"), S.AgeWeight);
	Obj->SetStringField(TEXT("ageStage"), S.AgeStage);
	Obj->SetNumberField(TEXT("physiqueFat"), S.PhysiqueFat);
	Obj->SetNumberField(TEXT("physiqueMuscle"), S.PhysiqueMuscle);
	Obj->SetNumberField(TEXT("melanin"), S.Melanin);
	Obj->SetStringField(TEXT("primaryHeritage"), S.PrimaryHeritage);
	Obj->SetNumberField(TEXT("primaryWeight"), S.PrimaryWeight);
	Obj->SetStringField(TEXT("secondaryHeritage"), S.SecondaryHeritage);
	Obj->SetNumberField(TEXT("secondaryWeight"), S.SecondaryWeight);
	Obj->SetNumberField(TEXT("complexionIndex"), S.ComplexionIndex);
	Obj->SetNumberField(TEXT("wrinkleStyle"), S.WrinkleStyle);
	Obj->SetNumberField(TEXT("irisStyle"), S.IrisStyle);
	Obj->SetNumberField(TEXT("bodyTattooStyle"), S.BodyTattooStyle);
	Obj->SetNumberField(TEXT("faceTattooStyle"), S.FaceTattooStyle);
	Obj->SetStringField(TEXT("hairStyle"), S.HairStyle);
	Obj->SetStringField(TEXT("beardStyle"), S.BeardStyle);
	Obj->SetStringField(TEXT("eyebrowsStyle"), S.EyebrowsStyle);
	Obj->SetNumberField(TEXT("floatsApplied"), S.FloatsApplied);
	Obj->SetNumberField(TEXT("colorsApplied"), S.ColorsApplied);
	Obj->SetNumberField(TEXT("enumsApplied"), S.EnumsApplied);
	Obj->SetBoolField(TEXT("invariantsPassed"), S.bInvariantsPassed);

	FString Out;
	TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer =
		TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out);
	FJsonSerializer::Serialize(Obj, Writer);
	return Out;
}

EMurimRegion UMurimCharacterRandomizerLibrary::ParseRegion(const FString& RegionName)
{
	if (RegionName.Equals(TEXT("Jiangnan"), ESearchCase::IgnoreCase)) return EMurimRegion::Jiangnan;
	if (RegionName.Equals(TEXT("CentralPlains"), ESearchCase::IgnoreCase)) return EMurimRegion::CentralPlains;
	if (RegionName.Equals(TEXT("Sichuan"), ESearchCase::IgnoreCase)) return EMurimRegion::Sichuan;
	if (RegionName.Equals(TEXT("NorthernFrostlands"), ESearchCase::IgnoreCase)) return EMurimRegion::NorthernFrostlands;
	if (RegionName.Equals(TEXT("WesternDesert"), ESearchCase::IgnoreCase)) return EMurimRegion::WesternDesert;
	if (RegionName.Equals(TEXT("SouthernJungle"), ESearchCase::IgnoreCase)) return EMurimRegion::SouthernJungle;
	if (RegionName.Equals(TEXT("PirateCoast"), ESearchCase::IgnoreCase)) return EMurimRegion::PirateCoast;
	return EMurimRegion::Any;
}

FString UMurimCharacterRandomizerLibrary::RegionToString(EMurimRegion Region)
{
	switch (Region)
	{
	case EMurimRegion::Jiangnan:           return TEXT("Jiangnan");
	case EMurimRegion::CentralPlains:      return TEXT("CentralPlains");
	case EMurimRegion::Sichuan:            return TEXT("Sichuan");
	case EMurimRegion::NorthernFrostlands: return TEXT("NorthernFrostlands");
	case EMurimRegion::WesternDesert:      return TEXT("WesternDesert");
	case EMurimRegion::SouthernJungle:     return TEXT("SouthernJungle");
	case EMurimRegion::PirateCoast:        return TEXT("PirateCoast");
	case EMurimRegion::Any:
	default:                               return TEXT("Any");
	}
}

EMurimArchetype UMurimCharacterRandomizerLibrary::ParseArchetype(const FString& ArchetypeName)
{
	if (ArchetypeName.Equals(TEXT("IronBodyBrute"), ESearchCase::IgnoreCase)) return EMurimArchetype::IronBodyBrute;
	if (ArchetypeName.Equals(TEXT("SwiftAssassin"), ESearchCase::IgnoreCase)) return EMurimArchetype::SwiftAssassin;
	if (ArchetypeName.Equals(TEXT("Scholar"), ESearchCase::IgnoreCase)) return EMurimArchetype::Scholar;
	if (ArchetypeName.Equals(TEXT("AgedElder"), ESearchCase::IgnoreCase)) return EMurimArchetype::AgedElder;
	return EMurimArchetype::SectDisciple;
}

FString UMurimCharacterRandomizerLibrary::ArchetypeToString(EMurimArchetype Archetype)
{
	switch (Archetype)
	{
	case EMurimArchetype::IronBodyBrute: return TEXT("IronBodyBrute");
	case EMurimArchetype::SwiftAssassin: return TEXT("SwiftAssassin");
	case EMurimArchetype::Scholar:       return TEXT("Scholar");
	case EMurimArchetype::AgedElder:     return TEXT("AgedElder");
	case EMurimArchetype::SectDisciple:
	default:                             return TEXT("SectDisciple");
	}
}

EMurimGenderChoice UMurimCharacterRandomizerLibrary::ParseGenderChoice(const FString& GenderName)
{
	if (GenderName.Equals(TEXT("Male"), ESearchCase::IgnoreCase)) return EMurimGenderChoice::Male;
	if (GenderName.Equals(TEXT("Female"), ESearchCase::IgnoreCase)) return EMurimGenderChoice::Female;
	if (GenderName.Equals(TEXT("Any"), ESearchCase::IgnoreCase)) return EMurimGenderChoice::Any;
	return EMurimGenderChoice::KeepCurrent;
}
