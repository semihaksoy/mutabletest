#include "UI/MurimLobbyWebUI_Internal.h"

DEFINE_LOG_CATEGORY_STATIC(LogMurimWebUI, Log, All);

FString UMurimLobbyUIBridge::ApplyOutfitPreset(const FString& PresetId)
{
	UCustomizableObjectInstance* COI = OwnerSubsystem ? OwnerSubsystem->ResolveCOInstance() : nullptr;
	const UCustomizableObject* CO = COI ? COI->GetCustomizableObject() : nullptr;
	if (!COI || !CO)
	{
		return TEXT("{\"ok\":false}");
	}

	auto SetIfValid = [COI, CO](const FString& Param, const FString& Opt)
	{
		if (!CO->ContainsParameter(Param))
		{
			return;
		}
		const int32 N = CO->GetEnumParameterNumValues(Param);
		for (int32 i = 0; i < N; ++i)
		{
			if (CO->GetEnumParameterValue(Param, i) == Opt)
			{
				COI->SetEnumParameterSelectedOption(Param, Opt);
				return;
			}
		}
	};

	if (PresetId == TEXT("full"))
	{
		SetIfValid(TEXT("Outfit_Head"), TEXT("CrimsonAssassin"));
		SetIfValid(TEXT("Outfit_Torso"), TEXT("CrimsonAssassin"));
		SetIfValid(TEXT("Outfit_Hands"), TEXT("CrimsonAssassin"));
		SetIfValid(TEXT("Outfit_Legs"), TEXT("CrimsonAssassin"));
		SetIfValid(TEXT("Outfit_Feet"), TEXT("CrimsonAssassin"));
	}
	else if (PresetId == TEXT("no_hood"))
	{
		SetIfValid(TEXT("Outfit_Head"), TEXT("None"));
		SetIfValid(TEXT("Outfit_Torso"), TEXT("CrimsonAssassin"));
		SetIfValid(TEXT("Outfit_Hands"), TEXT("CrimsonAssassin"));
		SetIfValid(TEXT("Outfit_Legs"), TEXT("CrimsonAssassin"));
		SetIfValid(TEXT("Outfit_Feet"), TEXT("CrimsonAssassin"));
	}
	else if (PresetId == TEXT("bare_legs"))
	{
		SetIfValid(TEXT("Outfit_Head"), TEXT("None"));
		SetIfValid(TEXT("Outfit_Torso"), TEXT("CrimsonAssassin"));
		SetIfValid(TEXT("Outfit_Hands"), TEXT("CrimsonAssassin"));
		SetIfValid(TEXT("Outfit_Legs"), TEXT("None"));
		SetIfValid(TEXT("Outfit_Feet"), TEXT("CrimsonAssassin"));
	}
	else if (PresetId == TEXT("shirtless"))
	{
		SetIfValid(TEXT("Outfit_Head"), TEXT("None"));
		SetIfValid(TEXT("Outfit_Torso"), TEXT("None"));
		SetIfValid(TEXT("Outfit_Hands"), TEXT("CrimsonAssassin"));
		SetIfValid(TEXT("Outfit_Legs"), TEXT("CrimsonAssassin"));
		SetIfValid(TEXT("Outfit_Feet"), TEXT("CrimsonAssassin"));
	}
	else if (PresetId == TEXT("undress"))
	{
		SetIfValid(TEXT("Outfit_Head"), TEXT("None"));
		SetIfValid(TEXT("Outfit_Torso"), TEXT("None"));
		SetIfValid(TEXT("Outfit_Hands"), TEXT("None"));
		SetIfValid(TEXT("Outfit_Legs"), TEXT("None"));
		SetIfValid(TEXT("Outfit_Feet"), TEXT("None"));
	}

	COI->UpdateSkeletalMeshAsync(true, true);
	return GetFullStateJson();
}

FString UMurimLobbyUIBridge::ResetStateParams(const FString& StateName)
{
	UCustomizableObjectInstance* COI = OwnerSubsystem ? OwnerSubsystem->ResolveCOInstance() : nullptr;
	const UCustomizableObject* CO = COI ? COI->GetCustomizableObject() : nullptr;
	if (!COI || !CO)
	{
		return TEXT("{\"ok\":false}");
	}

	const int32 Count = CO->GetStateParameterCount(StateName);
	for (int32 i = 0; i < Count; ++i)
	{
		const FString PName = CO->GetStateParameterName(StateName, i);
		const EMutableParameterType PType = CO->GetParameterTypeByName(PName);
		if (PType == EMutableParameterType::Enum)
		{
			const int32 DefIdx = CO->GetEnumParameterDefaultValue(PName);
			const int32 OptN = CO->GetEnumParameterNumValues(PName);
			if (DefIdx >= 0 && DefIdx < OptN)
			{
				COI->SetEnumParameterSelectedOption(PName, CO->GetEnumParameterValue(PName, DefIdx));
			}
		}
		else if (PType == EMutableParameterType::Float)
		{
			COI->SetFloatParameterSelectedOption(PName, CO->GetFloatParameterDefaultValue(PName));
		}
		else if (PType == EMutableParameterType::Color)
		{
			COI->SetColorParameterSelectedOption(PName, CO->GetColorParameterDefaultValue(PName));
		}
		else if (PType == EMutableParameterType::Bool)
		{
			COI->SetBoolParameterSelectedOption(PName, CO->GetBoolParameterDefaultValue(PName));
		}
	}

	if (StateName == TEXT("Body"))
	{
		UMurimMutableTestLibrary::SetMurimPhysiqueOnInstance(COI, 0.5f, 0.0f, false, true);
		if (CO->ContainsParameter(TEXT("AgeWeight")) && CO->ContainsParameter(TEXT("Face_Gaunt")))
		{
			const float CurAge = COI->GetFloatParameterSelectedOption(TEXT("AgeWeight"));
			const MurimWebUIInternal::FMurimHybridAgeProfile AP = MurimWebUIInternal::ComputeHybridAgeProfile(CurAge, 0.5f);
			COI->SetFloatParameterSelectedOption(TEXT("Face_Gaunt"), AP.AgeFaceGauntAdd);
		}
		SetHeightScale(1.0f);
	}
	else if (StateName == TEXT("Skin & Eyes"))
	{
		// AgeWeight reset to 0 -> cleanly restore hybrid-linked Hair/Eyes/Elder Face geometry too
		MurimWebUIInternal::ApplyHybridAgeToInstance(COI, 0.0f);
	}
	else if (StateName == TEXT("Face Shape"))
	{
		// Re-sync Face_Fat / Face_Gaunt to current Body PhysiqueFat + AgeWeight
		const float CurFat = CO->ContainsParameter(TEXT("PhysiqueFat"))
			? COI->GetFloatParameterSelectedOption(TEXT("PhysiqueFat")) : 0.5f;
		const float CurMus = CO->ContainsParameter(TEXT("PhysiqueMuscle"))
			? COI->GetFloatParameterSelectedOption(TEXT("PhysiqueMuscle")) : 0.0f;
		const float CurAge = CO->ContainsParameter(TEXT("AgeWeight"))
			? COI->GetFloatParameterSelectedOption(TEXT("AgeWeight")) : 0.0f;
		const FMurimPhysiqueMorphWeights W = UMurimMutableTestLibrary::ComputeMurimPhysiqueWeights(CurFat, CurMus);
		const MurimWebUIInternal::FMurimHybridAgeProfile AP = MurimWebUIInternal::ComputeHybridAgeProfile(CurAge, CurFat);
		if (CO->ContainsParameter(TEXT("Face_Fat")))
		{
			COI->SetFloatParameterSelectedOption(TEXT("Face_Fat"), W.FaceFat);
		}
		if (CO->ContainsParameter(TEXT("Face_Gaunt")))
		{
			COI->SetFloatParameterSelectedOption(TEXT("Face_Gaunt"), FMath::Clamp(W.FaceGaunt + AP.AgeFaceGauntAdd, 0.0f, 1.8f));
		}
	}
	COI->UpdateSkeletalMeshAsync(true, true);
	return GetFullStateJson();
}

FString UMurimLobbyUIBridge::ResetAllParams()
{
	UCustomizableObjectInstance* COI = OwnerSubsystem ? OwnerSubsystem->ResolveCOInstance() : nullptr;
	const UCustomizableObject* CO = COI ? COI->GetCustomizableObject() : nullptr;
	if (!COI || !CO)
	{
		return TEXT("{\"ok\":false}");
	}

	const int32 StateCount = CO->GetStateCount();
	for (int32 s = 0; s < StateCount; ++s)
	{
		const FString SName = CO->GetStateName(s);
		const int32 PCount = CO->GetStateParameterCount(SName);
		for (int32 i = 0; i < PCount; ++i)
		{
			const FString PName = CO->GetStateParameterName(SName, i);
			const EMutableParameterType PType = CO->GetParameterTypeByName(PName);
			if (PType == EMutableParameterType::Enum)
			{
				const int32 DefIdx = CO->GetEnumParameterDefaultValue(PName);
				const int32 OptN = CO->GetEnumParameterNumValues(PName);
				if (DefIdx >= 0 && DefIdx < OptN)
				{
					COI->SetEnumParameterSelectedOption(PName, CO->GetEnumParameterValue(PName, DefIdx));
				}
			}
			else if (PType == EMutableParameterType::Float)
			{
				COI->SetFloatParameterSelectedOption(PName, CO->GetFloatParameterDefaultValue(PName));
			}
			else if (PType == EMutableParameterType::Color)
			{
				COI->SetColorParameterSelectedOption(PName, CO->GetColorParameterDefaultValue(PName));
			}
			else if (PType == EMutableParameterType::Bool)
			{
				COI->SetBoolParameterSelectedOption(PName, CO->GetBoolParameterDefaultValue(PName));
			}
		}
	}

	SetHeightScale(1.0f);
	COI->UpdateSkeletalMeshAsync(true, true);
	return GetFullStateJson();
}

FString UMurimLobbyUIBridge::RandomizeState(const FString& StateName)
{
	UCustomizableObjectInstance* COI = OwnerSubsystem ? OwnerSubsystem->ResolveCOInstance() : nullptr;
	const UCustomizableObject* CO = COI ? COI->GetCustomizableObject() : nullptr;
	if (!COI || !CO)
	{
		return TEXT("{\"ok\":false}");
	}

	if (StateName == TEXT("Body"))
	{
		const float RandFat = FMath::FRandRange(0.08f, 0.92f);
		const float RandMus = FMath::FRandRange(0.0f, 1.0f);
		const float RandScale = FMath::FRandRange(0.94f, 1.06f);
		SetHeightScale(RandScale);
		UMurimMutableTestLibrary::SetMurimPhysiqueOnInstance(COI, RandFat, RandMus, true);
		return GetFullStateJson();
	}

	const int32 Count = CO->GetStateParameterCount(StateName);
	for (int32 i = 0; i < Count; ++i)
	{
		const FString PName = CO->GetStateParameterName(StateName, i);
		if (PName == TEXT("ClothingReshape") || PName == TEXT("UseModestyShorts"))
		{
			continue;
		}
		const EMutableParameterType PType = CO->GetParameterTypeByName(PName);
		if (PType == EMutableParameterType::Enum)
		{
			const int32 OptN = CO->GetEnumParameterNumValues(PName);
			if (OptN > 0)
			{
				const int32 Pick = FMath::RandRange(0, OptN - 1);
				COI->SetEnumParameterSelectedOption(PName, CO->GetEnumParameterValue(PName, Pick));
			}
		}
		else if (PType == EMutableParameterType::Float)
		{
			const FMutableParamUIMetadata UI = CO->GetParameterUIMetadata(PName);
			const float MinV = (UI.MaximumValue > UI.MinimumValue) ? UI.MinimumValue : 0.0f;
			const float MaxV = (UI.MaximumValue > UI.MinimumValue) ? UI.MaximumValue : 1.0f;
			if (StateName == TEXT("Face Shape"))
			{
				if (PName == TEXT("Face_Fat") || PName == TEXT("Face_Gaunt"))
				{
					// Keep facial weight synced with current Body PhysiqueFat during Face Shape randomize
					continue;
				}
				// Pick sparse tasteful heritage weights instead of maxing all 44 scans
				COI->SetFloatParameterSelectedOption(PName, (FMath::FRand() < 0.12f) ? FMath::FRandRange(0.2f, 0.75f) : 0.0f);
			}
			else if (StateName == TEXT("Face Sculpt"))
			{
				COI->SetFloatParameterSelectedOption(PName, FMath::FRandRange(MinV * 0.55f, MaxV * 0.55f));
			}
			else if (StateName == TEXT("Expression"))
			{
				COI->SetFloatParameterSelectedOption(PName, (FMath::FRand() < 0.15f) ? FMath::FRandRange(0.15f, 0.7f) : 0.0f);
			}
			else if (StateName == TEXT("Skin & Eyes"))
			{
				const bool bIsFem = CO->GetName().Contains(TEXT("Female"), ESearchCase::IgnoreCase);
				if (PName == TEXT("FaceSkinIndex"))
				{
					COI->SetFloatParameterSelectedOption(PName, FMath::FloorToFloat(FMath::FRandRange(MinV, MaxV + 0.99f)));
				}
				else if (PName == TEXT("FaceSkinMix"))
				{
					COI->SetFloatParameterSelectedOption(PName, (FMath::FRand() < 0.12f) ? 0.0f : FMath::FRandRange(0.70f, 1.0f));
				}
				else if (PName == TEXT("WrinkleStyle"))
				{
					COI->SetFloatParameterSelectedOption(PName, FMath::FloorToFloat(FMath::FRandRange(0.0f, 3.99f)));
				}
				else if (PName == TEXT("SkinRoughness"))
				{
					COI->SetFloatParameterSelectedOption(PName, FMath::FRandRange(0.43f, 0.56f));
				}
				else if (PName == TEXT("AgeNormalStrength"))
				{
					COI->SetFloatParameterSelectedOption(PName, FMath::FRandRange(0.68f, 0.95f));
				}
				else if (PName == TEXT("StubbleIntensity"))
				{
					COI->SetFloatParameterSelectedOption(PName, bIsFem ? 0.0f : ((FMath::FRand() < 0.35f) ? FMath::FRandRange(0.15f, 0.65f) : 0.0f));
				}
				else if (PName == TEXT("ScarIntensity"))
				{
					COI->SetFloatParameterSelectedOption(PName, (FMath::FRand() < 0.20f) ? FMath::FRandRange(0.20f, 0.70f) : 0.0f);
				}
				else if (PName == TEXT("Melanin"))
				{
					COI->SetFloatParameterSelectedOption(PName, FMath::FRandRange(0.0f, 0.45f));
				}
				else if (PName == TEXT("UseModestyShorts"))
				{
					COI->SetFloatParameterSelectedOption(PName, 1.0f);
				}
				else if (PName == TEXT("IrisRadiusUV"))
				{
					COI->SetFloatParameterSelectedOption(PName, FMath::FRandRange(0.150f, 0.178f));
				}
				else if (PName == TEXT("AgeWeight"))
				{
					const float R = FMath::FRand();
					const float RandAge = (R < 0.35f) ? FMath::FRandRange(0.0f, 0.25f)
						: (R < 0.72f) ? FMath::FRandRange(0.25f, 0.68f) : FMath::FRandRange(0.68f, 1.0f);
					COI->SetFloatParameterSelectedOption(PName, RandAge);
				}
				else if (PName == TEXT("IrisStyle"))
				{
					COI->SetFloatParameterSelectedOption(PName, FMath::FloorToFloat(FMath::FRandRange(0.0f, 8.99f)));
				}
				else if (PName == TEXT("BodyTattooStyle"))
				{
					COI->SetFloatParameterSelectedOption(PName, (FMath::FRand() < 0.22f) ? FMath::FloorToFloat(FMath::FRandRange(1.0f, 8.99f)) : 0.0f);
				}
				else if (PName == TEXT("BodyTattooOpacity") || PName == TEXT("FaceTattooOpacity"))
				{
					COI->SetFloatParameterSelectedOption(PName, FMath::FRandRange(0.70f, 0.92f));
				}
				else if (PName == TEXT("FaceTattooStyle"))
				{
					COI->SetFloatParameterSelectedOption(PName, (FMath::FRand() < 0.16f) ? FMath::FloorToFloat(FMath::FRandRange(1.0f, 4.99f)) : 0.0f);
				}
				else if (PName == TEXT("BodyHairStyle"))
				{
					COI->SetFloatParameterSelectedOption(PName, FMath::FloorToFloat(FMath::FRandRange(0.0f, 4.99f)));
				}
				else if (PName == TEXT("BodyHairIntensity"))
				{
					COI->SetFloatParameterSelectedOption(PName, bIsFem ? 0.0f : ((FMath::FRand() < 0.42f) ? FMath::FRandRange(0.25f, 0.80f) : 0.0f));
				}
				else if (PName == TEXT("FrecklesStyle"))
				{
					COI->SetFloatParameterSelectedOption(PName, FMath::FloorToFloat(FMath::FRandRange(0.0f, 3.99f)));
				}
				else if (PName == TEXT("FrecklesIntensity"))
				{
					COI->SetFloatParameterSelectedOption(PName, (FMath::FRand() < 0.26f) ? FMath::FRandRange(0.22f, 0.72f) : 0.0f);
				}
				else if (PName == TEXT("LipstickIntensity"))
				{
					COI->SetFloatParameterSelectedOption(PName, bIsFem ? ((FMath::FRand() < 0.45f) ? FMath::FRandRange(0.25f, 0.72f) : 0.0f) : 0.0f);
				}
				else if (PName == TEXT("BlushIntensity"))
				{
					COI->SetFloatParameterSelectedOption(PName, bIsFem ? ((FMath::FRand() < 0.40f) ? FMath::FRandRange(0.20f, 0.55f) : 0.0f) : 0.0f);
				}
				else if (PName == TEXT("EyeshadowIntensity"))
				{
					COI->SetFloatParameterSelectedOption(PName, bIsFem ? ((FMath::FRand() < 0.35f) ? FMath::FRandRange(0.20f, 0.60f) : 0.0f) : 0.0f);
				}
				else if (PName == TEXT("EyelinerIntensity"))
				{
					COI->SetFloatParameterSelectedOption(PName, bIsFem ? ((FMath::FRand() < 0.45f) ? FMath::FRandRange(0.35f, 0.85f) : 0.0f) : 0.0f);
				}
				else if (PName == TEXT("LimbalRing") || PName == TEXT("ScleraWear") || PName == TEXT("ScleraVeins"))
				{
					// Driven coherently by hybrid AgeWeight sync after loop
					continue;
				}
				else
				{
					COI->SetFloatParameterSelectedOption(PName, FMath::FRandRange(MinV, MaxV * 0.65f));
				}
			}
			else
			{
				COI->SetFloatParameterSelectedOption(PName, FMath::FRandRange(MinV, MaxV * 0.7f));
			}
		}
	}

	if (StateName == TEXT("Skin & Eyes") && CO->ContainsParameter(TEXT("AgeWeight")))
	{
		MurimWebUIInternal::ApplyHybridAgeToInstance(COI, COI->GetFloatParameterSelectedOption(TEXT("AgeWeight")));
	}

	COI->UpdateSkeletalMeshAsync(true, true);
	return GetFullStateJson();
}

FString UMurimLobbyUIBridge::GenerateRandomNpc(
	const FString& Region,
	const FString& Archetype,
	const FString& GenderChoice,
	int32 Seed,
	float Chaos,
	bool bIncludeOutfit)
{
	if (!OwnerSubsystem)
	{
		return TEXT("{\"ok\":false}");
	}

	UCustomizableObjectInstance* COI = OwnerSubsystem->ResolveCOInstance();
	const UCustomizableObject* CO = COI ? COI->GetCustomizableObject() : nullptr;
	if (!COI || !CO)
	{
		return TEXT("{\"ok\":false}");
	}

	const bool bCurrentFemale = CO->GetName().Contains(TEXT("Female"), ESearchCase::IgnoreCase);
	const EMurimGenderChoice ParsedGender = UMurimCharacterRandomizerLibrary::ParseGenderChoice(GenderChoice);
	const bool bWantFemale = UMurimCharacterRandomizerLibrary::ResolveIsFemaleForRequest(ParsedGender, Seed, bCurrentFemale);

	// Switch Male <-> Female CO seamlessly if requested gender differs from active CO
	if (bWantFemale != bCurrentFemale)
	{
		SetGender(bWantFemale ? TEXT("Female") : TEXT("Male"));
		COI = OwnerSubsystem->ResolveCOInstance();
		CO = COI ? COI->GetCustomizableObject() : nullptr;
		if (!COI || !CO)
		{
			return TEXT("{\"ok\":false}");
		}
	}

	FMurimNpcGenRequest Req;
	Req.Seed = Seed;
	Req.Region = UMurimCharacterRandomizerLibrary::ParseRegion(Region);
	Req.Archetype = UMurimCharacterRandomizerLibrary::ParseArchetype(Archetype);
	Req.Gender = ParsedGender;
	Req.Chaos = FMath::Clamp(Chaos, 0.25f, 1.50f);
	Req.bIncludeOutfit = bIncludeOutfit;
	Req.bIncludeGrooms = true;
	Req.bIncludeDetails = true;

	AActor* CharActor = OwnerSubsystem->ResolveCharacterActor();
	const FMurimGeneratedDnaSummary Summary = UMurimCharacterRandomizerLibrary::ApplyRandomNpcToInstance(COI, CharActor, Req, true);
	OwnerSubsystem->SetLastDnaJson(UMurimCharacterRandomizerLibrary::BuildDnaSummaryJson(Summary));
	return GetFullStateJson();
}

FString UMurimLobbyUIBridge::QuickPlayerRandomize()
{
	const int32 Seed = FMath::RandRange(1000, 999999);
	static const TCHAR* PlayerArchetypes[4] = {
		TEXT("SectDisciple"), TEXT("SwiftAssassin"), TEXT("Scholar"), TEXT("IronBodyBrute")
	};
	const FString Arch = PlayerArchetypes[FMath::RandRange(0, 3)];
	return GenerateRandomNpc(TEXT("Any"), Arch, TEXT("KeepCurrent"), Seed, 0.90f, false);
}

// --- Studio Panel (Animation, Cloth Physics, Camera, 3D Audit) ---
