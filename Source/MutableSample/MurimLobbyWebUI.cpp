// Copyright MurimSim. WebBrowserWidget (HTML/CSS/JS) Character Creator & Refactored Studio Panel.

#include "MurimLobbyWebUI.h"

#include "MurimCharacterRandomizer.h"
#include "MurimClothSyncComponent.h"
#include "MurimClothingAuditLibrary.h"
#include "MurimMutableTestLibrary.h"

#if WITH_EDITOR
#include "Engine/TextureRenderTarget2D.h"
#include "HAL/FileManager.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Misc/FileHelper.h"
#include "Modules/ModuleManager.h"
#include "RenderingThread.h"
#include "Slate/WidgetRenderer.h"
#include "TextureResource.h"
#endif

#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "InputCoreTypes.h"
#include "Misc/DateTime.h"
#include "Misc/Paths.h"
#include "MuCO/CustomizableObject.h"
#include "MuCO/CustomizableObjectInstance.h"
#include "MuCO/CustomizableObjectParameterTypeDefinitions.h"
#include "MuCO/CustomizableObjectUIData.h"
#include "MuCO/CustomizableSkeletalComponent.h"
#include "SWebBrowser.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SOverlay.h"

DEFINE_LOG_CATEGORY_STATIC(LogMurimWebUI, Log, All);

namespace MurimWebUIInternal
{
	static TAutoConsoleVariable<int32> CVarMurimUseLegacyUI(
		TEXT("murim.UseLegacyUI"),
		0,
		TEXT("0 = Use Murim HTML/CSS WebBrowserWidget UI (default), 1 = Restore legacy MutableSample UMG UI."),
		ECVF_Default);

	static FString SerializeJsonObject(const TSharedRef<FJsonObject>& Obj)
	{
		FString Out;
		TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer =
			TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out);
		FJsonSerializer::Serialize(Obj, Writer);
		return Out;
	}

	static FString LinearToHexSRGB(const FLinearColor& Lin)
	{
		const FColor Srgb = Lin.ToFColor(true);
		return FString::Printf(TEXT("#%02x%02x%02x"), Srgb.R, Srgb.G, Srgb.B);
	}

	static FLinearColor SRGBFloatsToLinear(float R, float G, float B, float A)
	{
		const uint8 R8 = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(R * 255.0f), 0, 255));
		const uint8 G8 = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(G * 255.0f), 0, 255));
		const uint8 B8 = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(B * 255.0f), 0, 255));
		const uint8 A8 = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(A * 255.0f), 0, 255));
		FLinearColor Lin(FColor(R8, G8, B8, A8));
		Lin.A = FMath::Clamp(A, 0.0f, 1.0f);
		return Lin;
	}

	static TSharedRef<FJsonObject> BuildPhysiqueJson(float Fat, float Muscle, const UCustomizableObjectInstance* COI = nullptr)
	{
		const float Fat01 = FMath::Clamp(Fat, 0.0f, 1.0f);
		const float Mus01 = FMath::Clamp(Muscle, 0.0f, 1.0f);
		const FMurimPhysiqueMorphWeights W = UMurimMutableTestLibrary::ComputeMurimPhysiqueWeights(Fat01, Mus01);
		float ActiveFaceFat = W.FaceFat;
		float ActiveFaceGaunt = W.FaceGaunt;
		if (COI)
		{
			if (const UCustomizableObject* CO = COI->GetCustomizableObject())
			{
				if (CO->ContainsParameter(TEXT("Face_Fat")))
				{
					ActiveFaceFat = COI->GetFloatParameterSelectedOption(TEXT("Face_Fat"));
				}
				if (CO->ContainsParameter(TEXT("Face_Gaunt")))
				{
					ActiveFaceGaunt = COI->GetFloatParameterSelectedOption(TEXT("Face_Gaunt"));
				}
			}
		}

		TSharedRef<FJsonObject> Obj = MakeShared<FJsonObject>();
		Obj->SetNumberField(TEXT("fat"), Fat01);
		Obj->SetNumberField(TEXT("muscle"), Mus01);

		TSharedRef<FJsonObject> WObj = MakeShared<FJsonObject>();
		WObj->SetNumberField(TEXT("skinny"), W.BodySkinny);
		WObj->SetNumberField(TEXT("heroic"), W.BodyHeroic);
		WObj->SetNumberField(TEXT("fat"), W.BodyFat);
		WObj->SetNumberField(TEXT("bulky"), W.BodyBulky);
		WObj->SetNumberField(TEXT("muscleDef"), W.BodyMuscleDef);
		WObj->SetNumberField(TEXT("faceFat"), ActiveFaceFat);
		WObj->SetNumberField(TEXT("faceGaunt"), ActiveFaceGaunt);
		Obj->SetObjectField(TEXT("weights"), WObj);
		return Obj;
	}

	struct FMurimHybridAgeProfile
	{
		float SaltPepperMix = 0.0f;
		float ScleraWear = 0.0f;
		float ScleraVeins = 0.15f;
		float LimbalRing = 0.68f;
		float AgeFaceGauntAdd = 0.0f;
		float LipFullness = 0.0f;
		float EarSize = 0.0f;
		float NoseLength = 0.0f;
		float EyeSize = 0.0f;
		float EyeBlink = 0.0f;
	};

	static FMurimHybridAgeProfile ComputeHybridAgeProfile(float AgeWeight, float PhysiqueFat = 0.5f)
	{
		const float A = FMath::Clamp(AgeWeight, 0.0f, 1.0f);
		const float Smooth22 = FMath::SmoothStep(0.22f, 1.0f, A);
		const float Smooth28 = FMath::SmoothStep(0.28f, 1.0f, A);
		const float Smooth35 = FMath::SmoothStep(0.35f, 1.0f, A);
		const float Smooth40 = FMath::SmoothStep(0.40f, 1.0f, A);
		const float Smooth55 = FMath::SmoothStep(0.55f, 1.0f, A);
		const float Fat01 = FMath::Clamp(PhysiqueFat, 0.0f, 1.0f);
		// Slightly attenuate elder cheek gauntness on heavy/fat characters so Face_Fat & Face_Gaunt stay harmonious
		const float FatGauntDamp = 1.0f - FMath::Clamp((Fat01 - 0.5f) * 2.0f, 0.0f, 1.0f) * 0.45f;

		FMurimHybridAgeProfile P;
		P.SaltPepperMix   = FMath::Clamp(Smooth28 * 0.92f, 0.0f, 1.0f);
		P.ScleraWear      = FMath::Clamp(FMath::Pow(A, 1.15f) * 0.58f, 0.0f, 1.0f);
		P.ScleraVeins     = FMath::Clamp(0.15f + Smooth28 * 0.30f, 0.0f, 1.0f);
		P.LimbalRing      = FMath::Lerp(0.68f, 0.24f, Smooth22);
		P.AgeFaceGauntAdd = Smooth22 * 0.52f * FatGauntDamp;
		P.LipFullness     = -0.34f * Smooth28;
		P.EarSize         = +0.22f * Smooth35;
		P.NoseLength      = +0.16f * Smooth35;
		P.EyeSize         = -0.14f * Smooth40;
		P.EyeBlink        = +0.08f * Smooth55;
		return P;
	}

	static TSharedRef<FJsonObject> ApplyHybridAgeToInstance(UCustomizableObjectInstance* COI, float AgeWeight)
	{
		TSharedRef<FJsonObject> Synced = MakeShared<FJsonObject>();
		const UCustomizableObject* CO = COI ? COI->GetCustomizableObject() : nullptr;
		if (!COI || !CO)
		{
			return Synced;
		}
		const float CurFat = CO->ContainsParameter(TEXT("PhysiqueFat"))
			? COI->GetFloatParameterSelectedOption(TEXT("PhysiqueFat")) : 0.5f;
		const float CurMus = CO->ContainsParameter(TEXT("PhysiqueMuscle"))
			? COI->GetFloatParameterSelectedOption(TEXT("PhysiqueMuscle")) : 0.0f;
		const FMurimPhysiqueMorphWeights PhysW = UMurimMutableTestLibrary::ComputeMurimPhysiqueWeights(CurFat, CurMus);
		const FMurimHybridAgeProfile AP = ComputeHybridAgeProfile(AgeWeight, CurFat);

		auto SetSyncedFloat = [&](const TCHAR* Name, float Val)
		{
			if (!CO->ContainsParameter(Name))
			{
				return;
			}
			const FMutableParamUIMetadata UI = CO->GetParameterUIMetadata(Name);
			const float MinV = (UI.MaximumValue > UI.MinimumValue) ? UI.MinimumValue : 0.0f;
			const float MaxV = (UI.MaximumValue > UI.MinimumValue) ? UI.MaximumValue : 1.0f;
			const float C = FMath::Clamp(Val, MinV, MaxV);
			COI->SetFloatParameterSelectedOption(Name, C);
			Synced->SetNumberField(Name, C);
		};

		SetSyncedFloat(TEXT("SaltPepper_Mix"),     AP.SaltPepperMix);
		SetSyncedFloat(TEXT("ScleraWear"),         AP.ScleraWear);
		SetSyncedFloat(TEXT("ScleraVeins"),        AP.ScleraVeins);
		SetSyncedFloat(TEXT("LimbalRing"),         AP.LimbalRing);
		SetSyncedFloat(TEXT("Face_Gaunt"),         PhysW.FaceGaunt + AP.AgeFaceGauntAdd);
		SetSyncedFloat(TEXT("Sculpt_LipFullness"), AP.LipFullness);
		SetSyncedFloat(TEXT("Sculpt_EarSize"),     AP.EarSize);
		SetSyncedFloat(TEXT("Sculpt_NoseLength"),  AP.NoseLength);
		SetSyncedFloat(TEXT("Sculpt_EyeSize"),     AP.EyeSize);
		SetSyncedFloat(TEXT("EyeBlink"),           AP.EyeBlink);
		return Synced;
	}

	static void ExecuteConsoleCmd(UWorld* World, const FString& Cmd)
	{
		if (!World)
		{
			return;
		}
		if (APlayerController* PC = World->GetFirstPlayerController())
		{
			PC->ConsoleCommand(Cmd, false);
		}
		else if (GEngine)
		{
			GEngine->Exec(World, *Cmd);
		}
	}
}

static FAutoConsoleCommandWithWorld GCmdMurimReloadUI(
	TEXT("murim.ReloadUI"),
	TEXT("Hot-reloads the Murim HTML/CSS WebBrowser panels from Content/MurimSim/UI/."),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		if (World)
		{
			if (UMurimLobbyWebUISubsystem* Sub = World->GetSubsystem<UMurimLobbyWebUISubsystem>())
			{
				Sub->ReloadBrowsers();
			}
		}
	}));

// ============================================================================
// UMurimLobbyUIBridge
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
	Studio->SetNumberField(TEXT("camYaw"), OwnerSubsystem->GetCameraRelYawDeg());
	Studio->SetNumberField(TEXT("camPitch"), OwnerSubsystem->GetCameraOrbitPitchDeg());
	Studio->SetNumberField(TEXT("camPanX"), OwnerSubsystem->GetCameraPanRightCm());
	Studio->SetNumberField(TEXT("camPanY"), OwnerSubsystem->GetCameraPanUpCm());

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

	// True infinite wrap-around modulo arithmetic (handles negative and positive deltas cleanly)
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

	// Hybrid sync 1: moving Body Fat (PhysiqueFat) proportionally drives Face_Fat / Face_Gaunt
	// (preserving additive AgeWeight cheek gauntness), while moving Face_Fat / Face_Gaunt directly overrides manually.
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

	// Hybrid sync 2: moving Age (AgeWeight) proportionally links Hair SaltPepper, Eye Aging (ScleraWear/LimbalRing),
	// and identity-safe elder facial geometry (Face_Gaunt, LipFullness, EarSize, NoseLength, EyeSize, subtle EyeBlink),
	// while every individual slider remains freely editable as a manual override afterwards.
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
		? TEXT("/Game/MurimSim/Mutable/CO_MurimFemale_CrimsonTest.CO_MurimFemale_CrimsonTest")
		: TEXT("/Game/MurimSim/Mutable/CO_MurimMale_CrimsonTest.CO_MurimMale_CrimsonTest");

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

	// Preserve current physique, outfit slots & RGB dye settings across Male <-> Female swap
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

		// Preserve any manual Face_Fat / Face_Gaunt override across Male <-> Female swap
		if (OldCO->ContainsParameter(TEXT("Face_Fat")) && TargetCO->ContainsParameter(TEXT("Face_Fat")))
		{
			NewCOI->SetFloatParameterSelectedOption(TEXT("Face_Fat"), OldCOI->GetFloatParameterSelectedOption(TEXT("Face_Fat")));
		}
		if (OldCO->ContainsParameter(TEXT("Face_Gaunt")) && TargetCO->ContainsParameter(TEXT("Face_Gaunt")))
		{
			NewCOI->SetFloatParameterSelectedOption(TEXT("Face_Gaunt"), OldCOI->GetFloatParameterSelectedOption(TEXT("Face_Gaunt")));
		}

		// Preserve shared skin/aging/hybrid-linked/Paket2 appearance across Male <-> Female swap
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
		static const TCHAR* SharedColors[] = { TEXT("DyePrimaryRGB"), TEXT("DyeSecondaryRGB"), TEXT("DyeAccentRGB") };
		for (const TCHAR* P : SharedColors)
		{
			if (OldCO->ContainsParameter(P) && TargetCO->ContainsParameter(P))
			{
				NewCOI->SetColorParameterSelectedOption(P, OldCOI->GetColorParameterSelectedOption(P));
			}
		}
		if (OldCO->ContainsParameter(TEXT("DyeStrength")) && TargetCO->ContainsParameter(TEXT("DyeStrength")))
		{
			NewCOI->SetFloatParameterSelectedOption(TEXT("DyeStrength"), OldCOI->GetFloatParameterSelectedOption(TEXT("DyeStrength")));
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
	if (CO->ContainsParameter(TEXT("DyePrimaryRGB")))
	{
		COI->SetColorParameterSelectedOption(TEXT("DyePrimaryRGB"), MurimWebUIInternal::SRGBFloatsToLinear(R1, G1, B1, 1.0f));
	}
	if (CO->ContainsParameter(TEXT("DyeSecondaryRGB")))
	{
		COI->SetColorParameterSelectedOption(TEXT("DyeSecondaryRGB"), MurimWebUIInternal::SRGBFloatsToLinear(R2, G2, B2, 1.0f));
	}
	if (CO->ContainsParameter(TEXT("DyeAccentRGB")))
	{
		COI->SetColorParameterSelectedOption(TEXT("DyeAccentRGB"), MurimWebUIInternal::SRGBFloatsToLinear(R3, G3, B3, 1.0f));
	}
	if (CO->ContainsParameter(TEXT("DyeStrength")))
	{
		COI->SetFloatParameterSelectedOption(TEXT("DyeStrength"), ClampedStr);
	}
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

FString UMurimLobbyUIBridge::SelectAnimation(int32 AnimIndex, bool bAutoPlay)
{
	if (!OwnerSubsystem)
	{
		return TEXT("{}");
	}
	const TArray<FMurimStudioAnimEntry>& Anims = OwnerSubsystem->GetStudioAnimations();
	if (!Anims.IsValidIndex(AnimIndex))
	{
		return GetStudioStatusJson();
	}

	USkeletalMeshComponent* Body = OwnerSubsystem->ResolveBodyMeshComponent();
	if (!Body)
	{
		return GetStudioStatusJson();
	}

	const float Speed = OwnerSubsystem->GetAnimSpeed();
	if (AnimIndex == 0 || Anims[AnimIndex].AssetPath.IsEmpty())
	{
		Body->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		Body->SetAnimation(nullptr);
		Body->Stop();
		Body->SetPosition(0.0f, false);
		Body->RefreshBoneTransforms();
		Body->ForceClothNextUpdateTeleportAndReset();
		OwnerSubsystem->SetSavedAnimPosition(0.0f);
		OwnerSubsystem->SetAnimState(0, false, false, Speed);
		return GetStudioStatusJson();
	}

	UAnimSequence* Seq = LoadObject<UAnimSequence>(nullptr, *Anims[AnimIndex].AssetPath);
	if (!Seq)
	{
		UE_LOG(LogMurimWebUI, Warning, TEXT("SelectAnimation: Could not load %s"), *Anims[AnimIndex].AssetPath);
		return GetStudioStatusJson();
	}

	OwnerSubsystem->SetSavedAnimPosition(0.0f);
	OwnerSubsystem->SetAnimState(AnimIndex, bAutoPlay, false, Speed);
	OwnerSubsystem->EnsureStudioAnimationIntact(true);

	return GetStudioStatusJson();
}

FString UMurimLobbyUIBridge::PlayAnimation()
{
	if (!OwnerSubsystem)
	{
		return TEXT("{}");
	}
	int32 Idx = OwnerSubsystem->GetCurrentAnimIndex();
	if (Idx <= 0)
	{
		// Default to Walk if user hits Play while in A-Pose
		Idx = 2;
		return SelectAnimation(Idx, true);
	}

	const float Speed = OwnerSubsystem->GetAnimSpeed();
	OwnerSubsystem->SetAnimState(Idx, true, false, Speed);
	OwnerSubsystem->EnsureStudioAnimationIntact(true);
	return GetStudioStatusJson();
}

FString UMurimLobbyUIBridge::PauseAnimation()
{
	if (!OwnerSubsystem)
	{
		return TEXT("{}");
	}
	USkeletalMeshComponent* Body = OwnerSubsystem->ResolveBodyMeshComponent();
	const int32 Idx = OwnerSubsystem->GetCurrentAnimIndex();
	const float Speed = OwnerSubsystem->GetAnimSpeed();
	if (Body && Idx > 0)
	{
		if (Body->GetAnimationMode() == EAnimationMode::AnimationSingleNode && Body->GetSingleNodeInstance())
		{
			OwnerSubsystem->SetSavedAnimPosition(Body->GetPosition());
		}
		if (OwnerSubsystem->IsAnimPaused())
		{
			OwnerSubsystem->SetAnimState(Idx, true, false, Speed);
			OwnerSubsystem->EnsureStudioAnimationIntact(true);
		}
		else
		{
			OwnerSubsystem->SetAnimState(Idx, false, true, Speed);
			OwnerSubsystem->EnsureStudioAnimationIntact(true);
		}
	}
	return GetStudioStatusJson();
}

FString UMurimLobbyUIBridge::StopAnimation()
{
	if (!OwnerSubsystem)
	{
		return TEXT("{}");
	}
	const int32 Idx = OwnerSubsystem->GetCurrentAnimIndex();
	const float Speed = OwnerSubsystem->GetAnimSpeed();
	if (Idx > 0)
	{
		OwnerSubsystem->SetSavedAnimPosition(0.0f);
		OwnerSubsystem->SetAnimState(Idx, false, false, Speed);
		OwnerSubsystem->EnsureStudioAnimationIntact(true);
	}
	return GetStudioStatusJson();
}

FString UMurimLobbyUIBridge::ResetToAPose()
{
	return SelectAnimation(0, false);
}

FString UMurimLobbyUIBridge::ScrubAnimation(float NormalizedTime)
{
	if (!OwnerSubsystem)
	{
		return TEXT("{}");
	}
	const int32 Idx = OwnerSubsystem->GetCurrentAnimIndex();
	const TArray<FMurimStudioAnimEntry>& Anims = OwnerSubsystem->GetStudioAnimations();
	if (Idx <= 0 || !Anims.IsValidIndex(Idx))
	{
		return GetStudioStatusJson();
	}

	if (UAnimSequence* Seq = LoadObject<UAnimSequence>(nullptr, *Anims[Idx].AssetPath))
	{
		const float Len = FMath::Max(Seq->GetPlayLength(), 0.001f);
		const float TargetPos = FMath::Clamp(NormalizedTime, 0.0f, 1.0f) * Len;
		OwnerSubsystem->SetSavedAnimPosition(TargetPos);
		OwnerSubsystem->SetAnimState(Idx, false, true, OwnerSubsystem->GetAnimSpeed());
		OwnerSubsystem->EnsureStudioAnimationIntact(true);
	}
	return GetStudioStatusJson();
}

FString UMurimLobbyUIBridge::SetAnimSpeed(float Speed)
{
	if (!OwnerSubsystem)
	{
		return TEXT("{}");
	}
	const float Clamped = FMath::Clamp(Speed, 0.1f, 2.0f);
	OwnerSubsystem->SetAnimState(
		OwnerSubsystem->GetCurrentAnimIndex(),
		OwnerSubsystem->IsAnimPlaying(),
		OwnerSubsystem->IsAnimPaused(),
		Clamped);
	if (OwnerSubsystem->GetCurrentAnimIndex() > 0)
	{
		if (USkeletalMeshComponent* Body = OwnerSubsystem->ResolveBodyMeshComponent())
		{
			if (Body->GetAnimationMode() == EAnimationMode::AnimationSingleNode && Body->GetSingleNodeInstance())
			{
				Body->SetPlayRate(Clamped);
			}
			else
			{
				OwnerSubsystem->EnsureStudioAnimationIntact(true);
			}
		}
	}
	return GetStudioStatusJson();
}

FString UMurimLobbyUIBridge::SetClothEnabled(bool bEnabled)
{
	if (!OwnerSubsystem)
	{
		return TEXT("{}");
	}
	MurimWebUIInternal::ExecuteConsoleCmd(OwnerSubsystem->GetWorld(), bEnabled ? TEXT("p.ClothPhysics 1") : TEXT("p.ClothPhysics 0"));
	if (USkeletalMeshComponent* Body = OwnerSubsystem->ResolveBodyMeshComponent())
	{
		Body->bDisableClothSimulation = !bEnabled;
		if (bEnabled)
		{
			Body->RecreateClothingActors();
		}
	}
	OwnerSubsystem->SetClothToggleState(
		bEnabled,
		OwnerSubsystem->IsCapPhysicsEnabled(),
		OwnerSubsystem->IsDrawCapsules(),
		OwnerSubsystem->IsBackstopEnabled());
	return GetStudioStatusJson();
}

FString UMurimLobbyUIBridge::SetCapPhysicsEnabled(bool bEnabled)
{
	if (!OwnerSubsystem)
	{
		return TEXT("{}");
	}
	MurimWebUIInternal::ExecuteConsoleCmd(OwnerSubsystem->GetWorld(),
		bEnabled ? TEXT("murim.ClothCapsulesEnabled 1") : TEXT("murim.ClothCapsulesEnabled 0"));
	if (USkeletalMeshComponent* Body = OwnerSubsystem->ResolveBodyMeshComponent())
	{
		UMurimMutableTestLibrary::SyncClothToReshapedMutableMesh(Body);
	}
	OwnerSubsystem->SetClothToggleState(
		OwnerSubsystem->IsClothEnabled(),
		bEnabled,
		OwnerSubsystem->IsDrawCapsules(),
		OwnerSubsystem->IsBackstopEnabled());
	return GetStudioStatusJson();
}

FString UMurimLobbyUIBridge::SetDrawCapsules(bool bEnabled)
{
	if (!OwnerSubsystem)
	{
		return TEXT("{}");
	}
	UWorld* W = OwnerSubsystem->GetWorld();
	MurimWebUIInternal::ExecuteConsoleCmd(W, bEnabled ? TEXT("p.Chaos.DebugDraw.Enabled 1") : TEXT("p.Chaos.DebugDraw.Enabled 0"));
	MurimWebUIInternal::ExecuteConsoleCmd(W, bEnabled ? TEXT("p.ChaosCloth.DebugDrawCollision 1") : TEXT("p.ChaosCloth.DebugDrawCollision 0"));
	OwnerSubsystem->SetClothToggleState(
		OwnerSubsystem->IsClothEnabled(),
		OwnerSubsystem->IsCapPhysicsEnabled(),
		bEnabled,
		OwnerSubsystem->IsBackstopEnabled());
	return GetStudioStatusJson();
}

FString UMurimLobbyUIBridge::SetBackstopEnabled(bool bEnabled)
{
	if (!OwnerSubsystem)
	{
		return TEXT("{}");
	}
	MurimWebUIInternal::ExecuteConsoleCmd(OwnerSubsystem->GetWorld(),
		bEnabled ? TEXT("murim.ClothBackstopEnabled 1") : TEXT("murim.ClothBackstopEnabled 0"));
	if (USkeletalMeshComponent* Body = OwnerSubsystem->ResolveBodyMeshComponent())
	{
		UMurimMutableTestLibrary::SyncClothToReshapedMutableMesh(Body);
	}
	OwnerSubsystem->SetClothToggleState(
		OwnerSubsystem->IsClothEnabled(),
		OwnerSubsystem->IsCapPhysicsEnabled(),
		OwnerSubsystem->IsDrawCapsules(),
		bEnabled);
	return GetStudioStatusJson();
}

FString UMurimLobbyUIBridge::SetCameraPreset(const FString& PresetName)
{
	if (!OwnerSubsystem)
	{
		return TEXT("{}");
	}

	if (PresetName == TEXT("body"))
	{
		OwnerSubsystem->ResetCameraPanTarget();
		OwnerSubsystem->SyncLegacyStateCamera(TEXT("Outfit"));
	}
	else if (PresetName == TEXT("head"))
	{
		OwnerSubsystem->ResetCameraPanTarget();
		OwnerSubsystem->SyncLegacyStateCamera(TEXT("Face Shape"));
	}
	else if (PresetName == TEXT("reset"))
	{
		// Snap character back to InitialCharYaw BEFORE SyncLegacyStateCamera("Outfit")
		// so DGGUI reads the front CameraSocket at 0 deg instead of an old rotated yaw!
		if (AActor* CharActor = OwnerSubsystem->ResolveCharacterActor())
		{
			FRotator Rot = CharActor->GetActorRotation();
			Rot.Yaw = OwnerSubsystem->GetInitialCharacterYaw();
			CharActor->SetActorRotation(Rot);
		}
		OwnerSubsystem->SetTargetCameraOrbit(0.0f, 0.0f, true);
		OwnerSubsystem->SyncLegacyStateCamera(TEXT("Outfit"));
	}
	else if (PresetName == TEXT("front"))
	{
		OwnerSubsystem->SetTargetCameraOrbit(0.0f, 0.0f, false);
	}
	else if (PresetName == TEXT("side_l"))
	{
		OwnerSubsystem->SetTargetCameraOrbit(90.0f, 0.0f, false);
	}
	else if (PresetName == TEXT("side_r"))
	{
		OwnerSubsystem->SetTargetCameraOrbit(-90.0f, 0.0f, false);
	}
	else if (PresetName == TEXT("back"))
	{
		OwnerSubsystem->SetTargetCameraOrbit(180.0f, 0.0f, false);
	}
	else if (PresetName == TEXT("top"))
	{
		OwnerSubsystem->SetTargetCameraOrbit(OwnerSubsystem->GetCameraRelYawDeg(), 58.0f, false);
	}
	else if (PresetName == TEXT("bottom"))
	{
		OwnerSubsystem->SetTargetCameraOrbit(OwnerSubsystem->GetCameraRelYawDeg(), -30.0f, false);
	}

	OwnerSubsystem->SetCurrentCameraPreset(PresetName);
	return GetStudioStatusJson();
}

FString UMurimLobbyUIBridge::SetCameraOrbit(float YawDeg, float PitchDeg)
{
	if (!OwnerSubsystem)
	{
		return TEXT("{\"ok\":false}");
	}
	OwnerSubsystem->SetTargetCameraOrbit(YawDeg, PitchDeg, false);
	return GetStudioStatusJson();
}

FString UMurimLobbyUIBridge::OrbitCameraDelta(float DeltaYawDeg, float DeltaPitchDeg)
{
	if (!OwnerSubsystem)
	{
		return TEXT("{\"ok\":false}");
	}
	OwnerSubsystem->AddCameraOrbitDelta(DeltaYawDeg, DeltaPitchDeg);
	return TEXT("{\"ok\":true}");
}

FString UMurimLobbyUIBridge::ResetCameraPan()
{
	if (!OwnerSubsystem)
	{
		return TEXT("{\"ok\":false}");
	}
	OwnerSubsystem->ResetCameraPanTarget();
	return GetStudioStatusJson();
}

FString UMurimLobbyUIBridge::RunQuick3DAudit(bool bDrawMarkers)
{
	TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
	USkeletalMeshComponent* Body = OwnerSubsystem ? OwnerSubsystem->ResolveBodyMeshComponent() : nullptr;
	if (!Body)
	{
		Out->SetBoolField(TEXT("ok"), false);
		Out->SetStringField(TEXT("error"), TEXT("Body SkeletalMeshComponent not found"));
		return MurimWebUIInternal::SerializeJsonObject(Out);
	}

	const FMurimClothing3DAuditReport R = UMurimClothingAuditLibrary::AuditLiveSkeletalMesh3D(
		Body, 3.0f, 8, bDrawMarkers, 8.0f, TEXT(""));

	Out->SetBoolField(TEXT("ok"), true);
	Out->SetBoolField(TEXT("overallPassed"), R.bOverallPassed);
	Out->SetBoolField(TEXT("penetrationPassed"), R.bPenetrationPassed);
	Out->SetBoolField(TEXT("capsulePassed"), R.bCapsuleCoveragePassed);
	Out->SetBoolField(TEXT("topoPassed"), R.bTopologyAndStretchPassed);
	Out->SetBoolField(TEXT("clothActive"), R.bClothSimActive);
	Out->SetNumberField(TEXT("staticSpikes"), R.StaticSpikeCount);
	Out->SetNumberField(TEXT("stretchEdges"), R.PoseStretchEdgeCount);
	Out->SetNumberField(TEXT("maxStretch"), R.MaxPoseStretchRatio);

	TArray<TSharedPtr<FJsonValue>> PenArr;
	for (const FMurimPenetrationPairReport& P : R.PenetrationPairs)
	{
		if (P.SeverePenetratingVerts > 0 || !P.bPassed)
		{
			TSharedRef<FJsonObject> PObj = MakeShared<FJsonObject>();
			PObj->SetStringField(TEXT("pair"), P.PairName);
			PObj->SetNumberField(TEXT("severe"), P.SeverePenetratingVerts);
			PObj->SetNumberField(TEXT("maxMm"), P.MaxDepthMm);
			PObj->SetStringField(TEXT("bone"), P.WorstBoneName);
			PObj->SetBoolField(TEXT("passed"), P.bPassed);
			PenArr.Add(MakeShared<FJsonValueObject>(PObj));
		}
	}
	Out->SetArrayField(TEXT("penetrations"), PenArr);

	TArray<TSharedPtr<FJsonValue>> CapArr;
	for (const FMurimCapsuleCoverageRegionReport& C : R.CapsuleRegions)
	{
		TSharedRef<FJsonObject> CObj = MakeShared<FJsonObject>();
		CObj->SetStringField(TEXT("region"), C.RegionName);
		CObj->SetNumberField(TEXT("pctOut"), C.PctOutside);
		CObj->SetNumberField(TEXT("maxMm"), C.MaxProtrusionMm);
		CObj->SetBoolField(TEXT("passed"), C.bPassed);
		CapArr.Add(MakeShared<FJsonValueObject>(CObj));
	}
	Out->SetArrayField(TEXT("capsules"), CapArr);

	return MurimWebUIInternal::SerializeJsonObject(Out);
}

FString UMurimLobbyUIBridge::ClearAuditMarkers()
{
	if (OwnerSubsystem)
	{
		UMurimClothingAuditLibrary::ClearAuditDebugMarkers(OwnerSubsystem->GetWorld());
	}
	return TEXT("{\"ok\":true}");
}

void UMurimLobbyUIBridge::SetLeftPanelCollapsed(bool bCollapsed)
{
	if (OwnerSubsystem)
	{
		OwnerSubsystem->SetLeftPanelCollapsed(bCollapsed);
	}
}

void UMurimLobbyUIBridge::SetRightPanelCollapsed(bool bCollapsed)
{
	if (OwnerSubsystem)
	{
		OwnerSubsystem->SetRightPanelCollapsed(bCollapsed);
	}
}

void UMurimLobbyUIBridge::ReloadWebUI()
{
	if (OwnerSubsystem)
	{
		OwnerSubsystem->ReloadBrowsers();
	}
}

void UMurimLobbyUIBridge::ConfirmCharacter()
{
	if (!OwnerSubsystem)
	{
		return;
	}
	// Toggle clean preview mode (collapses both panels cleanly for full character inspection)
	const bool bTargetCollapse = !(OwnerSubsystem->IsLeftCollapsed() && OwnerSubsystem->IsRightCollapsed());
	OwnerSubsystem->SetLeftPanelCollapsed(bTargetCollapse);
	OwnerSubsystem->SetRightPanelCollapsed(bTargetCollapse);
	OwnerSubsystem->BroadcastJsEvent(FString::Printf(
		TEXT("window.onMurimCollapseSync && window.onMurimCollapseSync(%s, %s);"),
		bTargetCollapse ? TEXT("true") : TEXT("false"),
		bTargetCollapse ? TEXT("true") : TEXT("false")));
}

// ============================================================================
// UMurimLobbyWebUISubsystem
// ============================================================================

bool UMurimLobbyWebUISubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (const UWorld* World = Cast<UWorld>(Outer))
	{
		return World->IsGameWorld();
	}
	return false;
}

void UMurimLobbyWebUISubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	PopulateStudioAnimations();
}

void UMurimLobbyWebUISubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	const bool bUseLegacy = (MurimWebUIInternal::CVarMurimUseLegacyUI.GetValueOnGameThread() != 0);
	if (!bUseLegacy && IsMurimLobbyWorld())
	{
		// Suppress any BeginPlay-spawned legacy widgets BEFORE the very first Slate render frame
		SuppressLegacyWidgets();
		TryActivateOnLobbyWorld();
	}
}

bool UMurimLobbyWebUISubsystem::IsMurimLobbyWorld() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	const FString MapName = World->GetMapName();
	return MapName.Contains(TEXT("MurimLobby")) || MapName.Contains(TEXT("Lobby"));
}

void UMurimLobbyWebUISubsystem::Deinitialize()
{
	UnmountWebOverlay();
	BridgeObject = nullptr;
	Super::Deinitialize();
}

TStatId UMurimLobbyWebUISubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UMurimLobbyWebUISubsystem, STATGROUP_Tickables);
}

void UMurimLobbyWebUISubsystem::PopulateStudioAnimations()
{
	StudioAnims.Reset();
	StudioAnims.Add({ 0, TEXT("apose"),     TEXT("A-Pose (Ref)"),     TEXT("Base"),       TEXT("") });
	StudioAnims.Add({ 1, TEXT("idle"),      TEXT("Stand Idle"),       TEXT("Base"),       TEXT("/Game/MurimSim/Animations/GASP/AS_GASP_StandIdle") });
	StudioAnims.Add({ 2, TEXT("walk"),      TEXT("Walk"),             TEXT("Locomotion"), TEXT("/Game/MurimSim/Animations/GASP/AS_GASP_Walk") });
	StudioAnims.Add({ 3, TEXT("run"),       TEXT("Run"),              TEXT("Locomotion"), TEXT("/Game/MurimSim/Animations/GASP/AS_GASP_Run") });
	StudioAnims.Add({ 4, TEXT("sprint"),    TEXT("Sprint"),           TEXT("Locomotion"), TEXT("/Game/MurimSim/Animations/GASP/AS_GASP_Sprint") });
	StudioAnims.Add({ 5, TEXT("crouch"),    TEXT("Crouch Walk"),      TEXT("Locomotion"), TEXT("/Game/MurimSim/Animations/GASP/AS_GASP_CrouchWalk") });
	StudioAnims.Add({ 6, TEXT("turn180"),   TEXT("Turn 180"),         TEXT("Agility"),    TEXT("/Game/MurimSim/Animations/GASP/AS_GASP_Turn180") });
	StudioAnims.Add({ 7, TEXT("jumproll"),  TEXT("Jump & Roll"),      TEXT("Agility"),    TEXT("/Game/MurimSim/Animations/GASP/AS_GASP_JumpRoll") });
	StudioAnims.Add({ 8, TEXT("hurdle"),    TEXT("Hurdle"),           TEXT("Agility"),    TEXT("/Game/MurimSim/Animations/GASP/AS_GASP_Hurdle") });
	StudioAnims.Add({ 9, TEXT("katana"),    TEXT("Katana Combo"),     TEXT("Combat"),     TEXT("/Game/MurimSim/Animations/AS_Katana_Combo") });
	StudioAnims.Add({ 10, TEXT("sitbench"), TEXT("Sit Bench"),        TEXT("Base"),       TEXT("/Game/MurimSim/Animations/GASP/AS_GASP_SitBench") });
	StudioAnims.Add({ 11, TEXT("slide"),    TEXT("Slide Split"),      TEXT("Agility"),    TEXT("/Game/MurimSim/Animations/GASP/AS_GASP_Slide") });
	StudioAnims.Add({ 12, TEXT("climb"),    TEXT("Climb High"),       TEXT("Agility"),    TEXT("/Game/MurimSim/Animations/GASP/AS_GASP_ClimbHigh") });
	StudioAnims.Add({ 13, TEXT("getup"),    TEXT("Ground GetUp"),     TEXT("Agility"),    TEXT("/Game/MurimSim/Animations/GASP/AS_GASP_GetUp") });
}

void UMurimLobbyWebUISubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	const bool bUseLegacy = (MurimWebUIInternal::CVarMurimUseLegacyUI.GetValueOnGameThread() != 0);
	if (bUseLegacy)
	{
		if (bOverlayMounted)
		{
			UnmountWebOverlay();
			SetLegacyUIVisible(true);
		}
		return;
	}

	if (!IsMurimLobbyWorld())
	{
		return;
	}

	StartupElapsedSec += DeltaTime;

	// Suppress legacy UMG widgets EVERY SINGLE FRAME during startup (first 4.0s) and while mounting
	// so Blueprint-spawned BasicMenu / HUD_C / DGGUI never flash on screen for even 1 frame.
	if (!bOverlayMounted || StartupElapsedSec < 4.0f)
	{
		SuppressLegacyWidgets();
	}
	else
	{
		LegacySuppressAccum += DeltaTime;
		if (LegacySuppressAccum >= 0.35f)
		{
			LegacySuppressAccum = 0.0f;
			SuppressLegacyWidgets();
		}
	}

	if (!bOverlayMounted)
	{
		TryActivateOnLobbyWorld();
		return;
	}

	// Update Middle-Click Viewport Pan, smooth 3D ViewCube orbit interpolation, and live camera telemetry push
	UpdateViewportCameraControls(DeltaTime);

	// Preserve active Studio animation & timestamp seamlessly across Mutable async mesh rebuilds / gender swaps
	EnsureStudioAnimationIntact(false);

	// Fallback proactive wrap guard ONLY when the character has no UMurimClothSyncComponent
	// (UMurimClothSyncComponent performs automatic bone-seam detection for all animations and
	// handles discontinuous clips cleanly without resetting seamless loops or double-resetting).
	if (bAnimPlaying && !bAnimPaused && CurrentAnimIndex >= 6)
	{
		if (USkeletalMeshComponent* Body = ResolveBodyMeshComponent())
		{
			const bool bHandledByClothSync = (Body->GetOwner() && Body->GetOwner()->FindComponentByClass<UMurimClothSyncComponent>() != nullptr);
			if (!bHandledByClothSync)
			{
				const float CurPos = Body->GetPosition();
				float PlayLen = 0.0f;
				if (const UAnimSequenceBase* AnimAsset = Cast<UAnimSequenceBase>(Body->AnimationData.AnimToPlay))
				{
					PlayLen = AnimAsset->GetPlayLength();
				}
				const float PreWrapMargin = FMath::Max(0.05f, DeltaTime * 2.5f * FMath::Max(0.5f, AnimSpeed));
				if (PlayLen > 0.3f && CurPos >= PlayLen - PreWrapMargin)
				{
					Body->SetPosition(0.0f, false);
					Body->TickAnimation(0.0f, false);
					Body->RefreshBoneTransforms();
					Body->ForceClothNextUpdateTeleportAndReset();
					LastPolledAnimPos = 0.0f;
				}
				else
				{
					if (LastPolledAnimPos >= 0.0f && CurPos < LastPolledAnimPos - 0.15f)
					{
						Body->ForceClothNextUpdateTeleportAndReset();
					}
					LastPolledAnimPos = CurPos;
				}
			}
			else
			{
				LastPolledAnimPos = -1.0f;
			}
		}
	}
	else
	{
		LastPolledAnimPos = -1.0f;
	}
}

void UMurimLobbyWebUISubsystem::TryActivateOnLobbyWorld()
{
	UWorld* World = GetWorld();
	if (!World || !World->GetGameViewport())
	{
		return;
	}

	if (!IsMurimLobbyWorld())
	{
		return;
	}

	// Always suppress any legacy widgets immediately even while waiting for COI initialization
	SuppressLegacyWidgets();

	// Wait until CharacterActor and its CustomizableObjectInstance are ready
	UCustomizableObjectInstance* COI = ResolveCOInstance();
	if (!COI || !COI->GetCustomizableObject())
	{
		return;
	}

	if (!bCapturedInitialYaw)
	{
		if (AActor* CharActor = ResolveCharacterActor())
		{
			InitialCharYaw = CharActor->GetActorRotation().Yaw;
			bCapturedInitialYaw = true;
		}
	}

	bLobbyDetected = true;
	SuppressLegacyWidgets();
	MountWebOverlay();
}

FString UMurimLobbyWebUISubsystem::BuildHtmlFileUrl(const FString& RelativeFilename) const
{
	FString FullPath = FPaths::ConvertRelativePathToFull(
		FPaths::Combine(FPaths::ProjectContentDir(), TEXT("MurimSim/UI"), RelativeFilename));
	FPaths::NormalizeFilename(FullPath);
	const int64 CacheBust = FDateTime::UtcNow().ToUnixTimestamp();
	return FString::Printf(TEXT("file:///%s?v=%lld"), *FullPath, CacheBust);
}

void UMurimLobbyWebUISubsystem::MountWebOverlay()
{
	if (bOverlayMounted)
	{
		return;
	}
	UWorld* World = GetWorld();
	UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	if (!Viewport)
	{
		return;
	}

	if (!BridgeObject)
	{
		BridgeObject = NewObject<UMurimLobbyUIBridge>(this);
		BridgeObject->Initialize(this);
	}

	const FString LeftUrl = BuildHtmlFileUrl(TEXT("left_panel.html"));
	const FString RightUrl = BuildHtmlFileUrl(TEXT("right_panel.html"));

	// Build two independent transparent SWebBrowser side panels inside a SelfHitTestInvisible SOverlay.
	// The entire center viewport remains 100% open for native right-click orbit & mouse wheel zoom!
	SAssignNew(LeftBrowser, SWebBrowser)
		.InitialURL(TEXT("about:blank"))
		.ShowControls(false)
		.ShowAddressBar(false)
		.ShowErrorMessage(true)
		.ShowInitialThrobber(false)
		.SupportsTransparency(true)
		.SupportsThumbMouseButtonNavigation(false)
		.BackgroundColor(FColor(0, 0, 0, 0))
		.BrowserFrameRate(60)
		.OnSuppressContextMenu(FOnSuppressContextMenu::CreateLambda([]() { return true; }));

	SAssignNew(RightBrowser, SWebBrowser)
		.InitialURL(TEXT("about:blank"))
		.ShowControls(false)
		.ShowAddressBar(false)
		.ShowErrorMessage(true)
		.ShowInitialThrobber(false)
		.SupportsTransparency(true)
		.SupportsThumbMouseButtonNavigation(false)
		.BackgroundColor(FColor(0, 0, 0, 0))
		.BrowserFrameRate(60)
		.OnSuppressContextMenu(FOnSuppressContextMenu::CreateLambda([]() { return true; }));

	// Bind C++ bridge permanently BEFORE loading HTML so window.ue.murim is ready immediately
	LeftBrowser->BindUObject(TEXT("murim"), BridgeObject, true);
	RightBrowser->BindUObject(TEXT("murim"), BridgeObject, true);

	LeftBrowser->LoadURL(LeftUrl);
	RightBrowser->LoadURL(RightUrl);

	RootOverlayWidget =
		SNew(SOverlay)
		.Visibility(EVisibility::SelfHitTestInvisible)
		+ SOverlay::Slot()
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Fill)
		.Padding(FMargin(14.0f, 14.0f, 0.0f, 14.0f))
		[
			SAssignNew(LeftPanelBox, SBox)
			.WidthOverride(392.0f)
			[
				LeftBrowser.ToSharedRef()
			]
		]
		+ SOverlay::Slot()
		.HAlign(HAlign_Right)
		.VAlign(VAlign_Fill)
		.Padding(FMargin(0.0f, 14.0f, 14.0f, 14.0f))
		[
			SAssignNew(RightPanelBox, SBox)
			.WidthOverride(332.0f)
			[
				RightBrowser.ToSharedRef()
			]
		];

	Viewport->AddViewportWidgetContent(RootOverlayWidget.ToSharedRef(), 50);
	bOverlayMounted = true;

	// Pre-warm Female CustomizableObject from DDC asynchronously so Male <-> Female lobby toggle is instant
	if (UCustomizableObject* FemaleCO = LoadObject<UCustomizableObject>(nullptr, TEXT("/Game/MurimSim/Mutable/CO_MurimFemale_CrimsonTest.CO_MurimFemale_CrimsonTest")))
	{
		if (!FemaleCO->IsCompiled())
		{
			FCompileParams WarmParams;
			WarmParams.bSkipIfCompiled = true;
			WarmParams.bSkipIfNotOutOfDate = true;
			WarmParams.bAsync = true;
			FemaleCO->Compile(WarmParams);
		}
	}

	// Ensure mouse cursor stays visible & GameAndUI input mode allows orbiting in center viewport
	if (APlayerController* PC = World->GetFirstPlayerController())
	{
		PC->bShowMouseCursor = true;
		FInputModeGameAndUI InputMode;
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		InputMode.SetHideCursorDuringCapture(false);
		PC->SetInputMode(InputMode);
	}

	// Start at comfortable mid-out zoom (~0.35) so the player can immediately scroll
	// BOTH further out (to 720cm) and closer in (to 100cm).
	if (UUserWidget* Dggui = FindLegacyWidgetByPrefix(TEXT("DynamicallyGeneratedGUI")))
	{
		ApplyInitialCameraZoom(Dggui);
	}

	UE_LOG(LogMurimWebUI, Display, TEXT("MurimLobbyWebUI mounted: Left=%s | Right=%s"), *LeftUrl, *RightUrl);
}

void UMurimLobbyWebUISubsystem::ApplyInitialCameraZoom(UUserWidget* Dggui)
{
	if (bAppliedInitialCamZoom || !IsValid(Dggui))
	{
		return;
	}
	if (UFunction* ZoomFn = Dggui->FindFunction(TEXT("ChangeCamZoom")))
	{
		TArray<uint8> Buf;
		Buf.AddZeroed(ZoomFn->ParmsSize);
		bool bSet = false;
		for (TFieldIterator<FProperty> It(ZoomFn); It; ++It)
		{
			if ((It->PropertyFlags & CPF_Parm) && !(It->PropertyFlags & CPF_ReturnParm))
			{
				if (FDoubleProperty* DP = CastField<FDoubleProperty>(*It))
				{
					DP->SetPropertyValue_InContainer(Buf.GetData(), 0.35);
					bSet = true;
				}
				else if (FFloatProperty* FP = CastField<FFloatProperty>(*It))
				{
					FP->SetPropertyValue_InContainer(Buf.GetData(), 0.35f);
					bSet = true;
				}
				break;
			}
		}
		if (bSet)
		{
			Dggui->ProcessEvent(ZoomFn, Buf.GetData());
			bAppliedInitialCamZoom = true;
		}
	}
}

void UMurimLobbyWebUISubsystem::UnmountWebOverlay()
{
	if (!bOverlayMounted)
	{
		return;
	}
	if (LeftBrowser.IsValid() && BridgeObject)
	{
		LeftBrowser->UnbindUObject(TEXT("murim"), BridgeObject, true);
	}
	if (RightBrowser.IsValid() && BridgeObject)
	{
		RightBrowser->UnbindUObject(TEXT("murim"), BridgeObject, true);
	}

	UWorld* World = GetWorld();
	if (World && World->GetGameViewport() && RootOverlayWidget.IsValid())
	{
		World->GetGameViewport()->RemoveViewportWidgetContent(RootOverlayWidget.ToSharedRef());
	}

	RootOverlayWidget.Reset();
	LeftPanelBox.Reset();
	RightPanelBox.Reset();
	LeftBrowser.Reset();
	RightBrowser.Reset();
	bOverlayMounted = false;
}

void UMurimLobbyWebUISubsystem::SuppressLegacyWidgets()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	TArray<UUserWidget*> AllWidgets;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(World, AllWidgets, UUserWidget::StaticClass(), false);
	for (UUserWidget* W : AllWidgets)
	{
		if (!IsValid(W))
		{
			continue;
		}
		const FString ClassName = W->GetClass()->GetName();
		if (ClassName.Contains(TEXT("BasicMenu")) || ClassName.StartsWith(TEXT("HUD_C")))
		{
			if (W->GetRenderOpacity() > 0.001f)
			{
				W->SetRenderOpacity(0.0f);
			}
			if (W->GetVisibility() != ESlateVisibility::Collapsed)
			{
				W->SetVisibility(ESlateVisibility::Collapsed);
			}
		}
		else if (ClassName.Contains(TEXT("DynamicallyGeneratedGUI")))
		{
			// Keep DGGUI invisible (RenderOpacity=0) but SelfHitTestInvisible so its
			// background `View` border (ZOrder=0) continues catching RMB orbit & mouse wheel zoom
			// in the open center viewport, while our side WebBrowsers (ZOrder=50) handle UI clicks!
			if (W->GetRenderOpacity() > 0.001f)
			{
				W->SetRenderOpacity(0.0f);
			}
			if (W->GetVisibility() != ESlateVisibility::SelfHitTestInvisible)
			{
				W->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
			}
			// Ensure legacy MenuBackground stays collapsed so invisible buttons can never capture clicks
			if (UWidget* MenuBg = W->GetWidgetFromName(TEXT("MenuBackground")))
			{
				if (MenuBg->GetVisibility() != ESlateVisibility::Collapsed)
				{
					MenuBg->SetVisibility(ESlateVisibility::Collapsed);
				}
			}
			if (!bAppliedInitialCamZoom && W->IsInViewport())
			{
				ApplyInitialCameraZoom(W);
			}
		}
	}
}

void UMurimLobbyWebUISubsystem::SetLegacyUIVisible(bool bVisible)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	TArray<UUserWidget*> AllWidgets;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(World, AllWidgets, UUserWidget::StaticClass(), false);
	for (UUserWidget* W : AllWidgets)
	{
		if (!IsValid(W))
		{
			continue;
		}
		const FString ClassName = W->GetClass()->GetName();
		if (ClassName.Contains(TEXT("BasicMenu")) || ClassName.StartsWith(TEXT("HUD_C")))
		{
			W->SetRenderOpacity(bVisible ? 1.0f : 0.0f);
			W->SetVisibility(bVisible ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
		}
		else if (ClassName.Contains(TEXT("DynamicallyGeneratedGUI")))
		{
			W->SetRenderOpacity(bVisible ? 1.0f : 0.0f);
			W->SetVisibility(bVisible ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::HitTestInvisible);
			if (UWidget* MenuBg = W->GetWidgetFromName(TEXT("MenuBackground")))
			{
				MenuBg->SetVisibility(bVisible ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
			}
		}
	}
}

void UMurimLobbyWebUISubsystem::SetLeftPanelCollapsed(bool bCollapsed)
{
	bLeftCollapsed = bCollapsed;
	if (LeftPanelBox.IsValid())
	{
		LeftPanelBox->SetWidthOverride(bCollapsed ? 58.0f : 392.0f);
	}
}

void UMurimLobbyWebUISubsystem::SetRightPanelCollapsed(bool bCollapsed)
{
	bRightCollapsed = bCollapsed;
	if (RightPanelBox.IsValid())
	{
		RightPanelBox->SetWidthOverride(bCollapsed ? 58.0f : 332.0f);
	}
}

void UMurimLobbyWebUISubsystem::ReloadBrowsers()
{
	if (LeftBrowser.IsValid())
	{
		LeftBrowser->LoadURL(BuildHtmlFileUrl(TEXT("left_panel.html")));
	}
	if (RightBrowser.IsValid())
	{
		RightBrowser->LoadURL(BuildHtmlFileUrl(TEXT("right_panel.html")));
	}
}

void UMurimLobbyWebUISubsystem::BroadcastJsEvent(const FString& JsCode)
{
	if (LeftBrowser.IsValid())
	{
		LeftBrowser->ExecuteJavascript(JsCode);
	}
	if (RightBrowser.IsValid())
	{
		RightBrowser->ExecuteJavascript(JsCode);
	}
}

bool UMurimLobbyWebUISubsystem::CaptureWebPanelToPng(bool bRightPanel, const FString& OutputFilePath, int32 HeightPx)
{
#if WITH_EDITOR
	TSharedPtr<SWidget> TargetWidget = bRightPanel
		? StaticCastSharedPtr<SWidget>(RightPanelBox)
		: StaticCastSharedPtr<SWidget>(LeftPanelBox);
	if (!TargetWidget.IsValid())
	{
		return false;
	}

	const int32 WidthPx = bRightPanel
		? (bRightCollapsed ? 58 : 332)
		: (bLeftCollapsed ? 58 : 392);
	const int32 SafeH = FMath::Clamp(HeightPx, 400, 1440);

	UTextureRenderTarget2D* RT = NewObject<UTextureRenderTarget2D>();
	if (!RT)
	{
		return false;
	}
	RT->RenderTargetFormat = RTF_RGBA8;
	RT->ClearColor = FLinearColor(0.06f, 0.07f, 0.09f, 1.0f);
	RT->bAutoGenerateMips = false;
	RT->InitAutoFormat(WidthPx, SafeH);
	RT->UpdateResourceImmediate(true);

	FWidgetRenderer* Renderer = new FWidgetRenderer(true, false);
	Renderer->DrawWidget(RT, TargetWidget.ToSharedRef(), FVector2D(WidthPx, SafeH), 0.0f, false);
	FlushRenderingCommands();
	delete Renderer;

	FTextureRenderTargetResource* RTRes = RT->GameThread_GetRenderTargetResource();
	if (!RTRes)
	{
		return false;
	}

	TArray<FColor> Pixels;
	if (!RTRes->ReadPixels(Pixels) || Pixels.Num() != WidthPx * SafeH)
	{
		return false;
	}
	for (FColor& P : Pixels)
	{
		P.A = 255;
	}

	IImageWrapperModule& ImgMod = FModuleManager::LoadModuleChecked<IImageWrapperModule>(FName("ImageWrapper"));
	TSharedPtr<IImageWrapper> Wrapper = ImgMod.CreateImageWrapper(EImageFormat::PNG);
	if (!Wrapper.IsValid() || !Wrapper->SetRaw(Pixels.GetData(), Pixels.Num() * sizeof(FColor), WidthPx, SafeH, ERGBFormat::BGRA, 8))
	{
		return false;
	}

	const TArray64<uint8>& PngData = Wrapper->GetCompressed(0);
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(OutputFilePath), true);
	return FFileHelper::SaveArrayToFile(PngData, *OutputFilePath);
#else
	return false;
#endif
}

void UMurimLobbyWebUISubsystem::SyncLegacyStateCamera(const FString& StateName)
{
	UUserWidget* Dggui = FindLegacyWidgetByPrefix(TEXT("DynamicallyGeneratedGUI"));
	if (!Dggui)
	{
		return;
	}

	// Safely inspect ChangeState / UpdateStateCamera BP function parameters via reflection
	if (UFunction* Fn = Dggui->FindFunction(TEXT("ChangeState")))
	{
		FProperty* FirstParam = nullptr;
		int32 ParamCount = 0;
		for (TFieldIterator<FProperty> It(Fn); It; ++It)
		{
			if ((It->PropertyFlags & CPF_Parm) && !(It->PropertyFlags & CPF_ReturnParm))
			{
				if (!FirstParam)
				{
					FirstParam = *It;
				}
				++ParamCount;
			}
		}

		if (ParamCount == 1 && FirstParam)
		{
			TArray<uint8> ParamBuf;
			ParamBuf.AddZeroed(Fn->ParmsSize);
			for (TFieldIterator<FProperty> It(Fn); It; ++It)
			{
				if (It->PropertyFlags & CPF_Parm)
				{
					It->InitializeValue_InContainer(ParamBuf.GetData());
				}
			}

			bool bFilled = false;
			if (FStrProperty* StrProp = CastField<FStrProperty>(FirstParam))
			{
				StrProp->SetPropertyValue_InContainer(ParamBuf.GetData(), StateName);
				bFilled = true;
			}
			else if (FNameProperty* NameProp = CastField<FNameProperty>(FirstParam))
			{
				NameProp->SetPropertyValue_InContainer(ParamBuf.GetData(), FName(*StateName));
				bFilled = true;
			}
			else if (FIntProperty* IntProp = CastField<FIntProperty>(FirstParam))
			{
				if (UCustomizableObjectInstance* COI = ResolveCOInstance())
				{
					if (const UCustomizableObject* CO = COI->GetCustomizableObject())
					{
						for (int32 i = 0; i < CO->GetStateCount(); ++i)
						{
							if (CO->GetStateName(i) == StateName)
							{
								IntProp->SetPropertyValue_InContainer(ParamBuf.GetData(), i);
								bFilled = true;
								break;
							}
						}
					}
				}
			}

			if (bFilled)
			{
				Dggui->ProcessEvent(Fn, ParamBuf.GetData());
			}

			for (TFieldIterator<FProperty> It(Fn); It; ++It)
			{
				if (It->PropertyFlags & CPF_Parm)
				{
					It->DestroyValue_InContainer(ParamBuf.GetData());
				}
			}
		}
	}
}

void UMurimLobbyWebUISubsystem::SetTargetCameraOrbit(float RelYawDeg, float PitchDeg, bool bResetPan)
{
	TargetCharYawDeg = FMath::UnwindDegrees(InitialCharYaw + RelYawDeg);
	bHasTargetYawLerp = true;
	TargetOrbitPitchDeg = FMath::Clamp(PitchDeg, -38.0f, 70.0f);
	if (bResetPan)
	{
		TargetPanRightCm = 0.0f;
		TargetPanUpCm = 0.0f;
	}
}

void UMurimLobbyWebUISubsystem::AddCameraOrbitDelta(float DeltaYawDeg, float DeltaPitchDeg)
{
	bHasTargetYawLerp = false;
	if (AActor* CharActor = ResolveCharacterActor())
	{
		FRotator Rot = CharActor->GetActorRotation();
		Rot.Yaw = FMath::UnwindDegrees(Rot.Yaw + DeltaYawDeg);
		CharActor->SetActorRotation(Rot);
	}
	TargetOrbitPitchDeg = FMath::Clamp(TargetOrbitPitchDeg + DeltaPitchDeg, -38.0f, 70.0f);
}

void UMurimLobbyWebUISubsystem::ResetCameraPanTarget()
{
	TargetPanRightCm = 0.0f;
	TargetPanUpCm = 0.0f;
}

void UMurimLobbyWebUISubsystem::UpdateViewportCameraControls(float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	APlayerController* PC = World->GetFirstPlayerController();
	AActor* CharActor = ResolveCharacterActor();
	if (!PC || !CharActor)
	{
		return;
	}

	AActor* ViewTarget = PC->GetViewTarget();
	UCameraComponent* CamComp = ViewTarget ? ViewTarget->FindComponentByClass<UCameraComponent>() : nullptr;

	// Cancel preset yaw lerp if user manually orbits with RMB in viewport
	if (PC->IsInputKeyDown(EKeys::RightMouseButton) || PC->IsInputKeyDown(EKeys::LeftMouseButton))
	{
		bHasTargetYawLerp = false;
	}

	// 1. Middle-Mouse-Button (MMB) Drag Panning in open 3D viewport
	const bool bMMBDown = PC->IsInputKeyDown(EKeys::MiddleMouseButton);
	float MX = 0.0f, MY = 0.0f;
	const bool bHasMouse = PC->GetMousePosition(MX, MY);
	if (bMMBDown && bHasMouse)
	{
		int32 VX = 0, VY = 0;
		PC->GetViewportSize(VX, VY);
		float DpiScale = 1.0f;
		if (UGameViewportClient* GVC = World->GetGameViewport())
		{
			DpiScale = FMath::Max(0.5f, GVC->GetDPIScale());
		}
		const float LeftGuard = (bLeftCollapsed ? 76.0f : 410.0f) * DpiScale;
		const float RightGuard = static_cast<float>(VX) - (bRightCollapsed ? 76.0f : 350.0f) * DpiScale;
		const bool bInCenter = (VX <= 0) || (MX >= LeftGuard && MX <= RightGuard);

		if (!bIsMiddleMousePanning)
		{
			if (bInCenter)
			{
				bIsMiddleMousePanning = true;
				LastPanMouseX = MX;
				LastPanMouseY = MY;
			}
		}
		else
		{
			const float DX = MX - LastPanMouseX;
			const float DY = MY - LastPanMouseY;
			LastPanMouseX = MX;
			LastPanMouseY = MY;

			float DistCm = 360.0f;
			if (ViewTarget)
			{
				const FVector CharPivot = CharActor->GetActorLocation() + FVector(0.0f, 0.0f, 100.0f);
				DistCm = FMath::Clamp(FVector::Dist(ViewTarget->GetActorLocation(), CharPivot), 60.0f, 900.0f);
			}
			const float PanSens = 0.25f * FMath::Clamp(DistCm / 320.0f, 0.16f, 2.2f);
			// Natural hand-tool drag: dragging mouse right moves character right -> camera pans left (-DX);
			// dragging mouse down moves character down -> camera pans up (+DY).
			TargetPanRightCm = FMath::Clamp(TargetPanRightCm - DX * PanSens, -160.0f, 160.0f);
			TargetPanUpCm = FMath::Clamp(TargetPanUpCm + DY * PanSens, -110.0f, 130.0f);
		}
	}
	else
	{
		bIsMiddleMousePanning = false;
	}

	// 2. Smoothly interpolate Character Yaw (when triggered by ViewCube face click)
	if (bHasTargetYawLerp)
	{
		FRotator CurRot = CharActor->GetActorRotation();
		const float DeltaY = FMath::FindDeltaAngleDegrees(CurRot.Yaw, TargetCharYawDeg);
		if (FMath::Abs(DeltaY) < 0.15f)
		{
			CurRot.Yaw = TargetCharYawDeg;
			bHasTargetYawLerp = false;
		}
		else
		{
			CurRot.Yaw = FMath::UnwindDegrees(CurRot.Yaw + DeltaY * FMath::Clamp(DeltaTime * 11.0f, 0.0f, 1.0f));
		}
		CharActor->SetActorRotation(CurRot);
	}

	// 3. Smoothly apply Pitch Orbit + Screen-Space Pan onto CameraComponent's Relative Transform
	// (Preserves 100% compatibility with DGGUI's CameraActor zoom & state framing!)
	CurrentPanRightCm = FMath::FInterpTo(CurrentPanRightCm, TargetPanRightCm, DeltaTime, 18.0f);
	CurrentPanUpCm = FMath::FInterpTo(CurrentPanUpCm, TargetPanUpCm, DeltaTime, 18.0f);
	CurrentOrbitPitchDeg = FMath::FInterpTo(CurrentOrbitPitchDeg, TargetOrbitPitchDeg, DeltaTime, 11.0f);

	if (CamComp && ViewTarget)
	{
		const FVector CharPivot = CharActor->GetActorLocation() + FVector(0.0f, 0.0f, 100.0f);
		const float DistCm = FMath::Clamp(FVector::Dist(ViewTarget->GetActorLocation(), CharPivot), 65.0f, 900.0f);
		const float PitchRad = FMath::DegreesToRadians(CurrentOrbitPitchDeg);
		const float SinP = FMath::Sin(PitchRad);
		const float CosP = FMath::Cos(PitchRad);

		// Orbit around character pivot at local (+DistCm, 0, 0), then offset along pitched camera Right & Up
		const float LocalX = DistCm * (1.0f - CosP) + CurrentPanUpCm * SinP;
		const float LocalY = CurrentPanRightCm;
		const float LocalZ = DistCm * SinP + CurrentPanUpCm * CosP;

		CamComp->SetRelativeLocation(FVector(LocalX, LocalY, LocalZ));
		CamComp->SetRelativeRotation(FRotator(-CurrentOrbitPitchDeg, 0.0f, 0.0f));
	}

	// 4. Compute exact live relative viewing angle (Yaw, Pitch) and stream to 3D ViewCube in RightBrowser
	float CamAzimuthDelta = 0.0f;
	if (ViewTarget)
	{
		const FVector Delta2D = ViewTarget->GetActorLocation() - CharActor->GetActorLocation();
		if (Delta2D.SizeSquared2D() > 1.0f)
		{
			const float CurAz = FMath::RadiansToDegrees(FMath::Atan2(Delta2D.Y, Delta2D.X));
			if (!bCapturedInitCamAzimuth)
			{
				InitialCamAzimuthDeg = CurAz;
				bCapturedInitCamAzimuth = true;
			}
			CamAzimuthDelta = FMath::UnwindDegrees(CurAz - InitialCamAzimuthDeg);
		}
	}

	const float RelYaw = FMath::UnwindDegrees((CharActor->GetActorRotation().Yaw - InitialCharYaw) - CamAzimuthDelta);
	const float CurPitch = CurrentOrbitPitchDeg;

	CamTelemetryAccum += DeltaTime;
	const bool bChanged =
		FMath::Abs(FMath::FindDeltaAngleDegrees(LastSentCamYaw, RelYaw)) > 0.25f ||
		FMath::Abs(LastSentCamPitch - CurPitch) > 0.20f ||
		FMath::Abs(LastSentPanX - CurrentPanRightCm) > 0.40f ||
		FMath::Abs(LastSentPanY - CurrentPanUpCm) > 0.40f;

	if (bChanged && CamTelemetryAccum >= 0.032f)
	{
		CamTelemetryAccum = 0.0f;
		LastSentCamYaw = RelYaw;
		LastSentCamPitch = CurPitch;
		LastSentPanX = CurrentPanRightCm;
		LastSentPanY = CurrentPanUpCm;

		if (RightBrowser.IsValid())
		{
			RightBrowser->ExecuteJavascript(FString::Printf(
				TEXT("window.onMurimCameraPose && window.onMurimCameraPose(%.2f, %.2f, %.1f, %.1f);"),
				RelYaw, CurPitch, CurrentPanRightCm, CurrentPanUpCm));
		}
	}
}

void UMurimLobbyWebUISubsystem::SetAnimState(int32 InIndex, bool bInPlaying, bool bInPaused, float InSpeed)
{
	CurrentAnimIndex = InIndex;
	bAnimPlaying = bInPlaying;
	bAnimPaused = bInPaused;
	AnimSpeed = InSpeed;
}

void UMurimLobbyWebUISubsystem::EnsureStudioAnimationIntact(bool bForceRestore)
{
	USkeletalMeshComponent* Body = ResolveBodyMeshComponent();
	if (!Body)
	{
		return;
	}

	USkeletalMesh* CurMesh = Body->GetSkeletalMeshAsset();
	if (!CurMesh)
	{
		return;
	}

	if (CurrentAnimIndex <= 0 || !StudioAnims.IsValidIndex(CurrentAnimIndex) || StudioAnims[CurrentAnimIndex].AssetPath.IsEmpty())
	{
		LastObservedBodyMesh = CurMesh;
		SavedAnimPosition = 0.0f;
		return;
	}

	UAnimSequence* ExpectedSeq = LoadObject<UAnimSequence>(nullptr, *StudioAnims[CurrentAnimIndex].AssetPath);
	if (!ExpectedSeq)
	{
		return;
	}

	const bool bMeshSwapped = (CurMesh != LastObservedBodyMesh.Get());
	const bool bModeWrong = (Body->GetAnimationMode() != EAnimationMode::AnimationSingleNode);
	UAnimSingleNodeInstance* SingleInst = Body->GetSingleNodeInstance();
	const bool bAssetLost = (!SingleInst || SingleInst->GetCurrentAsset() != ExpectedSeq);
	const bool bWantPlaying = (bAnimPlaying && !bAnimPaused);
	const bool bPlayStateMismatch = (SingleInst != nullptr) && (SingleInst->IsPlaying() != bWantPlaying);

	// When intact and not forced, continuously save current playback timestamp so any future Mutable mesh swap resumes seamlessly
	if (!bForceRestore && !bMeshSwapped && !bModeWrong && !bAssetLost && !bPlayStateMismatch)
	{
		SavedAnimPosition = Body->GetPosition();
		return;
	}

	const float PlayLen = FMath::Max(ExpectedSeq->GetPlayLength(), 0.001f);
	const float RestorePos = FMath::Clamp(FMath::Fmod(FMath::Max(0.0f, SavedAnimPosition), PlayLen), 0.0f, PlayLen);

	if (bForceRestore || bMeshSwapped || bModeWrong || bAssetLost)
	{
		Body->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		Body->SetAnimation(ExpectedSeq);
		Body->SetPlayRate(AnimSpeed);
		Body->SetPosition(RestorePos, false);
		if (bWantPlaying)
		{
			Body->Play(true);
		}
		else
		{
			Body->Stop();
		}
		Body->TickAnimation(0.0f, false);
		Body->RefreshBoneTransforms();
		Body->ForceClothNextUpdateTeleportAndReset();
	}
	else if (bPlayStateMismatch)
	{
		Body->SetPlayRate(AnimSpeed);
		if (bWantPlaying)
		{
			Body->Play(true);
		}
		else
		{
			Body->Stop();
		}
	}

	LastObservedBodyMesh = CurMesh;
	SavedAnimPosition = RestorePos;
}

void UMurimLobbyWebUISubsystem::SetClothToggleState(bool bInCloth, bool bInCapPhys, bool bInDrawCaps, bool bInBackstop)
{
	bClothEnabled = bInCloth;
	bCapPhysicsEnabled = bInCapPhys;
	bDrawCapsules = bInDrawCaps;
	bBackstopEnabled = bInBackstop;
}

AActor* UMurimLobbyWebUISubsystem::ResolveCharacterActor()
{
	if (CachedCharActor.IsValid())
	{
		return CachedCharActor.Get();
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* A = *It;
		if (A && A->GetClass()->GetName().Contains(TEXT("CharacterActor")))
		{
			CachedCharActor = A;
			return A;
		}
	}
	return nullptr;
}

USkeletalMeshComponent* UMurimLobbyWebUISubsystem::ResolveBodyMeshComponent()
{
	if (CachedBodyComp.IsValid())
	{
		return CachedBodyComp.Get();
	}
	AActor* CharActor = ResolveCharacterActor();
	if (!CharActor)
	{
		return nullptr;
	}
	TArray<USkeletalMeshComponent*> Comps;
	CharActor->GetComponents<USkeletalMeshComponent>(Comps);
	for (USkeletalMeshComponent* C : Comps)
	{
		if (C && C->GetName().Equals(TEXT("Body"), ESearchCase::IgnoreCase))
		{
			CachedBodyComp = C;
			return C;
		}
	}
	if (Comps.Num() > 0)
	{
		CachedBodyComp = Comps[0];
		return Comps[0];
	}
	return nullptr;
}

UCustomizableSkeletalComponent* UMurimLobbyWebUISubsystem::ResolveCustomizableComponent()
{
	if (CachedMutComp.IsValid())
	{
		return CachedMutComp.Get();
	}
	AActor* CharActor = ResolveCharacterActor();
	if (!CharActor)
	{
		return nullptr;
	}
	UCustomizableSkeletalComponent* Mut = CharActor->FindComponentByClass<UCustomizableSkeletalComponent>();
	CachedMutComp = Mut;
	return Mut;
}

UCustomizableObjectInstance* UMurimLobbyWebUISubsystem::ResolveCOInstance()
{
	if (UCustomizableSkeletalComponent* Mut = ResolveCustomizableComponent())
	{
		return Mut->GetCustomizableObjectInstance();
	}
	return nullptr;
}

UUserWidget* UMurimLobbyWebUISubsystem::FindLegacyWidgetByPrefix(const FString& ClassOrNameToken)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}
	TArray<UUserWidget*> AllWidgets;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(World, AllWidgets, UUserWidget::StaticClass(), false);
	for (UUserWidget* W : AllWidgets)
	{
		if (W && W->IsInViewport() && W->GetClass()->GetName().Contains(ClassOrNameToken))
		{
			return W;
		}
	}
	return nullptr;
}
