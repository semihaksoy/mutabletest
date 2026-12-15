// AAA LookDev Studio lighting & backdrop preset switcher (Studio / Daylight / Lantern).
#include "UI/MurimLobbyWebUI_Internal.h"

#include "Components/SkyLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/SpotLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace MurimStudioLightingInternal
{
	struct FSpotSettings
	{
		float Intensity = 40.0f;
		float TempK = 5600.0f;
		float InnerCone = 24.0f;
		float OuterCone = 46.0f;
		float SourceRadius = 38.0f;
	};

	struct FLightingPresetSpec
	{
		FString CanonicalId;
		FLinearColor SkyColor = FLinearColor(0.165f, 0.172f, 0.185f, 1.0f);
		float SkyHigh = 0.56f;
		float SkyLow = 0.24f;
		FLinearColor FloorColor = FLinearColor(0.045f, 0.047f, 0.052f, 1.0f);
		float FloorRoughness = 0.85f;
		float FloorSpecular = 0.18f;
		FSpotSettings Key;
		FSpotSettings Fill;
		FSpotSettings Rim;
		FSpotSettings Rim2;
		float SkyLightIntensity = 0.95f;
		FLinearColor SkyLightColor = FLinearColor(0.95f, 0.97f, 1.0f, 1.0f);
		float LinearExposure = 0.65f;
		float Vignette = 0.22f;
		float Bloom = 0.12f;
	};

	static FLightingPresetSpec BuildPresetSpec(const FString& RawName)
	{
		const FString Lower = RawName.ToLower().TrimStartAndEnd();
		FLightingPresetSpec Spec;

		if (Lower == TEXT("daylight") || Lower == TEXT("outdoor"))
		{
			Spec.CanonicalId = TEXT("daylight");
			Spec.SkyColor = FLinearColor(0.28f, 0.34f, 0.42f, 1.0f);
			Spec.SkyHigh = 0.72f;
			Spec.SkyLow = 0.36f;
			Spec.FloorColor = FLinearColor(0.085f, 0.090f, 0.098f, 1.0f);
			Spec.FloorRoughness = 0.78f;
			Spec.FloorSpecular = 0.22f;
			Spec.Key  = { 72.0f, 5400.0f, 22.0f, 44.0f, 18.0f };
			Spec.Fill = { 28.0f, 8200.0f, 28.0f, 52.0f, 55.0f };
			Spec.Rim  = { 24.0f, 7800.0f, 20.0f, 42.0f, 28.0f };
			Spec.Rim2 = { 16.0f, 7200.0f, 20.0f, 42.0f, 28.0f };
			Spec.SkyLightIntensity = 1.45f;
			Spec.SkyLightColor = FLinearColor(0.84f, 0.92f, 1.0f, 1.0f);
			Spec.LinearExposure = 0.82f;
			Spec.Vignette = 0.16f;
			Spec.Bloom = 0.16f;
			return Spec;
		}

		if (Lower == TEXT("lantern") || Lower == TEXT("warm") || Lower == TEXT("torch"))
		{
			Spec.CanonicalId = TEXT("lantern");
			Spec.SkyColor = FLinearColor(0.095f, 0.072f, 0.058f, 1.0f);
			Spec.SkyHigh = 0.45f;
			Spec.SkyLow = 0.14f;
			Spec.FloorColor = FLinearColor(0.028f, 0.024f, 0.021f, 1.0f);
			Spec.FloorRoughness = 0.82f;
			Spec.FloorSpecular = 0.20f;
			Spec.Key  = { 58.0f, 3300.0f, 22.0f, 44.0f, 28.0f };
			Spec.Fill = { 16.0f, 7600.0f, 28.0f, 50.0f, 45.0f };
			Spec.Rim  = { 36.0f, 3800.0f, 20.0f, 42.0f, 24.0f };
			Spec.Rim2 = { 22.0f, 8000.0f, 20.0f, 42.0f, 24.0f };
			Spec.SkyLightIntensity = 0.55f;
			Spec.SkyLightColor = FLinearColor(0.76f, 0.82f, 0.96f, 1.0f);
			Spec.LinearExposure = 0.58f;
			Spec.Vignette = 0.34f;
			Spec.Bloom = 0.22f;
			return Spec;
		}

		// Default: AAA Neutral Dark-Mid Slate LookDev Studio
		Spec.CanonicalId = TEXT("studio");
		Spec.SkyColor = FLinearColor(0.165f, 0.172f, 0.185f, 1.0f);
		Spec.SkyHigh = 0.56f;
		Spec.SkyLow = 0.24f;
		Spec.FloorColor = FLinearColor(0.045f, 0.047f, 0.052f, 1.0f);
		Spec.FloorRoughness = 0.85f;
		Spec.FloorSpecular = 0.18f;
		Spec.Key  = { 46.0f, 5600.0f, 24.0f, 46.0f, 40.0f };
		Spec.Fill = { 20.0f, 6600.0f, 28.0f, 50.0f, 48.0f };
		Spec.Rim  = { 32.0f, 6400.0f, 20.0f, 42.0f, 26.0f };
		Spec.Rim2 = { 24.0f, 6200.0f, 20.0f, 42.0f, 26.0f };
		Spec.SkyLightIntensity = 0.95f;
		Spec.SkyLightColor = FLinearColor(0.95f, 0.97f, 1.0f, 1.0f);
		Spec.LinearExposure = 0.65f;
		Spec.Vignette = 0.22f;
		Spec.Bloom = 0.12f;
		return Spec;
	}

	static void ApplySpot(USpotLightComponent* LC, const FSpotSettings& S)
	{
		if (!LC) { return; }
		LC->SetIntensity(S.Intensity);
		LC->bUseTemperature = true;
		LC->SetTemperature(S.TempK);
		LC->SetInnerConeAngle(S.InnerCone);
		LC->SetOuterConeAngle(S.OuterCone);
		LC->SetSourceRadius(S.SourceRadius);
		LC->MarkRenderStateDirty();
	}

	static FString ResolveActorTag(const AActor* A)
	{
		if (!A) { return FString(); }
#if WITH_EDITOR
		return (A->GetActorLabel() + TEXT(" ") + A->GetName()).ToLower();
#else
		return A->GetName().ToLower();
#endif
	}

	static UMaterialInstanceDynamic* GetOrCreateMID(UStaticMeshComponent* SMC)
	{
		if (!SMC || SMC->GetNumMaterials() <= 0) { return nullptr; }
		if (UMaterialInstanceDynamic* Existing = Cast<UMaterialInstanceDynamic>(SMC->GetMaterial(0)))
		{
			return Existing;
		}
		return SMC->CreateAndSetMaterialInstanceDynamic(0);
	}
}

bool UMurimLobbyWebUISubsystem::ApplyLightingPreset(const FString& PresetName)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	using namespace MurimStudioLightingInternal;
	const FLightingPresetSpec Spec = BuildPresetSpec(PresetName);

	for (TActorIterator<ASpotLight> It(World); It; ++It)
	{
		ASpotLight* SL = *It;
		USpotLightComponent* LC = SL ? Cast<USpotLightComponent>(SL->GetLightComponent()) : nullptr;
		if (!LC) { continue; }
		const FString Tag = ResolveActorTag(SL);
		const FVector Loc = SL->GetActorLocation();

		if (Tag.Contains(TEXT("key")) || (Loc.X > 50.0 && Loc.Y > 50.0))
		{
			ApplySpot(LC, Spec.Key);
		}
		else if (Tag.Contains(TEXT("fill")) || (Loc.X < -50.0 && Loc.Y > 50.0))
		{
			ApplySpot(LC, Spec.Fill);
		}
		else if (Tag.Contains(TEXT("rim2")) || (Loc.X > 50.0 && Loc.Y < -50.0))
		{
			ApplySpot(LC, Spec.Rim2);
		}
		else if (Tag.Contains(TEXT("rim")) || (Loc.X < -50.0 && Loc.Y < -50.0))
		{
			ApplySpot(LC, Spec.Rim);
		}
	}

	for (TActorIterator<ASkyLight> It(World); It; ++It)
	{
		if (USkyLightComponent* SLC = (*It)->GetLightComponent())
		{
			SLC->SetIntensity(Spec.SkyLightIntensity);
			SLC->SetLightColor(Spec.SkyLightColor);
			SLC->MarkRenderStateDirty();
		}
	}

	for (TActorIterator<APostProcessVolume> It(World); It; ++It)
	{
		APostProcessVolume* PPV = *It;
		if (!PPV) { continue; }
		PPV->Settings.bOverride_AutoExposureMinBrightness = true;
		PPV->Settings.bOverride_AutoExposureMaxBrightness = true;
		PPV->Settings.bOverride_AutoExposureBias = true;
		PPV->Settings.bOverride_VignetteIntensity = true;
		PPV->Settings.bOverride_BloomIntensity = true;
		// Project has Extend default luminance range OFF -> strictly positive linear luminance
		PPV->Settings.AutoExposureMinBrightness = FMath::Max(0.15f, Spec.LinearExposure);
		PPV->Settings.AutoExposureMaxBrightness = FMath::Max(0.15f, Spec.LinearExposure);
		PPV->Settings.AutoExposureBias = 0.0f;
		PPV->Settings.VignetteIntensity = Spec.Vignette;
		PPV->Settings.BloomIntensity = Spec.Bloom;
	}

	for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
	{
		AStaticMeshActor* SMA = *It;
		UStaticMeshComponent* SMC = SMA ? SMA->GetStaticMeshComponent() : nullptr;
		if (!SMC) { continue; }
		const FString Tag = ResolveActorTag(SMA);
		const FString MeshName = SMC->GetStaticMesh() ? SMC->GetStaticMesh()->GetName().ToLower() : FString();

		if (Tag.Contains(TEXT("skysphere")) || MeshName.Contains(TEXT("skysphere")))
		{
			if (UMaterialInstanceDynamic* MID = GetOrCreateMID(SMC))
			{
				MID->SetVectorParameterValue(TEXT("Color"), Spec.SkyColor);
				MID->SetScalarParameterValue(TEXT("High"), Spec.SkyHigh);
				MID->SetScalarParameterValue(TEXT("Low"), Spec.SkyLow);
			}
		}
		else if (Tag.Contains(TEXT("floor")) || MeshName.Contains(TEXT("cylinder")))
		{
			if (UMaterialInstanceDynamic* MID = GetOrCreateMID(SMC))
			{
				MID->SetVectorParameterValue(TEXT("FloorColor"), Spec.FloorColor);
				MID->SetScalarParameterValue(TEXT("FloorRoughness"), Spec.FloorRoughness);
				MID->SetScalarParameterValue(TEXT("FloorSpecular"), Spec.FloorSpecular);
			}
		}
	}

	CurrentLightingPreset = Spec.CanonicalId;
	UE_LOG(LogMurimWebUI, Display, TEXT("MurimStudio: Applied lighting preset '%s'"), *CurrentLightingPreset);
	return true;
}
