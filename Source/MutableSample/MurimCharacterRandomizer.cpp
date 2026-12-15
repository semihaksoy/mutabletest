// Copyright MurimSim. UE 5.9 Native Deterministic Regional & Archetype Character Randomizer (Paket 3).

#include "MurimCharacterRandomizer.h"

#include "MurimCharacterRandomizerInternal.h"
#include "MurimMutableTestLibrary.h"

#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"
#include "MuCO/CustomizableObject.h"
#include "MuCO/CustomizableObjectInstance.h"
#include "MuCO/CustomizableObjectParameterTypeDefinitions.h"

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
	using namespace MurimRandInternal;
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

	EMurimRegion EffectiveRegion = Request.Region;
	if (EffectiveRegion == EMurimRegion::Any)
	{
		EffectiveRegion = static_cast<EMurimRegion>(Rng.RandRange(1, 7));
	}
	Out.Region = RegionToString(EffectiveRegion);
	Out.Archetype = ArchetypeToString(Request.Archetype);

	const bool bIsElder = (Request.Archetype == EMurimArchetype::AgedElder);
	const float Chaos = Out.Chaos;

	// 0. Clear previous SubId_*, Scan_*, Sculpt_*, Expr_* cleanly for determinism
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

	// 1. Regional SubId pools, SkinTone range & Iris range
	int32 PrimaryPool = 0, SecondaryPool = 1, ToneMin = 1, ToneMax = 6, IrisMax = 4;
	bool bNorthernHairPalette = false;

	switch (EffectiveRegion)
	{
	case EMurimRegion::Jiangnan:
		PrimaryPool = 0; SecondaryPool = 1; ToneMin = 0; ToneMax = 4; IrisMax = 3;
		break;
	case EMurimRegion::CentralPlains:
	case EMurimRegion::Sichuan:
		PrimaryPool = (Rng.GetFraction() < 0.55f) ? 0 : 1;
		SecondaryPool = (PrimaryPool == 0) ? 1 : 2;
		ToneMin = 1; ToneMax = 6; IrisMax = 4;
		break;
	case EMurimRegion::NorthernFrostlands:
		PrimaryPool = (Rng.GetFraction() < 0.60f) ? 2 : 4;
		SecondaryPool = (Rng.GetFraction() < 0.50f) ? 1 : 3;
		ToneMin = 0; ToneMax = 7; IrisMax = 8;
		bNorthernHairPalette = true;
		break;
	case EMurimRegion::WesternDesert:
		PrimaryPool = (Rng.GetFraction() < 0.52f) ? 3 : 2;
		SecondaryPool = (Rng.GetFraction() < 0.50f) ? 4 : 1;
		ToneMin = 3; ToneMax = 9; IrisMax = 8;
		bNorthernHairPalette = (Rng.GetFraction() < 0.45f);
		break;
	case EMurimRegion::SouthernJungle:
		PrimaryPool = (Rng.GetFraction() < 0.60f) ? 1 : 2;
		SecondaryPool = (Rng.GetFraction() < 0.50f) ? 3 : 5;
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

	// 2. Convex 1-way or 2-way SubId_* blend (strict Sum <= 1.0)
	const int32 PrimaryIdx = bIsElder ? 3 : Rng.RandRange(0, 3);
	const int32 SecondaryIdx = Rng.RandRange(0, 3);
	const TCHAR* PrimarySub = GSubIdPools[PrimaryPool][PrimaryIdx];
	const TCHAR* SecondarySub = GSubIdPools[SecondaryPool][SecondaryIdx];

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
	SetFloatClamped(COI, CO, Out, PrimarySub, PrimaryW);
	Out.PrimaryHeritage = FString(PrimarySub).Replace(TEXT("SubId_"), TEXT(""));
	Out.PrimaryWeight = PrimaryW;
	if (SecondaryW > 0.02f)
	{
		SetFloatClamped(COI, CO, Out, SecondarySub, SecondaryW);
		Out.SecondaryHeritage = FString(SecondarySub).Replace(TEXT("SubId_"), TEXT(""));
		Out.SecondaryWeight = SecondaryW;
	}

	// 3. 14 Bimodal Sculpt_* offsets + Face_Asymmetry
	TMap<FString, float> SculptMap;
	for (int32 i = 0; i < 14; ++i)
	{
		float Val = 0.0f;
		if (Rng.GetFraction() < 0.78f)
		{
			const float Sign = (Rng.GetFraction() < 0.5f) ? -1.0f : 1.0f;
			Val = FMath::Clamp(Sign * Rng.FRandRange(0.10f, 0.42f) * Chaos, -0.50f, 0.60f);
		}
		SculptMap.Add(GSculptMorphs[i], Val);
	}
	SetFloatClamped(COI, CO, Out, TEXT("Face_Asymmetry"), FMath::Clamp(Rng.FRandRange(0.05f, 0.45f) * Chaos, 0.0f, 0.55f));

	// 4. Archetype-Driven Physique, Height, Age, Scars, Stubble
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
	Out.AgeStage = AgeStageLabel(AgeW);

	UMurimMutableTestLibrary::SetMurimPhysiqueOnInstance(COI, PFat, PMus, false, true);
	const FMurimPhysiqueMorphWeights PhysW = UMurimMutableTestLibrary::ComputeMurimPhysiqueWeights(PFat, PMus);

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

	// 5. Elder75 Hybrid Age Profile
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
		SetFloatClamped(COI, CO, Out, *KV.Key, KV.Value);
	}
	SetFloatClamped(COI, CO, Out, TEXT("Face_Gaunt"), PhysW.FaceGaunt + AgeGauntAdd);
	SetFloatClamped(COI, CO, Out, TEXT("EyeBlink"), 0.08f * Smooth55);

	// 6. Skin Tone, Complexion8, Wrinkle4, Scars, Stubble
	const int32 ToneIdx = Rng.RandRange(ToneMin, ToneMax);
	const FSkinToneEntry& Tone = GSkinTones[ToneIdx];
	const float Melanin = FMath::Clamp(Tone.BaseMelanin + Rng.FRandRange(-0.03f, 0.04f), 0.0f, 0.92f);
	Out.Melanin = Melanin;

	SetColorSafe(COI, CO, Out, TEXT("SkinTintRGB"), Tone.Tint);
	SetFloatClamped(COI, CO, Out, TEXT("Melanin"), Melanin);
	SetFloatClamped(COI, CO, Out, TEXT("AgeWeight"), AgeW);
	SetFloatClamped(COI, CO, Out, TEXT("AgeNormalStrength"), Rng.FRandRange(0.72f, 0.94f));
	SetFloatClamped(COI, CO, Out, TEXT("SkinRoughness"), Rng.FRandRange(0.44f, 0.54f));
	SetFloatClamped(COI, CO, Out, TEXT("ScarIntensity"), ScarW);
	SetFloatClamped(COI, CO, Out, TEXT("StubbleIntensity"), StubbleW);
	SetFloatClamped(COI, CO, Out, TEXT("SaltPepper_Mix"), SaltPepper);

	const int32 CompIdx = Rng.RandRange(0, 7);
	Out.ComplexionIndex = CompIdx;
	SetFloatClamped(COI, CO, Out, TEXT("FaceSkinIndex"), static_cast<float>(CompIdx));
	SetFloatClamped(COI, CO, Out, TEXT("FaceSkinMix"), (Rng.GetFraction() < 0.10f) ? 0.0f : Rng.FRandRange(0.75f, 1.0f));

	int32 WrkStyle = Rng.RandRange(0, 3);
	if (Request.Archetype == EMurimArchetype::Scholar) WrkStyle = (Rng.GetFraction() < 0.65f) ? 3 : 0;
	else if (Request.Archetype == EMurimArchetype::IronBodyBrute) WrkStyle = (Rng.GetFraction() < 0.65f) ? 1 : 2;
	Out.WrinkleStyle = WrkStyle;
	SetFloatClamped(COI, CO, Out, TEXT("WrinkleStyle"), static_cast<float>(WrkStyle));

	// 7. Eyes (Iris9 + Regional Color + Age Wear/Veins)
	const int32 IrisColIdx = (Rng.GetFraction() < 0.06f) ? 9 : Rng.RandRange(0, IrisMax);
	SetColorSafe(COI, CO, Out, TEXT("IrisColor"), GIrisColors[IrisColIdx]);
	SetColorSafe(COI, CO, Out, TEXT("ScleraColor"), FLinearColor(0.92f, 0.89f, 0.86f, 1.0f));
	SetFloatClamped(COI, CO, Out, TEXT("IrisRadiusUV"), Rng.FRandRange(0.152f, 0.174f));
	SetFloatClamped(COI, CO, Out, TEXT("PupilScale"), Rng.FRandRange(0.28f, 0.42f));
	SetFloatClamped(COI, CO, Out, TEXT("LimbalRing"), LimbalRing);
	SetFloatClamped(COI, CO, Out, TEXT("ScleraWear"), ScleraWear);
	SetFloatClamped(COI, CO, Out, TEXT("ScleraVeins"), ScleraVeins);

	const int32 IrisPattern = (Rng.GetFraction() < 0.88f) ? Rng.RandRange(0, 6) : Rng.RandRange(7, 8);
	Out.IrisStyle = IrisPattern;
	SetFloatClamped(COI, CO, Out, TEXT("IrisStyle"), static_cast<float>(IrisPattern));

	// 8–10. Details (Tattoos, Freckles, Body Hair, Makeup), Grooms & Optional Outfit/Dye
	ApplyDetailsGroomsAndOutfit(COI, CO, Request, EffectiveRegion, bIsFemale, bIsElder, bNorthernHairPalette, Rng, Out);

	// 11. Invariant Self-Check & Atomic Mesh Update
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
