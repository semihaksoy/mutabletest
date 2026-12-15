// Shared internal helpers for MurimLobbyWebUI modules (no CVar definitions here).
#pragma once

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
#include "Camera/CameraActor.h"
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


DECLARE_LOG_CATEGORY_EXTERN(LogMurimWebUI, Log, All);

namespace MurimWebUIInternal
{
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
