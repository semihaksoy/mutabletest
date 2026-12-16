// Copyright Epic Games, Inc. All Rights Reserved.

#include "MutableSampleCustomizableActor.h"
#include "MurimClothSyncComponent.h"
#include "MuCO/CustomizableObject.h"
#include "MuCO/CustomizableObjectInstance.h"
#include "MuCO/CustomizableSkeletalComponent.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"


void AMutableSampleCustomizableActor::BeginPlay()
{
	Super::BeginPlay();
	if (!FindComponentByClass<UMurimClothSyncComponent>())
	{
		UMurimClothSyncComponent* SyncComp = NewObject<UMurimClothSyncComponent>(this, TEXT("MurimClothSyncComp"));
		AddInstanceComponent(SyncComp);
		SyncComp->RegisterComponent();
	}
	if (UCustomizableObjectInstance* COInstance = GetInstance())
	{
		COInstance->UpdatedDelegate.AddUniqueDynamic(this, &AMutableSampleCustomizableActor::ApplyIsometricLodThresholds);
		ApplyIsometricLodThresholds(COInstance);
	}
}

void AMutableSampleCustomizableActor::ApplyIsometricLodThresholds(UCustomizableObjectInstance* Instance)
{
	static constexpr float IsoScreenSizes[4] = { 1.0f, 0.48f, 0.22f, 0.10f };
	for (USkeletalMeshComponent* Comp : GetActorSkeletalMeshComponents())
	{
		USkeletalMesh* Mesh = Comp ? Comp->GetSkeletalMeshAsset() : nullptr;
		if (!Mesh)
		{
			continue;
		}
		bool bChanged = false;
		const int32 NumLods = Mesh->GetLODNum();
		for (int32 LodIdx = 0; LodIdx < NumLods; ++LodIdx)
		{
			if (FSkeletalMeshLODInfo* LodInfo = Mesh->GetLODInfo(LodIdx))
			{
				const float TargetSS = (LodIdx < 4) ? IsoScreenSizes[LodIdx] : 0.06f;
				if (!FMath::IsNearlyEqual(LodInfo->ScreenSize.Default, TargetSS, 0.001f))
				{
					LodInfo->ScreenSize.Default = TargetSS;
					bChanged = true;
				}
				if (!FMath::IsNearlyEqual(LodInfo->LODHysteresis, 0.02f, 0.001f))
				{
					LodInfo->LODHysteresis = 0.02f;
					bChanged = true;
				}
			}
		}
		if (Comp->bSyncAttachParentLOD)
		{
			// Prevent Body from locking to LOD 0 when attached to an empty Head SkeletalMeshComponent!
			Comp->bSyncAttachParentLOD = false;
			bChanged = true;
		}
		if (bChanged)
		{
			Comp->MarkRenderStateDirty();
		}
	}
}


void AMutableSampleCustomizableActor::SetAlternateVisualizationMaterial(UMaterialInterface* InAlternateVisualizationMaterial)
{
	if (!InAlternateVisualizationMaterial)
	{
		return;
	}

	AlternateVisualizationMaterial = InAlternateVisualizationMaterial;
}


void AMutableSampleCustomizableActor::EnableAlternateVisualizationMaterial(bool bEnableAlternateVisualizationMaterial)
{
	bRemoveAlternateVisualizationMaterial = bAlternateVisualizationMaterialEnabled && !bEnableAlternateVisualizationMaterial;
	bAlternateVisualizationMaterialEnabled = bEnableAlternateVisualizationMaterial;

	if (UCustomizableObjectInstance* COInstance = GetInstance())
	{
		//Bind Instance Update delegate to Actor
		COInstance->UpdatedDelegate.AddUniqueDynamic(this, &AMutableSampleCustomizableActor::SwitchComponentMaterials);
		SwitchComponentMaterials(COInstance);
	}
}


TArray<USkeletalMeshComponent*> AMutableSampleCustomizableActor::GetActorSkeletalMeshComponents()
{
	TArray<USkeletalMeshComponent*> Components;
	GetComponents(USkeletalMeshComponent::StaticClass(), Components);

	return MoveTemp(Components);
}


TArray<UCustomizableSkeletalComponent*> AMutableSampleCustomizableActor::GetActorCustomizableMeshComponents()
{
	TArray<UCustomizableSkeletalComponent*> Components;
	GetComponents(UCustomizableSkeletalComponent::StaticClass(), Components);

	return MoveTemp(Components);
}


void AMutableSampleCustomizableActor::SwitchComponentMaterials(UCustomizableObjectInstance* Instance)
{
	if (!AlternateVisualizationMaterial)
	{
		return;
	}

	if (bAlternateVisualizationMaterialEnabled || bRemoveAlternateVisualizationMaterial)
	{
		UCustomizableObjectInstance* COInstance = GetInstance();

		if (!COInstance)
		{
			return;
		}

		//TArray<USkeletalMeshComponent*> ActorSkeletalMeshComponents = GetActorSkeletalMeshComponents();
		TArray<FName> ComponentNames = COInstance->GetComponentNames();
		TArray<TObjectPtr<USkeletalMeshComponent>> ActorSkeletalMeshComponents;

		for (const FName& ComponentName : ComponentNames)
		{
			ActorSkeletalMeshComponents.Add(GetSkeletalMeshComponent(ComponentName));
		}

		UCustomizableObjectSystem* CustomizableObjectSystem = UCustomizableObjectSystem::GetInstance();
		check(CustomizableObjectSystem);

		for (int32 ObjectComponentIndex = 0; ObjectComponentIndex < ActorSkeletalMeshComponents.Num(); ++ObjectComponentIndex)
		{
			int32 NumMaterials = ActorSkeletalMeshComponents[ObjectComponentIndex]->GetNumMaterials();

			if (bAlternateVisualizationMaterialEnabled)
			{
				for (int32 MatIndex = 0; MatIndex < NumMaterials; ++MatIndex)
				{
					ActorSkeletalMeshComponents[ObjectComponentIndex]->SetMaterial(MatIndex, AlternateVisualizationMaterial);
				}
			}
			else // Remove AlternateVisualizationMaterial
			{
				// check if original materials already overriden
				const TArray<UMaterialInterface*> OverrideMaterials = COInstance->GetSkeletalMeshComponentOverrideMaterials(ActorSkeletalMeshComponents[ObjectComponentIndex]->GetFName());

				if (OverrideMaterials.Num() > 0)
				{
					for (int32 MatIndex = 0; MatIndex < OverrideMaterials.Num(); ++MatIndex)
					{
						ActorSkeletalMeshComponents[ObjectComponentIndex]->SetMaterial(MatIndex, OverrideMaterials[MatIndex]);
					}
				}
				else
				{
					ActorSkeletalMeshComponents[ObjectComponentIndex]->EmptyOverrideMaterials();
				}

				bRemoveAlternateVisualizationMaterial = false;
			}
		}
	}
}


UCustomizableObjectInstance* AMutableSampleCustomizableActor::GetInstance()
{
	TArray<UCustomizableSkeletalComponent*> ActorCustomizableSkeletalComponents = GetActorCustomizableMeshComponents();

	for (const UCustomizableSkeletalComponent* Component : ActorCustomizableSkeletalComponents)
	{
		if (UCustomizableObjectInstance* COInstance = Component->GetCustomizableObjectInstance())
		{
			return COInstance;
		}
	}

	return nullptr;
}
