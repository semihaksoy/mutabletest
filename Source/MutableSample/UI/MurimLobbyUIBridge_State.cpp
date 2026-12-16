#include "UI/MurimLobbyWebUI_Internal.h"

// ============================================================================
// UMurimLobbyUIBridge — Full State Snapshots, State Switching & Enum Cycling
// ============================================================================

void UMurimLobbyUIBridge::Initialize(UMurimLobbyWebUISubsystem* InOwner)
{
	OwnerSubsystem = InOwner;
}

FString UMurimLobbyUIBridge::GetFullStateJson()
{
	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	if (!OwnerSubsystem)
	{
		Root->SetBoolField(TEXT("ready"), false);
		return MurimWebUIInternal::SerializeJsonObject(Root);
	}

	UCustomizableObjectInstance* COI = OwnerSubsystem->ResolveCOInstance();
	const UCustomizableObject* CO = COI ? COI->GetCustomizableObject() : nullptr;
	if (!COI || !CO || CO->GetParameterCount() == 0)
	{
		Root->SetBoolField(TEXT("ready"), false);
		return MurimWebUIInternal::SerializeJsonObject(Root);
	}

	Root->SetBoolField(TEXT("ready"), true);
	Root->SetStringField(TEXT("currentState"), COI->GetCurrentState());

	// 1. States
	TArray<TSharedPtr<FJsonValue>> StatesArr;
	const int32 StateCount = CO->GetStateCount();
	for (int32 i = 0; i < StateCount; ++i)
	{
		const FString StateName = CO->GetStateName(i);
		const FMutableStateUIMetadata SUI = CO->GetStateUIMetadata(StateName);

		TSharedRef<FJsonObject> SObj = MakeShared<FJsonObject>();
		SObj->SetStringField(TEXT("name"), StateName);
		SObj->SetStringField(TEXT("friendly"), SUI.ObjectFriendlyName.IsEmpty() ? StateName : SUI.ObjectFriendlyName);
		if (const FString* Cam = SUI.ExtraInformation.Find(TEXT("CameraSocket")))
		{
			SObj->SetStringField(TEXT("cameraSocket"), *Cam);
		}

		TArray<TSharedPtr<FJsonValue>> StateParams;
		const int32 SPCount = CO->GetStateParameterCount(StateName);
		for (int32 j = 0; j < SPCount; ++j)
		{
			StateParams.Add(MakeShared<FJsonValueString>(CO->GetStateParameterName(StateName, j)));
		}
		SObj->SetArrayField(TEXT("params"), StateParams);
		StatesArr.Add(MakeShared<FJsonValueObject>(SObj));
	}
	Root->SetArrayField(TEXT("states"), StatesArr);

	// 2. Parameters
	TSharedRef<FJsonObject> ParamsObj = MakeShared<FJsonObject>();
	const int32 ParamCount = CO->GetParameterCount();
	for (int32 i = 0; i < ParamCount; ++i)
	{
		const FString PName = CO->GetParameterName(i);
		const EMutableParameterType PType = CO->GetParameterTypeByName(PName);
		const FMutableParamUIMetadata UI = CO->GetParameterUIMetadata(PName);

		TSharedRef<FJsonObject> PObj = MakeShared<FJsonObject>();
		PObj->SetStringField(TEXT("name"), PName);
		PObj->SetStringField(TEXT("friendly"), UI.ObjectFriendlyName.IsEmpty() ? PName : UI.ObjectFriendlyName);
		PObj->SetStringField(TEXT("section"), UI.UISectionName);
		PObj->SetNumberField(TEXT("order"), UI.UIOrder);

		if (PType == EMutableParameterType::Enum)
		{
			PObj->SetStringField(TEXT("type"), TEXT("enum"));
			const int32 OptCount = CO->GetEnumParameterNumValues(PName);
			const FString CurrentOpt = COI->GetEnumParameterSelectedOption(PName);
			int32 SelectedIdx = 0;
			TArray<TSharedPtr<FJsonValue>> OptArr;
			for (int32 k = 0; k < OptCount; ++k)
			{
				const FString OptVal = CO->GetEnumParameterValue(PName, k);
				OptArr.Add(MakeShared<FJsonValueString>(OptVal));
				if (OptVal == CurrentOpt)
				{
					SelectedIdx = k;
				}
			}
			PObj->SetArrayField(TEXT("options"), OptArr);
			PObj->SetStringField(TEXT("value"), CurrentOpt);
			PObj->SetNumberField(TEXT("selectedIndex"), SelectedIdx);
			PObj->SetNumberField(TEXT("defaultIndex"), CO->GetEnumParameterDefaultValue(PName));
		}
		else if (PType == EMutableParameterType::Float)
		{
			PObj->SetStringField(TEXT("type"), TEXT("float"));
			float MinV = UI.MinimumValue;
			float MaxV = UI.MaximumValue;
			if (MaxV <= MinV)
			{
				MinV = 0.0f;
				MaxV = 1.0f;
			}
			PObj->SetNumberField(TEXT("min"), MinV);
			PObj->SetNumberField(TEXT("max"), MaxV);
			PObj->SetNumberField(TEXT("value"), COI->GetFloatParameterSelectedOption(PName));
			PObj->SetNumberField(TEXT("default"), CO->GetFloatParameterDefaultValue(PName));
		}
		else if (PType == EMutableParameterType::Color)
		{
			PObj->SetStringField(TEXT("type"), TEXT("color"));
			const FLinearColor CurCol = COI->GetColorParameterSelectedOption(PName);
			const FLinearColor DefCol = CO->GetColorParameterDefaultValue(PName);
			PObj->SetStringField(TEXT("hex"), MurimWebUIInternal::LinearToHexSRGB(CurCol));
			PObj->SetStringField(TEXT("defaultHex"), MurimWebUIInternal::LinearToHexSRGB(DefCol));
		}
		else if (PType == EMutableParameterType::Bool)
		{
			PObj->SetStringField(TEXT("type"), TEXT("bool"));
			PObj->SetBoolField(TEXT("value"), COI->GetBoolParameterSelectedOption(PName));
			PObj->SetBoolField(TEXT("default"), CO->GetBoolParameterDefaultValue(PName));
		}
		else
		{
			continue;
		}

		ParamsObj->SetObjectField(PName, PObj);
	}
	Root->SetObjectField(TEXT("params"), ParamsObj);

	// 3. 2-Stat Physique Snapshot + Height Scale + Gender
	const float CurFat = CO->ContainsParameter(TEXT("PhysiqueFat"))
		? COI->GetFloatParameterSelectedOption(TEXT("PhysiqueFat")) : 0.5f;
	const float CurMuscle = CO->ContainsParameter(TEXT("PhysiqueMuscle"))
		? COI->GetFloatParameterSelectedOption(TEXT("PhysiqueMuscle")) : 0.0f;
	Root->SetObjectField(TEXT("physique"), MurimWebUIInternal::BuildPhysiqueJson(CurFat, CurMuscle, COI));

	const bool bIsFemale = CO->GetName().Contains(TEXT("Female"), ESearchCase::IgnoreCase);
	const float BaseHeightCm = bIsFemale ? 168.3f : 180.0f;
	float HeightScale = 1.0f;
	if (AActor* CharA = OwnerSubsystem->ResolveCharacterActor())
	{
		HeightScale = FMath::Clamp((float)CharA->GetActorScale3D().Z, 0.92f, 1.08f);
	}
	Root->SetStringField(TEXT("gender"), bIsFemale ? TEXT("Female") : TEXT("Male"));
	Root->SetNumberField(TEXT("heightScale"), HeightScale);
	Root->SetNumberField(TEXT("baseHeightCm"), BaseHeightCm);
	Root->SetNumberField(TEXT("heightCm"), FMath::RoundToFloat(BaseHeightCm * HeightScale * 10.0f) / 10.0f);

	// 4. Studio Status
	TSharedPtr<FJsonObject> StudioObj;
	{
		const FString StudioStr = GetStudioStatusJson();
		TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(StudioStr);
		FJsonSerializer::Deserialize(Reader, StudioObj);
	}
	if (StudioObj.IsValid())
	{
		Root->SetObjectField(TEXT("studio"), StudioObj.ToSharedRef());
	}

	// 5. Last Paket 3 Generated DNA Summary (if any)
	if (!OwnerSubsystem->GetLastDnaJson().IsEmpty())
	{
		TSharedPtr<FJsonObject> DnaObj;
		TSharedRef<TJsonReader<>> DnaReader = TJsonReaderFactory<>::Create(OwnerSubsystem->GetLastDnaJson());
		if (FJsonSerializer::Deserialize(DnaReader, DnaObj) && DnaObj.IsValid())
		{
			Root->SetObjectField(TEXT("lastDna"), DnaObj.ToSharedRef());
		}
	}

	return MurimWebUIInternal::SerializeJsonObject(Root);
}

FString UMurimLobbyUIBridge::GetStudioStatusJson()
{
	TSharedRef<FJsonObject> Studio = MakeShared<FJsonObject>();
	if (!OwnerSubsystem)
	{
		return MurimWebUIInternal::SerializeJsonObject(Studio);
	}

	const TArray<FMurimStudioAnimEntry>& Anims = OwnerSubsystem->GetStudioAnimations();
	TArray<TSharedPtr<FJsonValue>> AnimArr;
	for (const FMurimStudioAnimEntry& E : Anims)
	{
		TSharedRef<FJsonObject> AObj = MakeShared<FJsonObject>();
		AObj->SetNumberField(TEXT("index"), E.Index);
		AObj->SetStringField(TEXT("id"), E.Id);
		AObj->SetStringField(TEXT("name"), E.DisplayName);
		AObj->SetStringField(TEXT("category"), E.Category);
		AnimArr.Add(MakeShared<FJsonValueObject>(AObj));
	}
	Studio->SetArrayField(TEXT("animations"), AnimArr);

	const int32 CurIdx = OwnerSubsystem->GetCurrentAnimIndex();
	Studio->SetNumberField(TEXT("animIndex"), CurIdx);
	Studio->SetStringField(TEXT("animName"), Anims.IsValidIndex(CurIdx) ? Anims[CurIdx].DisplayName : TEXT("A-Pose"));
	Studio->SetBoolField(TEXT("animPlaying"), OwnerSubsystem->IsAnimPlaying());
	Studio->SetBoolField(TEXT("animPaused"), OwnerSubsystem->IsAnimPaused());
	Studio->SetNumberField(TEXT("animSpeed"), OwnerSubsystem->GetAnimSpeed());

	float AnimTime = OwnerSubsystem->GetSavedAnimPosition();
	float AnimDuration = 0.0f;
	if (USkeletalMeshComponent* Body = OwnerSubsystem->ResolveBodyMeshComponent())
	{
		if (CurIdx > 0 && Anims.IsValidIndex(CurIdx))
		{
			if (UAnimSequence* Seq = LoadObject<UAnimSequence>(nullptr, *Anims[CurIdx].AssetPath))
			{
				AnimDuration = Seq->GetPlayLength();
			}
			if (Body->GetAnimationMode() == EAnimationMode::AnimationSingleNode && Body->GetSingleNodeInstance())
			{
				AnimTime = Body->GetPosition();
			}
		}
		else
		{
			AnimTime = 0.0f;
		}
	}
	Studio->SetNumberField(TEXT("animTime"), AnimTime);
	Studio->SetNumberField(TEXT("animDuration"), AnimDuration);

	Studio->SetBoolField(TEXT("clothEnabled"), OwnerSubsystem->IsClothEnabled());
	Studio->SetBoolField(TEXT("capPhysicsEnabled"), OwnerSubsystem->IsCapPhysicsEnabled());
	Studio->SetBoolField(TEXT("drawCapsules"), OwnerSubsystem->IsDrawCapsules());
	Studio->SetBoolField(TEXT("backstopEnabled"), OwnerSubsystem->IsBackstopEnabled());
	Studio->SetBoolField(TEXT("leftCollapsed"), OwnerSubsystem->IsLeftCollapsed());
	Studio->SetBoolField(TEXT("rightCollapsed"), OwnerSubsystem->IsRightCollapsed());
	Studio->SetStringField(TEXT("camPreset"), OwnerSubsystem->GetCurrentCameraPreset());
	Studio->SetStringField(TEXT("lightingPreset"), OwnerSubsystem->GetCurrentLightingPreset());
	Studio->SetNumberField(TEXT("camYaw"), OwnerSubsystem->GetCameraRelYawDeg());
	Studio->SetNumberField(TEXT("camPitch"), OwnerSubsystem->GetCameraOrbitPitchDeg());
	Studio->SetNumberField(TEXT("camPanX"), OwnerSubsystem->GetCameraPanRightCm());
	Studio->SetNumberField(TEXT("camPanY"), OwnerSubsystem->GetCameraPanUpCm());
	OwnerSubsystem->AppendLodTelemetryToJson(Studio);

	return MurimWebUIInternal::SerializeJsonObject(Studio);
}

FString UMurimLobbyUIBridge::SwitchState(const FString& StateName)
{
	TSharedRef<FJsonObject> Res = MakeShared<FJsonObject>();
	if (!OwnerSubsystem)
	{
		Res->SetBoolField(TEXT("ok"), false);
		return MurimWebUIInternal::SerializeJsonObject(Res);
	}

	if (UCustomizableObjectInstance* COI = OwnerSubsystem->ResolveCOInstance())
	{
		COI->SetCurrentState(StateName);
	}
	OwnerSubsystem->SyncLegacyStateCamera(StateName);

	Res->SetBoolField(TEXT("ok"), true);
	Res->SetStringField(TEXT("state"), StateName);
	return MurimWebUIInternal::SerializeJsonObject(Res);
}

FString UMurimLobbyUIBridge::CycleEnumParam(const FString& ParamName, int32 Delta)
{
	TSharedRef<FJsonObject> Res = MakeShared<FJsonObject>();
	UCustomizableObjectInstance* COI = OwnerSubsystem ? OwnerSubsystem->ResolveCOInstance() : nullptr;
	const UCustomizableObject* CO = COI ? COI->GetCustomizableObject() : nullptr;
	if (!COI || !CO || !CO->ContainsParameter(ParamName))
	{
		Res->SetBoolField(TEXT("ok"), false);
		return MurimWebUIInternal::SerializeJsonObject(Res);
	}

	const int32 Count = CO->GetEnumParameterNumValues(ParamName);
	if (Count <= 0)
	{
		Res->SetBoolField(TEXT("ok"), false);
		return MurimWebUIInternal::SerializeJsonObject(Res);
	}

	const FString CurrentOpt = COI->GetEnumParameterSelectedOption(ParamName);
	int32 CurIdx = 0;
	for (int32 i = 0; i < Count; ++i)
	{
		if (CO->GetEnumParameterValue(ParamName, i) == CurrentOpt)
		{
			CurIdx = i;
			break;
		}
	}

	const int32 Step = (Delta == 0) ? 1 : Delta;
	const int32 NewIdx = ((CurIdx + Step) % Count + Count) % Count;
	const FString NewOpt = CO->GetEnumParameterValue(ParamName, NewIdx);

	COI->SetEnumParameterSelectedOption(ParamName, NewOpt);
	COI->UpdateSkeletalMeshAsync(true, true);

	Res->SetBoolField(TEXT("ok"), true);
	Res->SetStringField(TEXT("param"), ParamName);
	Res->SetNumberField(TEXT("index"), NewIdx);
	Res->SetNumberField(TEXT("count"), Count);
	Res->SetStringField(TEXT("option"), NewOpt);
	return MurimWebUIInternal::SerializeJsonObject(Res);
}

FString UMurimLobbyUIBridge::SetEnumParam(const FString& ParamName, const FString& OptionName)
{
	TSharedRef<FJsonObject> Res = MakeShared<FJsonObject>();
	UCustomizableObjectInstance* COI = OwnerSubsystem ? OwnerSubsystem->ResolveCOInstance() : nullptr;
	const UCustomizableObject* CO = COI ? COI->GetCustomizableObject() : nullptr;
	if (!COI || !CO || !CO->ContainsParameter(ParamName))
	{
		Res->SetBoolField(TEXT("ok"), false);
		return MurimWebUIInternal::SerializeJsonObject(Res);
	}

	const int32 Count = CO->GetEnumParameterNumValues(ParamName);
	int32 FoundIdx = -1;
	for (int32 i = 0; i < Count; ++i)
	{
		if (CO->GetEnumParameterValue(ParamName, i) == OptionName)
		{
			FoundIdx = i;
			break;
		}
	}
	if (FoundIdx < 0)
	{
		Res->SetBoolField(TEXT("ok"), false);
		return MurimWebUIInternal::SerializeJsonObject(Res);
	}

	COI->SetEnumParameterSelectedOption(ParamName, OptionName);
	COI->UpdateSkeletalMeshAsync(true, true);

	Res->SetBoolField(TEXT("ok"), true);
	Res->SetStringField(TEXT("param"), ParamName);
	Res->SetNumberField(TEXT("index"), FoundIdx);
	Res->SetNumberField(TEXT("count"), Count);
	Res->SetStringField(TEXT("option"), OptionName);
	return MurimWebUIInternal::SerializeJsonObject(Res);
}
