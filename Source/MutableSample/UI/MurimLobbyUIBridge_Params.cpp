#include "UI/MurimLobbyWebUI_Internal.h"

// ============================================================================
// UMurimLobbyUIBridge — Float, Physique, Height, Gender, Dye, Color & Bool Ops
// ============================================================================

FString UMurimLobbyUIBridge::SetFloatParam(const FString& ParamName, float Value)
{
	TSharedRef<FJsonObject> Res = MakeShared<FJsonObject>();
	UCustomizableObjectInstance* COI = OwnerSubsystem ? OwnerSubsystem->ResolveCOInstance() : nullptr;
	const UCustomizableObject* CO = COI ? COI->GetCustomizableObject() : nullptr;
	if (!COI || !CO || !CO->ContainsParameter(ParamName))
	{
		Res->SetBoolField(TEXT("ok"), false);
		return MurimWebUIInternal::SerializeJsonObject(Res);
	}

	const FMutableParamUIMetadata UI = CO->GetParameterUIMetadata(ParamName);
	const float MinV = (UI.MaximumValue > UI.MinimumValue) ? UI.MinimumValue : 0.0f;
	const float MaxV = (UI.MaximumValue > UI.MinimumValue) ? UI.MaximumValue : 1.0f;
	const float Clamped = FMath::Clamp(Value, MinV, MaxV);

	COI->SetFloatParameterSelectedOption(ParamName, Clamped);

	if (ParamName == TEXT("PhysiqueFat"))
	{
		const float Muscle = CO->ContainsParameter(TEXT("PhysiqueMuscle"))
			? COI->GetFloatParameterSelectedOption(TEXT("PhysiqueMuscle")) : 0.0f;
		const float CurAge = CO->ContainsParameter(TEXT("AgeWeight"))
			? COI->GetFloatParameterSelectedOption(TEXT("AgeWeight")) : 0.0f;
		const FMurimPhysiqueMorphWeights W = UMurimMutableTestLibrary::ComputeMurimPhysiqueWeights(Clamped, Muscle);
		const MurimWebUIInternal::FMurimHybridAgeProfile AP = MurimWebUIInternal::ComputeHybridAgeProfile(CurAge, Clamped);
		if (CO->ContainsParameter(TEXT("Face_Fat")))
		{
			COI->SetFloatParameterSelectedOption(TEXT("Face_Fat"), W.FaceFat);
		}
		if (CO->ContainsParameter(TEXT("Face_Gaunt")))
		{
			const FMutableParamUIMetadata GMeta = CO->GetParameterUIMetadata(TEXT("Face_Gaunt"));
			const float GMax = (GMeta.MaximumValue > GMeta.MinimumValue) ? GMeta.MaximumValue : 1.8f;
			COI->SetFloatParameterSelectedOption(TEXT("Face_Gaunt"), FMath::Clamp(W.FaceGaunt + AP.AgeFaceGauntAdd, 0.0f, GMax));
		}
	}

	TSharedPtr<FJsonObject> AgeHybridSynced;
	if (ParamName == TEXT("AgeWeight"))
	{
		AgeHybridSynced = MurimWebUIInternal::ApplyHybridAgeToInstance(COI, Clamped);
	}

	COI->UpdateSkeletalMeshAsync(true, true);

	Res->SetBoolField(TEXT("ok"), true);
	Res->SetStringField(TEXT("param"), ParamName);
	Res->SetNumberField(TEXT("value"), Clamped);

	if (AgeHybridSynced.IsValid())
	{
		Res->SetObjectField(TEXT("hybridSync"), AgeHybridSynced.ToSharedRef());
	}

	if (ParamName == TEXT("PhysiqueFat") || ParamName == TEXT("PhysiqueMuscle")
		|| ParamName == TEXT("Face_Fat") || ParamName == TEXT("Face_Gaunt")
		|| ParamName == TEXT("AgeWeight"))
	{
		const float Fat = CO->ContainsParameter(TEXT("PhysiqueFat"))
			? COI->GetFloatParameterSelectedOption(TEXT("PhysiqueFat")) : 0.5f;
		const float Muscle = CO->ContainsParameter(TEXT("PhysiqueMuscle"))
			? COI->GetFloatParameterSelectedOption(TEXT("PhysiqueMuscle")) : 0.0f;
		Res->SetObjectField(TEXT("physique"), MurimWebUIInternal::BuildPhysiqueJson(Fat, Muscle, COI));
	}

	return MurimWebUIInternal::SerializeJsonObject(Res);
}

FString UMurimLobbyUIBridge::SetPhysique(float PhysiqueFat, float PhysiqueMuscle)
{
	TSharedRef<FJsonObject> Res = MakeShared<FJsonObject>();
	UCustomizableObjectInstance* COI = OwnerSubsystem ? OwnerSubsystem->ResolveCOInstance() : nullptr;
	if (!COI)
	{
		Res->SetBoolField(TEXT("ok"), false);
		return MurimWebUIInternal::SerializeJsonObject(Res);
	}

	const float F = FMath::Clamp(PhysiqueFat, 0.0f, 1.0f);
	const float M = FMath::Clamp(PhysiqueMuscle, 0.0f, 1.0f);
	UMurimMutableTestLibrary::SetMurimPhysiqueOnInstance(COI, F, M, false, true);
	if (const UCustomizableObject* CO = COI->GetCustomizableObject())
	{
		if (CO->ContainsParameter(TEXT("AgeWeight")) && CO->ContainsParameter(TEXT("Face_Gaunt")))
		{
			const float CurAge = COI->GetFloatParameterSelectedOption(TEXT("AgeWeight"));
			if (CurAge > 0.01f)
			{
				const FMurimPhysiqueMorphWeights W = UMurimMutableTestLibrary::ComputeMurimPhysiqueWeights(F, M);
				const MurimWebUIInternal::FMurimHybridAgeProfile AP = MurimWebUIInternal::ComputeHybridAgeProfile(CurAge, F);
				const FMutableParamUIMetadata GMeta = CO->GetParameterUIMetadata(TEXT("Face_Gaunt"));
				const float GMax = (GMeta.MaximumValue > GMeta.MinimumValue) ? GMeta.MaximumValue : 1.8f;
				COI->SetFloatParameterSelectedOption(TEXT("Face_Gaunt"), FMath::Clamp(W.FaceGaunt + AP.AgeFaceGauntAdd, 0.0f, GMax));
			}
		}
	}
	COI->UpdateSkeletalMeshAsync(true, true);

	Res->SetBoolField(TEXT("ok"), true);
	Res->SetObjectField(TEXT("physique"), MurimWebUIInternal::BuildPhysiqueJson(F, M, COI));
	return MurimWebUIInternal::SerializeJsonObject(Res);
}

FString UMurimLobbyUIBridge::SetHeightScale(float HeightScale)
{
	TSharedRef<FJsonObject> Res = MakeShared<FJsonObject>();
	AActor* CharA = OwnerSubsystem ? OwnerSubsystem->ResolveCharacterActor() : nullptr;
	if (!CharA)
	{
		Res->SetBoolField(TEXT("ok"), false);
		return MurimWebUIInternal::SerializeJsonObject(Res);
	}

	const float Clamped = FMath::Clamp(HeightScale, 0.92f, 1.08f);
	CharA->SetActorScale3D(FVector(Clamped, Clamped, Clamped));
	if (USkeletalMeshComponent* Body = OwnerSubsystem->ResolveBodyMeshComponent())
	{
		Body->ForceClothNextUpdateTeleportAndReset();
	}

	UCustomizableObjectInstance* COI = OwnerSubsystem->ResolveCOInstance();
	const UCustomizableObject* CO = COI ? COI->GetCustomizableObject() : nullptr;
	const bool bIsFemale = (CO && CO->GetName().Contains(TEXT("Female"), ESearchCase::IgnoreCase));
	const float BaseCm = bIsFemale ? 168.3f : 180.0f;

	Res->SetBoolField(TEXT("ok"), true);
	Res->SetNumberField(TEXT("heightScale"), Clamped);
	Res->SetNumberField(TEXT("baseHeightCm"), BaseCm);
	Res->SetNumberField(TEXT("heightCm"), FMath::RoundToFloat(BaseCm * Clamped * 10.0f) / 10.0f);
	return MurimWebUIInternal::SerializeJsonObject(Res);
}

FString UMurimLobbyUIBridge::SetGender(const FString& Gender)
{
	if (!OwnerSubsystem)
	{
		return TEXT("{\"ok\":false}");
	}
	UCustomizableSkeletalComponent* MutComp = OwnerSubsystem->ResolveCustomizableComponent();
	if (!MutComp)
	{
		return TEXT("{\"ok\":false}");
	}

	const bool bWantFemale = Gender.Equals(TEXT("Female"), ESearchCase::IgnoreCase);
	const TCHAR* TargetCOPath = bWantFemale
		? TEXT("/Game/MurimSim/Mutable/CO_MurimBase_Female.CO_MurimBase_Female")
		: TEXT("/Game/MurimSim/Mutable/CO_MurimBase_Male.CO_MurimBase_Male");

	UCustomizableObject* TargetCO = LoadObject<UCustomizableObject>(nullptr, TargetCOPath);
	if (!TargetCO)
	{
		return TEXT("{\"ok\":false,\"error\":\"target_co_missing\"}");
	}
	if (!TargetCO->IsCompiled())
	{
		FCompileParams SyncParams;
		SyncParams.bSkipIfCompiled = true;
		SyncParams.bSkipIfNotOutOfDate = true;
		SyncParams.bAsync = false;
		TargetCO->Compile(SyncParams);
	}
	if (!TargetCO->IsCompiled())
	{
		return TEXT("{\"ok\":false,\"error\":\"target_co_unavailable\"}");
	}

	UCustomizableObjectInstance* OldCOI = MutComp->GetCustomizableObjectInstance();
	const UCustomizableObject* OldCO = OldCOI ? OldCOI->GetCustomizableObject() : nullptr;
	const FString PrevState = OldCOI ? OldCOI->GetCurrentState() : TEXT("Outfit");

	UCustomizableObjectInstance* NewCOI = TargetCO->CreateInstance();
	if (!NewCOI)
	{
		return TEXT("{\"ok\":false}");
	}
	FString TargetState = PrevState.IsEmpty() ? TEXT("Outfit") : PrevState;
	bool bHasTargetState = false;
	for (int32 i = 0; i < TargetCO->GetStateCount(); ++i)
	{
		if (TargetCO->GetStateName(i) == TargetState)
		{
			bHasTargetState = true;
			break;
		}
	}
	NewCOI->SetCurrentState(bHasTargetState ? TargetState : TEXT("Outfit"));

	if (OldCOI && OldCO)
	{
		const float Fat = OldCO->ContainsParameter(TEXT("PhysiqueFat")) ? OldCOI->GetFloatParameterSelectedOption(TEXT("PhysiqueFat")) : 0.5f;
		const float Mus = OldCO->ContainsParameter(TEXT("PhysiqueMuscle")) ? OldCOI->GetFloatParameterSelectedOption(TEXT("PhysiqueMuscle")) : 0.0f;
		UMurimMutableTestLibrary::SetMurimPhysiqueOnInstance(NewCOI, Fat, Mus, false, true);

		if (OldCO->ContainsParameter(TEXT("Face_Fat")) && TargetCO->ContainsParameter(TEXT("Face_Fat")))
		{
			NewCOI->SetFloatParameterSelectedOption(TEXT("Face_Fat"), OldCOI->GetFloatParameterSelectedOption(TEXT("Face_Fat")));
		}
		if (OldCO->ContainsParameter(TEXT("Face_Gaunt")) && TargetCO->ContainsParameter(TEXT("Face_Gaunt")))
		{
			NewCOI->SetFloatParameterSelectedOption(TEXT("Face_Gaunt"), OldCOI->GetFloatParameterSelectedOption(TEXT("Face_Gaunt")));
		}

		static const TCHAR* SharedSkinFloats[] = {
			TEXT("AgeWeight"), TEXT("AgeNormalStrength"), TEXT("Melanin"), TEXT("SkinRoughness"), TEXT("WrinkleStyle"),
			TEXT("SaltPepper_Mix"), TEXT("ScleraWear"), TEXT("ScleraVeins"), TEXT("LimbalRing"), TEXT("IrisStyle"),
			TEXT("BodyTattooStyle"), TEXT("BodyTattooOpacity"), TEXT("FaceTattooStyle"), TEXT("FaceTattooOpacity"),
			TEXT("FrecklesStyle"), TEXT("FrecklesIntensity"),
			TEXT("Sculpt_LipFullness"), TEXT("Sculpt_EarSize"), TEXT("Sculpt_NoseLength"), TEXT("Sculpt_EyeSize"), TEXT("EyeBlink")
		};
		for (const TCHAR* P : SharedSkinFloats)
		{
			if (OldCO->ContainsParameter(P) && TargetCO->ContainsParameter(P))
			{
				NewCOI->SetFloatParameterSelectedOption(P, OldCOI->GetFloatParameterSelectedOption(P));
			}
		}
		if (OldCO->ContainsParameter(TEXT("TattooInkColor")) && TargetCO->ContainsParameter(TEXT("TattooInkColor")))
		{
			NewCOI->SetColorParameterSelectedOption(TEXT("TattooInkColor"), OldCOI->GetColorParameterSelectedOption(TEXT("TattooInkColor")));
		}
		if (OldCO->ContainsParameter(TEXT("SkinTintRGB")) && TargetCO->ContainsParameter(TEXT("SkinTintRGB")))
		{
			NewCOI->SetColorParameterSelectedOption(TEXT("SkinTintRGB"), OldCOI->GetColorParameterSelectedOption(TEXT("SkinTintRGB")));
		}
		if (OldCO->ContainsParameter(TEXT("FaceSkinIndex")) && TargetCO->ContainsParameter(TEXT("FaceSkinIndex")))
		{
			const FMutableParamUIMetadata TargetUI = TargetCO->GetParameterUIMetadata(TEXT("FaceSkinIndex"));
			const float TargetMax = (TargetUI.MaximumValue > TargetUI.MinimumValue) ? TargetUI.MaximumValue : 7.0f;
			const float ClampedIdx = FMath::Clamp(OldCOI->GetFloatParameterSelectedOption(TEXT("FaceSkinIndex")), 0.0f, TargetMax);
			NewCOI->SetFloatParameterSelectedOption(TEXT("FaceSkinIndex"), ClampedIdx);
		}
		if (OldCO->ContainsParameter(TEXT("FaceSkinMix")) && TargetCO->ContainsParameter(TEXT("FaceSkinMix")))
		{
			NewCOI->SetFloatParameterSelectedOption(TEXT("FaceSkinMix"), OldCOI->GetFloatParameterSelectedOption(TEXT("FaceSkinMix")));
		}

		static const TCHAR* SharedEnums[] = { TEXT("Outfit_Head"), TEXT("Outfit_Torso"), TEXT("Outfit_Hands"), TEXT("Outfit_Legs"), TEXT("Outfit_Feet") };
		for (const TCHAR* P : SharedEnums)
		{
			if (OldCO->ContainsParameter(P) && TargetCO->ContainsParameter(P))
			{
				const FString Val = OldCOI->GetEnumParameterSelectedOption(P);
				if (!Val.IsEmpty())
				{
					NewCOI->SetEnumParameterSelectedOption(P, Val);
				}
			}
		}
		static const TCHAR* SharedColors[] = {
			TEXT("DyePrimaryRGB"), TEXT("DyeSecondaryRGB"), TEXT("DyeAccentRGB"),
			TEXT("LowerDyePrimaryRGB"), TEXT("LowerDyeSecondaryRGB"), TEXT("LowerDyeAccentRGB"),
			TEXT("DirtTintRGB"),
		};
		for (const TCHAR* P : SharedColors)
		{
			if (OldCO->ContainsParameter(P) && TargetCO->ContainsParameter(P))
			{
				NewCOI->SetColorParameterSelectedOption(P, OldCOI->GetColorParameterSelectedOption(P));
			}
		}
		static const TCHAR* SharedOutfitFloats[] = {
			TEXT("DyeStrength"), TEXT("LowerDyeStrength"), TEXT("PatternStyle"), TEXT("PatternStrength"),
			TEXT("PatternTiling"), TEXT("TrimPatternStrength"), TEXT("FabricRoughnessBias"),
			TEXT("FabricFade"), TEXT("HemDirtAmount"), TEXT("GrungeAmount"),
		};
		for (const TCHAR* P : SharedOutfitFloats)
		{
			if (OldCO->ContainsParameter(P) && TargetCO->ContainsParameter(P))
			{
				NewCOI->SetFloatParameterSelectedOption(P, OldCOI->GetFloatParameterSelectedOption(P));
			}
		}
	}

	if (AActor* CharA = OwnerSubsystem->ResolveCharacterActor())
	{
		TArray<UCustomizableSkeletalComponent*> AllMutComps;
		CharA->GetComponents<UCustomizableSkeletalComponent>(AllMutComps);
		for (UCustomizableSkeletalComponent* MC : AllMutComps)
		{
			if (MC)
			{
				MC->SetCustomizableObjectInstance(NewCOI);
			}
		}
	}
	else
	{
		MutComp->SetCustomizableObjectInstance(NewCOI);
	}
	NewCOI->UpdateSkeletalMeshAsync(true, true);
	return GetFullStateJson();
}

FString UMurimLobbyUIBridge::ApplyDyePreset(float Strength, float R1, float G1, float B1, float R2, float G2, float B2, float R3, float G3, float B3)
{
	UCustomizableObjectInstance* COI = OwnerSubsystem ? OwnerSubsystem->ResolveCOInstance() : nullptr;
	const UCustomizableObject* CO = COI ? COI->GetCustomizableObject() : nullptr;
	if (!COI || !CO)
	{
		return TEXT("{\"ok\":false}");
	}

	const float ClampedStr = FMath::Clamp(Strength, 0.0f, 1.0f);
	const FLinearColor C1 = MurimWebUIInternal::SRGBFloatsToLinear(R1, G1, B1, 1.0f);
	const FLinearColor C2 = MurimWebUIInternal::SRGBFloatsToLinear(R2, G2, B2, 1.0f);
	const FLinearColor C3 = MurimWebUIInternal::SRGBFloatsToLinear(R3, G3, B3, 1.0f);
	if (CO->ContainsParameter(TEXT("DyePrimaryRGB"))) COI->SetColorParameterSelectedOption(TEXT("DyePrimaryRGB"), C1);
	if (CO->ContainsParameter(TEXT("DyeSecondaryRGB"))) COI->SetColorParameterSelectedOption(TEXT("DyeSecondaryRGB"), C2);
	if (CO->ContainsParameter(TEXT("DyeAccentRGB"))) COI->SetColorParameterSelectedOption(TEXT("DyeAccentRGB"), C3);
	if (CO->ContainsParameter(TEXT("DyeStrength"))) COI->SetFloatParameterSelectedOption(TEXT("DyeStrength"), ClampedStr);
	if (CO->ContainsParameter(TEXT("LowerDyePrimaryRGB"))) COI->SetColorParameterSelectedOption(TEXT("LowerDyePrimaryRGB"), C1);
	if (CO->ContainsParameter(TEXT("LowerDyeSecondaryRGB"))) COI->SetColorParameterSelectedOption(TEXT("LowerDyeSecondaryRGB"), C2);
	if (CO->ContainsParameter(TEXT("LowerDyeAccentRGB"))) COI->SetColorParameterSelectedOption(TEXT("LowerDyeAccentRGB"), C3);
	if (CO->ContainsParameter(TEXT("LowerDyeStrength"))) COI->SetFloatParameterSelectedOption(TEXT("LowerDyeStrength"), ClampedStr);
	COI->UpdateSkeletalMeshAsync(true, true);
	return GetFullStateJson();
}

FString UMurimLobbyUIBridge::SetColorParam(const FString& ParamName, float R, float G, float B, float A)
{
	TSharedRef<FJsonObject> Res = MakeShared<FJsonObject>();
	UCustomizableObjectInstance* COI = OwnerSubsystem ? OwnerSubsystem->ResolveCOInstance() : nullptr;
	const UCustomizableObject* CO = COI ? COI->GetCustomizableObject() : nullptr;
	if (!COI || !CO || !CO->ContainsParameter(ParamName))
	{
		Res->SetBoolField(TEXT("ok"), false);
		return MurimWebUIInternal::SerializeJsonObject(Res);
	}

	const FLinearColor Lin = MurimWebUIInternal::SRGBFloatsToLinear(R, G, B, A);
	COI->SetColorParameterSelectedOption(ParamName, Lin);
	COI->UpdateSkeletalMeshAsync(true, true);

	Res->SetBoolField(TEXT("ok"), true);
	Res->SetStringField(TEXT("param"), ParamName);
	Res->SetStringField(TEXT("hex"), MurimWebUIInternal::LinearToHexSRGB(Lin));
	return MurimWebUIInternal::SerializeJsonObject(Res);
}

FString UMurimLobbyUIBridge::SetBoolParam(const FString& ParamName, bool bValue)
{
	TSharedRef<FJsonObject> Res = MakeShared<FJsonObject>();
	UCustomizableObjectInstance* COI = OwnerSubsystem ? OwnerSubsystem->ResolveCOInstance() : nullptr;
	const UCustomizableObject* CO = COI ? COI->GetCustomizableObject() : nullptr;
	if (!COI || !CO || !CO->ContainsParameter(ParamName))
	{
		Res->SetBoolField(TEXT("ok"), false);
		return MurimWebUIInternal::SerializeJsonObject(Res);
	}

	COI->SetBoolParameterSelectedOption(ParamName, bValue);
	COI->UpdateSkeletalMeshAsync(true, true);

	Res->SetBoolField(TEXT("ok"), true);
	Res->SetStringField(TEXT("param"), ParamName);
	Res->SetBoolField(TEXT("value"), bValue);
	return MurimWebUIInternal::SerializeJsonObject(Res);
}
