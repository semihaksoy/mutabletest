// Copyright MurimSim. Palettes, Paket 2 Details, Grooms, Outfit/Dye & JSON Serialization for Character Randomizer.

#include "MurimCharacterRandomizerInternal.h"

#include "Dom/JsonObject.h"
#include "MuCO/CustomizableObject.h"
#include "MuCO/CustomizableObjectInstance.h"
#include "MuCO/CustomizableObjectUIData.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace MurimRandInternal
{
	const FSkinToneEntry GSkinTones[12] =
	{
		{ FLinearColor(1.06f, 1.03f, 1.01f, 1.0f), 0.00f },
		{ FLinearColor(1.03f, 0.98f, 0.96f, 1.0f), 0.02f },
		{ FLinearColor(1.00f, 1.00f, 1.00f, 1.0f), 0.04f },
		{ FLinearColor(0.98f, 0.97f, 0.90f, 1.0f), 0.08f },
		{ FLinearColor(1.00f, 0.94f, 0.87f, 1.0f), 0.12f },
		{ FLinearColor(0.96f, 0.91f, 0.82f, 1.0f), 0.18f },
		{ FLinearColor(0.92f, 0.88f, 0.78f, 1.0f), 0.24f },
		{ FLinearColor(0.96f, 0.84f, 0.72f, 1.0f), 0.30f },
		{ FLinearColor(0.90f, 0.78f, 0.68f, 1.0f), 0.40f },
		{ FLinearColor(0.86f, 0.74f, 0.64f, 1.0f), 0.54f },
		{ FLinearColor(0.82f, 0.70f, 0.62f, 1.0f), 0.72f },
		{ FLinearColor(0.76f, 0.66f, 0.60f, 1.0f), 0.86f },
	};

	const FLinearColor GIrisColors[10] =
	{
		FLinearColor(0.11f, 0.055f, 0.026f, 1.0f),
		FLinearColor(0.16f, 0.085f, 0.042f, 1.0f),
		FLinearColor(0.24f, 0.130f, 0.058f, 1.0f),
		FLinearColor(0.32f, 0.195f, 0.082f, 1.0f),
		FLinearColor(0.38f, 0.240f, 0.070f, 1.0f),
		FLinearColor(0.24f, 0.215f, 0.095f, 1.0f),
		FLinearColor(0.14f, 0.230f, 0.115f, 1.0f),
		FLinearColor(0.11f, 0.210f, 0.330f, 1.0f),
		FLinearColor(0.19f, 0.240f, 0.275f, 1.0f),
		FLinearColor(0.24f, 0.340f, 0.310f, 1.0f),
	};

	const FLinearColor GHairDarkPalette[4] =
	{
		FLinearColor(0.014f, 0.013f, 0.014f, 1.0f),
		FLinearColor(0.020f, 0.017f, 0.015f, 1.0f),
		FLinearColor(0.036f, 0.024f, 0.017f, 1.0f),
		FLinearColor(0.058f, 0.035f, 0.022f, 1.0f),
	};

	const FLinearColor GHairNorthernPalette[5] =
	{
		FLinearColor(0.020f, 0.017f, 0.015f, 1.0f),
		FLinearColor(0.055f, 0.034f, 0.020f, 1.0f),
		FLinearColor(0.110f, 0.068f, 0.036f, 1.0f),
		FLinearColor(0.165f, 0.115f, 0.065f, 1.0f),
		FLinearColor(0.125f, 0.042f, 0.025f, 1.0f),
	};

	const TCHAR* GSubIdPools[6][4] =
	{
		{ TEXT("SubId_EARef_01"),  TEXT("SubId_EARef_02"),  TEXT("SubId_EARef_03"),  TEXT("SubId_EARef_04") },
		{ TEXT("SubId_EAStr_01"),  TEXT("SubId_EAStr_02"),  TEXT("SubId_EAStr_03"),  TEXT("SubId_EAStr_04") },
		{ TEXT("SubId_Steppe_01"), TEXT("SubId_Steppe_02"), TEXT("SubId_Steppe_03"), TEXT("SubId_Steppe_04") },
		{ TEXT("SubId_Med_01"),    TEXT("SubId_Med_02"),    TEXT("SubId_Med_03"),    TEXT("SubId_Med_04") },
		{ TEXT("SubId_NEuro_01"),  TEXT("SubId_NEuro_02"),  TEXT("SubId_NEuro_03"),  TEXT("SubId_NEuro_04") },
		{ TEXT("SubId_Afr_01"),    TEXT("SubId_Afr_02"),    TEXT("SubId_Afr_03"),    TEXT("SubId_Afr_04") },
	};

	const TCHAR* GSculptMorphs[14] =
	{
		TEXT("Sculpt_BrowRidge"), TEXT("Sculpt_EyeSize"), TEXT("Sculpt_EyeTilt"), TEXT("Sculpt_EyeSpacing"),
		TEXT("Sculpt_NoseLength"), TEXT("Sculpt_NoseWidth"), TEXT("Sculpt_NoseBridge"), TEXT("Sculpt_LipFullness"),
		TEXT("Sculpt_MouthWidth"), TEXT("Sculpt_Cheekbone"), TEXT("Sculpt_JawWidth"), TEXT("Sculpt_ChinLength"),
		TEXT("Sculpt_ChinProjection"), TEXT("Sculpt_EarSize"),
	};

	FLinearColor SRGBHexToLinear(uint8 R, uint8 G, uint8 B)
	{
		return FLinearColor(FColor(R, G, B, 255));
	}

	FString AgeStageLabel(float AgeWeight)
	{
		if (AgeWeight < 0.22f) return TEXT("Young");
		if (AgeWeight < 0.52f) return TEXT("Mature");
		if (AgeWeight < 0.80f) return TEXT("Elder");
		return TEXT("Grandmaster");
	}

	float SetFloatClamped(UCustomizableObjectInstance* COI, const UCustomizableObject* CO, FMurimGeneratedDnaSummary& Out, const TCHAR* Name, float Value)
	{
		if (!CO->ContainsParameter(Name)) return Value;
		const FMutableParamUIMetadata UI = CO->GetParameterUIMetadata(Name);
		const float MinV = (UI.MaximumValue > UI.MinimumValue) ? UI.MinimumValue : 0.0f;
		const float MaxV = (UI.MaximumValue > UI.MinimumValue) ? UI.MaximumValue : 1.0f;
		const float C = FMath::Clamp(Value, MinV, MaxV);
		COI->SetFloatParameterSelectedOption(Name, C);
		Out.FloatsApplied++;
		return C;
	}

	void SetColorSafe(UCustomizableObjectInstance* COI, const UCustomizableObject* CO, FMurimGeneratedDnaSummary& Out, const TCHAR* Name, const FLinearColor& Col)
	{
		if (!CO->ContainsParameter(Name)) return;
		COI->SetColorParameterSelectedOption(Name, Col);
		Out.ColorsApplied++;
	}

	bool SetEnumSafe(UCustomizableObjectInstance* COI, const UCustomizableObject* CO, FMurimGeneratedDnaSummary& Out, const TCHAR* Name, const FString& Option)
	{
		if (!CO->ContainsParameter(Name)) return false;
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
	}

	void ApplyDetailsGroomsAndOutfit(
		UCustomizableObjectInstance* COI,
		const UCustomizableObject* CO,
		const FMurimNpcGenRequest& Request,
		EMurimRegion EffectiveRegion,
		bool bIsFemale,
		bool bIsElder,
		bool bNorthernHairPalette,
		FRandomStream& Rng,
		FMurimGeneratedDnaSummary& Out)
	{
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
			SetFloatClamped(COI, CO, Out, TEXT("BodyTattooStyle"), static_cast<float>(BodyTat));
			SetFloatClamped(COI, CO, Out, TEXT("BodyTattooOpacity"), Rng.FRandRange(0.72f, 0.92f));

			float FaceTatProb = 0.10f;
			if (Request.Archetype == EMurimArchetype::SwiftAssassin) FaceTatProb = 0.22f;
			else if (bIsFemale && (EffectiveRegion == EMurimRegion::Jiangnan || Request.Archetype == EMurimArchetype::Scholar)) FaceTatProb = 0.24f;
			int32 FaceTat = 0;
			if (Rng.GetFraction() < FaceTatProb)
			{
				if (bIsFemale && Rng.GetFraction() < 0.65f) FaceTat = 1;
				else if (Request.Archetype == EMurimArchetype::SwiftAssassin) FaceTat = 4;
				else FaceTat = Rng.RandRange(1, 4);
			}
			Out.FaceTattooStyle = FaceTat;
			SetFloatClamped(COI, CO, Out, TEXT("FaceTattooStyle"), static_cast<float>(FaceTat));
			SetFloatClamped(COI, CO, Out, TEXT("FaceTattooOpacity"), Rng.FRandRange(0.70f, 0.90f));

			FLinearColor InkCol = SRGBHexToLinear(0x2E, 0x3D, 0x47);
			if (FaceTat == 1 && BodyTat == 0 && bIsFemale)
			{
				InkCol = (Rng.GetFraction() < 0.72f) ? SRGBHexToLinear(0x9E, 0x20, 0x26) : SRGBHexToLinear(0xC4, 0x9A, 0x38);
			}
			else
			{
				const float Ir = Rng.GetFraction();
				if (Ir < 0.48f) InkCol = SRGBHexToLinear(0x2E, 0x3D, 0x47);
				else if (Ir < 0.80f) InkCol = SRGBHexToLinear(0x1A, 0x1C, 0x20);
				else if (Ir < 0.92f) InkCol = SRGBHexToLinear(0x8C, 0x1F, 0x24);
				else InkCol = SRGBHexToLinear(0x22, 0x5C, 0x4B);
			}
			SetColorSafe(COI, CO, Out, TEXT("TattooInkColor"), InkCol);

			float FreckleProb = 0.16f;
			if (EffectiveRegion == EMurimRegion::NorthernFrostlands || EffectiveRegion == EMurimRegion::WesternDesert || EffectiveRegion == EMurimRegion::PirateCoast)
			{
				FreckleProb = 0.34f;
			}
			const float FreckleInt = (Rng.GetFraction() < FreckleProb) ? Rng.FRandRange(0.24f, 0.65f) : 0.0f;
			SetFloatClamped(COI, CO, Out, TEXT("FrecklesStyle"), static_cast<float>(Rng.RandRange(0, 3)));
			SetFloatClamped(COI, CO, Out, TEXT("FrecklesIntensity"), FreckleInt);

			if (!bIsFemale)
			{
				float BhProb = 0.38f;
				if (Request.Archetype == EMurimArchetype::IronBodyBrute) BhProb = 0.72f;
				else if (Request.Archetype == EMurimArchetype::Scholar) BhProb = 0.15f;
				if (EffectiveRegion == EMurimRegion::Jiangnan) BhProb *= 0.60f;
				else if (EffectiveRegion == EMurimRegion::NorthernFrostlands || EffectiveRegion == EMurimRegion::WesternDesert) BhProb = FMath::Min(0.85f, BhProb + 0.22f);

				const float BhInt = (Rng.GetFraction() < BhProb) ? Rng.FRandRange(0.25f, 0.78f) : 0.0f;
				SetFloatClamped(COI, CO, Out, TEXT("BodyHairStyle"), static_cast<float>(Rng.RandRange(0, 4)));
				SetFloatClamped(COI, CO, Out, TEXT("BodyHairIntensity"), BhInt);
			}
			else
			{
				float Lip = 0.0f, Blu = 0.0f, Shd = 0.0f, Lin = 0.0f;
				FLinearColor LipC = SRGBHexToLinear(0xAD, 0x43, 0x4E);
				FLinearColor BluC = SRGBHexToLinear(0xD6, 0x6B, 0x6B);
				FLinearColor ShdC = SRGBHexToLinear(0x5E, 0x3D, 0x44);
				FLinearColor LinC = SRGBHexToLinear(0x1A, 0x1A, 0x1F);

				if (!bIsElder && Request.Archetype != EMurimArchetype::IronBodyBrute && Rng.GetFraction() < 0.62f)
				{
					if (Request.Archetype == EMurimArchetype::SwiftAssassin)
					{
						Lip = Rng.FRandRange(0.35f, 0.65f); LipC = SRGBHexToLinear(0x7A, 0x30, 0x3A);
						Blu = Rng.FRandRange(0.10f, 0.25f);
						Shd = Rng.FRandRange(0.45f, 0.72f); ShdC = SRGBHexToLinear(0x2D, 0x28, 0x34);
						Lin = Rng.FRandRange(0.65f, 0.92f);
					}
					else if (Request.Archetype == EMurimArchetype::Scholar || EffectiveRegion == EMurimRegion::Jiangnan)
					{
						Lip = Rng.FRandRange(0.40f, 0.75f);
						LipC = (Rng.GetFraction() < 0.5f) ? SRGBHexToLinear(0xC4, 0x68, 0x68) : SRGBHexToLinear(0x8F, 0x1D, 0x28);
						Blu = Rng.FRandRange(0.25f, 0.48f); BluC = SRGBHexToLinear(0xDB, 0x8A, 0x74);
						Shd = Rng.FRandRange(0.22f, 0.48f); ShdC = SRGBHexToLinear(0x6E, 0x46, 0x38);
						Lin = Rng.FRandRange(0.38f, 0.75f); LinC = SRGBHexToLinear(0x3B, 0x27, 0x20);
					}
					else
					{
						Lip = Rng.FRandRange(0.25f, 0.55f);
						Blu = Rng.FRandRange(0.15f, 0.35f);
						Shd = Rng.FRandRange(0.15f, 0.42f);
						Lin = Rng.FRandRange(0.30f, 0.68f);
					}
				}
				SetFloatClamped(COI, CO, Out, TEXT("LipstickIntensity"), Lip);
				SetFloatClamped(COI, CO, Out, TEXT("BlushIntensity"), Blu);
				SetFloatClamped(COI, CO, Out, TEXT("EyeshadowIntensity"), Shd);
				SetFloatClamped(COI, CO, Out, TEXT("EyelinerIntensity"), Lin);
				SetColorSafe(COI, CO, Out, TEXT("LipstickColor"), LipC);
				SetColorSafe(COI, CO, Out, TEXT("BlushColor"), BluC);
				SetColorSafe(COI, CO, Out, TEXT("EyeshadowColor"), ShdC);
				SetColorSafe(COI, CO, Out, TEXT("EyelinerColor"), LinC);
			}
		}

		if (Request.bIncludeGrooms)
		{
			auto PickEnumFiltered = [&](const TCHAR* ParamName, bool bAllowNone, const TCHAR* PreferredSubstr) -> FString
			{
				if (!CO->ContainsParameter(ParamName)) return FString();
				const int32 N = CO->GetEnumParameterNumValues(ParamName);
				TArray<FString> NonNone, Preferred;
				for (int32 i = 0; i < N; ++i)
				{
					const FString Opt = CO->GetEnumParameterValue(ParamName, i);
					if (Opt.Equals(TEXT("None"), ESearchCase::IgnoreCase)) continue;
					NonNone.Add(Opt);
					if (PreferredSubstr && Opt.Contains(PreferredSubstr, ESearchCase::IgnoreCase)) Preferred.Add(Opt);
				}
				FString Pick = TEXT("None");
				if (!bAllowNone || Rng.GetFraction() > 0.12f)
				{
					if (Preferred.Num() > 0 && Rng.GetFraction() < 0.65f) Pick = Preferred[Rng.RandRange(0, Preferred.Num() - 1)];
					else if (NonNone.Num() > 0) Pick = NonNone[Rng.RandRange(0, NonNone.Num() - 1)];
				}
				SetEnumSafe(COI, CO, Out, ParamName, Pick);
				return Pick;
			};

			const bool bAllowBald = !bIsFemale && (Request.Archetype == EMurimArchetype::IronBodyBrute || bIsElder);
			const TCHAR* HairPref = (Request.Archetype == EMurimArchetype::SectDisciple || Request.Archetype == EMurimArchetype::Scholar) ? TEXT("Ponytail") : nullptr;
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
					if (Rng.GetFraction() < 0.55f) PickEnumFiltered(TEXT("MustacheStyle"), false, nullptr);
					else SetEnumSafe(COI, CO, Out, TEXT("MustacheStyle"), TEXT("None"));
				}
				else
				{
					SetEnumSafe(COI, CO, Out, TEXT("BeardStyle"), TEXT("None"));
					Out.BeardStyle = TEXT("None");
					if (Rng.GetFraction() < 0.18f) PickEnumFiltered(TEXT("MustacheStyle"), false, nullptr);
					else SetEnumSafe(COI, CO, Out, TEXT("MustacheStyle"), TEXT("None"));
				}
			}

			const FLinearColor HairTint = bNorthernHairPalette
				? GHairNorthernPalette[Rng.RandRange(0, 4)]
				: GHairDarkPalette[Rng.RandRange(0, 3)];
			SetColorSafe(COI, CO, Out, TEXT("Hair_Tint_RGB"), HairTint);
			SetColorSafe(COI, CO, Out, TEXT("SaltPepper_Tint_RGB"), FLinearColor(0.55f, 0.56f, 0.60f, 1.0f));
		}

		if (Request.bIncludeOutfit)
		{
			auto PickOutfitSlot = [&](const TCHAR* ParamName, bool bAllowNone, float NoneChance)
			{
				if (!CO->ContainsParameter(ParamName)) return;
				TArray<FString> NonNone;
				const int32 N = CO->GetEnumParameterNumValues(ParamName);
				for (int32 i = 0; i < N; ++i)
				{
					const FString Opt = CO->GetEnumParameterValue(ParamName, i);
					if (!Opt.Equals(TEXT("None"), ESearchCase::IgnoreCase) && !Opt.IsEmpty()) NonNone.Add(Opt);
				}
				const FString Pick = (NonNone.Num() > 0 && (!bAllowNone || Rng.GetFraction() >= NoneChance))
					? NonNone[Rng.RandRange(0, NonNone.Num() - 1)] : TEXT("None");
				SetEnumSafe(COI, CO, Out, ParamName, Pick);
			};

			PickOutfitSlot(TEXT("Outfit_Head"), true, (Request.Archetype == EMurimArchetype::SwiftAssassin) ? 0.55f : 0.85f);
			PickOutfitSlot(TEXT("Outfit_Torso"), false, 0.0f);
			PickOutfitSlot(TEXT("Outfit_Hands"), true, 0.22f);
			PickOutfitSlot(TEXT("Outfit_Legs"), false, 0.0f);
			PickOutfitSlot(TEXT("Outfit_Feet"), false, 0.0f);

			// Upper garment faction / regional Murim dye palettes (Primary, Secondary/Trim, Accent/Leather)
			static const FLinearColor GUpperPalettes[8][3] =
			{
				{ SRGBHexToLinear(0x2A, 0x7A, 0x8C), SRGBHexToLinear(0xDF, 0xD8, 0xC4), SRGBHexToLinear(0x2A, 0x26, 0x28) }, // Wudang Teal/Cream
				{ SRGBHexToLinear(0xC4, 0x8F, 0x2D), SRGBHexToLinear(0x5A, 0x24, 0x1E), SRGBHexToLinear(0x22, 0x1E, 0x1E) }, // Shaolin Ochre/Maroon
				{ SRGBHexToLinear(0x24, 0x26, 0x2E), SRGBHexToLinear(0x8E, 0x1E, 0x24), SRGBHexToLinear(0xC2, 0x9E, 0x44) }, // Demon Charcoal/Crimson/Gold
				{ SRGBHexToLinear(0x4E, 0x36, 0x6E), SRGBHexToLinear(0xCE, 0xB4, 0x74), SRGBHexToLinear(0x26, 0x22, 0x2A) }, // Noble Plum/Gold
				{ SRGBHexToLinear(0x36, 0x62, 0x44), SRGBHexToLinear(0xC8, 0xB8, 0x88), SRGBHexToLinear(0x2A, 0x24, 0x20) }, // Bamboo Jade/Sand
				{ SRGBHexToLinear(0x32, 0x42, 0x64), SRGBHexToLinear(0xC4, 0xBE, 0xAE), SRGBHexToLinear(0x24, 0x22, 0x26) }, // Indigo Scholar
				{ SRGBHexToLinear(0x6E, 0x5E, 0x4C), SRGBHexToLinear(0x4A, 0x3E, 0x32), SRGBHexToLinear(0x28, 0x22, 0x1C) }, // Wanderer Hemp/Earth
				{ SRGBHexToLinear(0x8C, 0x26, 0x28), SRGBHexToLinear(0x28, 0x22, 0x24), SRGBHexToLinear(0xB8, 0x94, 0x46) }, // Crimson Guard
			};
			// Lower garment (Legs/Feet/Hands) natural neutral & dark contrast palettes
			static const FLinearColor GLowerPalettes[5][3] =
			{
				{ SRGBHexToLinear(0x24, 0x24, 0x28), SRGBHexToLinear(0x38, 0x32, 0x2C), SRGBHexToLinear(0x20, 0x1C, 0x1A) }, // Charcoal / Dark Leather
				{ SRGBHexToLinear(0x3A, 0x30, 0x26), SRGBHexToLinear(0x52, 0x44, 0x34), SRGBHexToLinear(0x28, 0x20, 0x18) }, // Dark Umber / Earth
				{ SRGBHexToLinear(0x28, 0x32, 0x42), SRGBHexToLinear(0x3E, 0x3A, 0x36), SRGBHexToLinear(0x22, 0x20, 0x24) }, // Deep Indigo / Slate
				{ SRGBHexToLinear(0x48, 0x42, 0x38), SRGBHexToLinear(0x34, 0x2E, 0x26), SRGBHexToLinear(0x24, 0x1E, 0x1A) }, // Raw Hemp Taupe
				{ SRGBHexToLinear(0x2E, 0x22, 0x22), SRGBHexToLinear(0x48, 0x34, 0x2C), SRGBHexToLinear(0x22, 0x1C, 0x1A) }, // Oxblood Charcoal
			};

			if (Rng.GetFraction() < 0.88f)
			{
				const int32 UpIdx = Rng.RandRange(0, 7);
				SetFloatClamped(COI, CO, Out, TEXT("DyeStrength"), Rng.FRandRange(0.75f, 1.0f));
				SetColorSafe(COI, CO, Out, TEXT("DyePrimaryRGB"), GUpperPalettes[UpIdx][0]);
				SetColorSafe(COI, CO, Out, TEXT("DyeSecondaryRGB"), GUpperPalettes[UpIdx][1]);
				SetColorSafe(COI, CO, Out, TEXT("DyeAccentRGB"), GUpperPalettes[UpIdx][2]);

				// 78% independent dark/neutral lower palette to break uniform "jumpsuit" look
				const bool bIndependentLower = (Rng.GetFraction() < 0.78f);
				const int32 LowIdx = Rng.RandRange(0, 4);
				SetFloatClamped(COI, CO, Out, TEXT("LowerDyeStrength"), Rng.FRandRange(0.80f, 1.0f));
				SetColorSafe(COI, CO, Out, TEXT("LowerDyePrimaryRGB"), bIndependentLower ? GLowerPalettes[LowIdx][0] : GUpperPalettes[UpIdx][0]);
				SetColorSafe(COI, CO, Out, TEXT("LowerDyeSecondaryRGB"), bIndependentLower ? GLowerPalettes[LowIdx][1] : GUpperPalettes[UpIdx][1]);
				SetColorSafe(COI, CO, Out, TEXT("LowerDyeAccentRGB"), bIndependentLower ? GLowerPalettes[LowIdx][2] : GUpperPalettes[UpIdx][2]);
			}
			else
			{
				SetFloatClamped(COI, CO, Out, TEXT("DyeStrength"), 0.0f);
				SetFloatClamped(COI, CO, Out, TEXT("LowerDyeStrength"), 0.0f);
			}

			// Archetype-driven Fabric Pattern, Sheen/Matte Quality & Wear/Fade
			float PatStyle = 0.0f, PatStr = 0.0f, TrimStr = 0.0f, RoughBias = 0.0f, Fade = 0.0f, HemDirt = 0.0f, Grunge = 0.0f;
			if (Request.Archetype == EMurimArchetype::Scholar)
			{
				PatStyle = (Rng.GetFraction() < 0.72f) ? 3.0f : 1.0f; // Silk Cloud Brocade or Fine Cotton
				PatStr = Rng.FRandRange(0.45f, 0.85f);
				TrimStr = Rng.FRandRange(0.25f, 0.65f);
				RoughBias = Rng.FRandRange(-0.24f, -0.06f);
				Fade = Rng.FRandRange(0.0f, 0.14f);
				HemDirt = Rng.FRandRange(0.0f, 0.15f);
				Grunge = Rng.FRandRange(0.0f, 0.10f);
			}
			else if (bIsElder)
			{
				PatStyle = (Rng.GetFraction() < 0.55f) ? 4.0f : 3.0f; // Ornate Elder Brocade
				PatStr = Rng.FRandRange(0.55f, 0.90f);
				TrimStr = Rng.FRandRange(0.55f, 0.92f);
				RoughBias = Rng.FRandRange(-0.22f, -0.05f);
				Fade = Rng.FRandRange(0.0f, 0.18f);
				HemDirt = Rng.FRandRange(0.0f, 0.18f);
				Grunge = Rng.FRandRange(0.0f, 0.12f);
			}
			else if (Request.Archetype == EMurimArchetype::IronBodyBrute)
			{
				PatStyle = (Rng.GetFraction() < 0.60f) ? 2.0f : 0.0f; // Quilted padded or rugged plain
				PatStr = (PatStyle > 0.5f) ? Rng.FRandRange(0.45f, 0.80f) : 0.0f;
				TrimStr = Rng.FRandRange(0.0f, 0.25f);
				RoughBias = Rng.FRandRange(0.02f, 0.16f);
				Fade = Rng.FRandRange(0.15f, 0.48f);
				HemDirt = Rng.FRandRange(0.25f, 0.68f);
				Grunge = Rng.FRandRange(0.18f, 0.52f);
			}
			else if (Request.Archetype == EMurimArchetype::SwiftAssassin)
			{
				PatStyle = (Rng.GetFraction() < 0.40f) ? 1.0f : ((Rng.GetFraction() < 0.35f) ? 2.0f : 0.0f);
				PatStr = (PatStyle > 0.5f) ? Rng.FRandRange(0.30f, 0.65f) : 0.0f;
				TrimStr = Rng.FRandRange(0.10f, 0.45f);
				RoughBias = Rng.FRandRange(-0.08f, 0.12f);
				Fade = Rng.FRandRange(0.08f, 0.38f);
				HemDirt = Rng.FRandRange(0.15f, 0.55f);
				Grunge = Rng.FRandRange(0.10f, 0.38f);
			}
			else // SectDisciple
			{
				PatStyle = (Rng.GetFraction() < 0.50f) ? 1.0f : ((Rng.GetFraction() < 0.35f) ? 3.0f : 0.0f);
				PatStr = (PatStyle > 0.5f) ? Rng.FRandRange(0.35f, 0.70f) : 0.0f;
				TrimStr = Rng.FRandRange(0.20f, 0.55f);
				RoughBias = Rng.FRandRange(-0.10f, 0.08f);
				Fade = Rng.FRandRange(0.04f, 0.28f);
				HemDirt = Rng.FRandRange(0.08f, 0.36f);
				Grunge = Rng.FRandRange(0.05f, 0.24f);
			}

			// Regional soil / dust tint
			FLinearColor DirtCol = SRGBHexToLinear(0x3E, 0x31, 0x24); // CentralPlains / Sichuan brown earth
			if (EffectiveRegion == EMurimRegion::WesternDesert) DirtCol = SRGBHexToLinear(0x88, 0x72, 0x4E);
			else if (EffectiveRegion == EMurimRegion::NorthernFrostlands) DirtCol = SRGBHexToLinear(0x5E, 0x62, 0x68);
			else if (EffectiveRegion == EMurimRegion::SouthernJungle || EffectiveRegion == EMurimRegion::Jiangnan) DirtCol = SRGBHexToLinear(0x2E, 0x24, 0x1A);

			SetFloatClamped(COI, CO, Out, TEXT("PatternStyle"), PatStyle);
			SetFloatClamped(COI, CO, Out, TEXT("PatternStrength"), PatStr);
			SetFloatClamped(COI, CO, Out, TEXT("PatternTiling"), Rng.FRandRange(8.0f, 14.0f));
			SetFloatClamped(COI, CO, Out, TEXT("TrimPatternStrength"), TrimStr);
			SetFloatClamped(COI, CO, Out, TEXT("FabricRoughnessBias"), RoughBias);
			SetFloatClamped(COI, CO, Out, TEXT("FabricFade"), Fade);
			SetFloatClamped(COI, CO, Out, TEXT("HemDirtAmount"), HemDirt);
			SetFloatClamped(COI, CO, Out, TEXT("GrungeAmount"), Grunge);
			SetColorSafe(COI, CO, Out, TEXT("DirtTintRGB"), DirtCol);
		}
	}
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
