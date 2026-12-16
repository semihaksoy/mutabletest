// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "MuCO/CustomizableSkeletalMeshActor.h"

#include "MutableSampleCustomizableActor.generated.h"


UCLASS(MinimalAPI, ClassGroup = CustomizableObject, Blueprintable, ComponentWrapperClass, ConversionRoot, meta = (ChildCanTick))
class AMutableSampleCustomizableActor : public ACustomizableSkeletalMeshActor
{
	GENERATED_BODY()

protected:
	virtual void BeginPlay() override;

private:
	UFUNCTION(BlueprintCallable, Category = MutableSampleCustomizableActor)
	void SetAlternateVisualizationMaterial(UMaterialInterface* InAlternateVisualizationMaterial);

	UFUNCTION(BlueprintCallable, Category = MutableSampleCustomizableActor)
	void EnableAlternateVisualizationMaterial(bool bEnableAlternateVisualizationMaterial);

	UFUNCTION()
	void SwitchComponentMaterials(UCustomizableObjectInstance* Instance);

	/** Applies MurimSim isometric best-practice LOD ScreenSize thresholds (1.0 / 0.52 / 0.28 / 0.16) to generated meshes. */
	UFUNCTION()
	void ApplyIsometricLodThresholds(UCustomizableObjectInstance* Instance);

	/** @return the instance represented in all the actor components. */
	UCustomizableObjectInstance* GetInstance();

	TArray<USkeletalMeshComponent*> GetActorSkeletalMeshComponents();
	TArray<UCustomizableSkeletalComponent*> GetActorCustomizableMeshComponents();

	UPROPERTY()
	TObjectPtr<UMaterialInterface> AlternateVisualizationMaterial;

	bool bAlternateVisualizationMaterialEnabled = false;
	bool bRemoveAlternateVisualizationMaterial = false;
};
