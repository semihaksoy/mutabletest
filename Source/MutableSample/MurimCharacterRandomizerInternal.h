// Internal declarations shared between MurimCharacterRandomizer.cpp and MurimCharacterRandomizerDetails.cpp.
#pragma once

#include "MurimCharacterRandomizer.h"

class UCustomizableObject;
class UCustomizableObjectInstance;

namespace MurimRandInternal
{
	struct FSkinToneEntry
	{
		FLinearColor Tint;
		float BaseMelanin;
	};

	extern const FSkinToneEntry GSkinTones[12];
	extern const FLinearColor GIrisColors[10];
	extern const FLinearColor GHairDarkPalette[4];
	extern const FLinearColor GHairNorthernPalette[5];
	extern const TCHAR* GSubIdPools[6][4];
	extern const TCHAR* GSculptMorphs[14];

	FLinearColor SRGBHexToLinear(uint8 R, uint8 G, uint8 B);
	FString AgeStageLabel(float AgeWeight);

	float SetFloatClamped(
		UCustomizableObjectInstance* COI,
		const UCustomizableObject* CO,
		FMurimGeneratedDnaSummary& Out,
		const TCHAR* Name,
		float Value);

	void SetColorSafe(
		UCustomizableObjectInstance* COI,
		const UCustomizableObject* CO,
		FMurimGeneratedDnaSummary& Out,
		const TCHAR* Name,
		const FLinearColor& Col);

	bool SetEnumSafe(
		UCustomizableObjectInstance* COI,
		const UCustomizableObject* CO,
		FMurimGeneratedDnaSummary& Out,
		const TCHAR* Name,
		const FString& Option);

	void ApplyDetailsGroomsAndOutfit(
		UCustomizableObjectInstance* COI,
		const UCustomizableObject* CO,
		const FMurimNpcGenRequest& Request,
		EMurimRegion EffectiveRegion,
		bool bIsFemale,
		bool bIsElder,
		bool bNorthernHairPalette,
		FRandomStream& Rng,
		FMurimGeneratedDnaSummary& Out);
}
