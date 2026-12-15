// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"

#include "MutableSampleGameModeBase.generated.h"

/**
 * Native studio Lobby GameMode: disables default checkered ADefaultPawn spawning
 * so only the level's Studio CameraActor and BP_MurimCharacterActor are visible.
 */
UCLASS()
class MUTABLESAMPLE_API AMutableSampleGameModeBase : public AGameModeBase
{
	GENERATED_BODY()

public:
	AMutableSampleGameModeBase();
};
