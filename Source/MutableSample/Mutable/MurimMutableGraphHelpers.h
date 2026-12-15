// Shared UE 5.9 Mutable CO graph pin/node/compile helper declarations (editor-only).
#pragma once

// Copyright MurimSim. UE 5.9 Mutable Testing Helper for MutableSample sandbox.

#include "MurimMutableTestLibrary.h"
#include "MurimClothSyncComponent.h"

#include "Chaos/SkinnedTriangleMesh.h"
#include "Chaos/TriangleMesh.h"
#include "ChaosCloth/ChaosClothConfig.h"
#include "ClothLODData.h"
#include "ClothingAsset.h"
#include "ClothingAssetBase.h"
#include "ComponentRecreateRenderStateContext.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "MuCO/CustomizableObject.h"
#include "MuCO/CustomizableObjectInstance.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "PhysicsEngine/SkinnedTriangleMeshElem.h"
#include "PointWeightMap.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Rendering/SkeletalMeshVertexClothBuffer.h"
#include "Rendering/SkinWeightVertexBuffer.h"
#include "RenderingThread.h"
#include "Utils/ClothingMeshUtils.h"

DECLARE_LOG_CATEGORY_EXTERN(LogMurimMutableTest, Log, All);

#if WITH_EDITOR
#include "Animation/AnimSequence.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "ClothingAssetFactory.h"
#include "Curves/CurveLinearColor.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphPin.h"
#include "Editor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "LevelEditor.h"
#include "LevelEditorViewport.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "MuCO/CustomizableObjectUIData.h"
#include "MuCO/CustomizableSkeletalComponent.h"
#include "MuCOE/CustomizableObjectEditorFunctionLibrary.h"
#include "SLevelViewport.h"
#include "UnrealClient.h"
#include "UObject/SavePackage.h"
#include "UObject/UnrealType.h"

namespace MurimMutableTestInternal
{
	UClass* FindNodeClass(const TCHAR* ShortClassName);
	UEdGraphNode* SpawnNode(UEdGraph* Graph, const TCHAR* ShortClassName, int32 PosX, int32 PosY);

	bool SetBoolProp(UObject* Obj, const TCHAR* PropName, bool Value);
	bool SetStringProp(UObject* Obj, const TCHAR* PropName, const FString& Value);
	bool SetNameProp(UObject* Obj, const TCHAR* PropName, const FName& Value);
	bool SetIntProp(UObject* Obj, const TCHAR* PropName, int32 Value);
	bool SetFloatProp(UObject* Obj, const TCHAR* PropName, float Value);
	bool SetColorProp(UObject* Obj, const TCHAR* PropName, const FLinearColor& Value);
	bool SetVectorProp(UObject* Obj, const TCHAR* PropName, const FVector& Value);
	bool SetStringArrayProp(UObject* Obj, const TCHAR* PropName, const TArray<FString>& Values);
	bool SetEnumByNameProp(UObject* Obj, const TCHAR* PropName, const TCHAR* EnumValueName);
	bool ComputeBoneWorldPos(USkeletalMesh* SkelMesh, const FName& BoneName, FVector& OutPos);
	bool SetObjectProp(UObject* Obj, const TCHAR* PropName, UObject* Value);
	bool SetSoftObjectProp(UObject* Obj, const TCHAR* PropName, UObject* Value);
	bool SetEnumParamValues(UObject* EnumNode, const TArray<FString>& OptionNames);
	bool SetParamUIMetadata(UObject* ParamNode, const FMurimParamUISpec& Spec);
	bool SetObjectStates(UObject* RootNode, const TArray<FMurimStateSpec>& StateSpecs);

	UEdGraphPin* GetPinFromRefProp(UObject* Obj, const TCHAR* PropName);
	UEdGraphPin* FindPinByDirAndCategory(UEdGraphNode* Node, EEdGraphPinDirection Dir, const TCHAR* CategorySubstr = nullptr);
	UEdGraphPin* FindPinByNameOrFriendly(UEdGraphNode* Node, EEdGraphPinDirection Dir, const FString& TargetName);
	bool LinkPins(UEdGraphPin* OutPin, UEdGraphPin* InPin, const TCHAR* DebugLabel);

	UCurveLinearColor* CreateOrUpdateLinearColorCurveAsset(
		const FString& PackagePath,
		const FString& AssetName,
		const TArray<TPair<float, float>>& RKeys,
		const TArray<TPair<float, float>>& GKeys,
		const TArray<TPair<float, float>>& BKeys,
		const TArray<TPair<float, float>>& AKeys);

	UEdGraphPin* SpawnFloatMulPin(UEdGraph* Graph, UEdGraphPin* PinA, UEdGraphPin* PinB, int32 PosX, int32 PosY, const TCHAR* Label);

	UEdGraphNode* GetOrCreateFloatParam(
		UEdGraph* Graph,
		TMap<FString, UEdGraphNode*>& Cache,
		const FString& Name,
		float DefaultVal,
		int32 PosX,
		int32& PosY);

	UEdGraphNode* GetOrCreateColorParam(
		UEdGraph* Graph,
		TMap<FString, UEdGraphNode*>& Cache,
		const FString& Name,
		const FLinearColor& DefaultVal,
		int32 PosX,
		int32& PosY);

	UEdGraphPin* ApplyRemoveMeshRules(
		UEdGraph* Graph,
		UEdGraphPin* RawMeshPin,
		const FString& TargetSlot,
		int32 SectionIdx,
		const TArray<FMurimRemoveMeshRule>& Rules,
		const TMap<FString, UEdGraphNode*>& EnumParamCache,
		int32 BaseX,
		int32 BaseY);

	UEdGraphPin* BuildSkeletalMeshFromAsset(
		UEdGraph* Graph,
		USkeletalMesh* Mesh,
		int32 BaseX,
		int32 BaseY,
		TFunctionRef<void(UEdGraphNode*, UMaterialInterface*)> WireParamsFn,
		TFunctionRef<UEdGraphPin*(UEdGraphPin*, int32)> TransformMeshPinFn,
		FName& OutSectionCategory,
		FName& OutSkeletalMeshCategory,
		const TArray<FString>& SectionTags = TArray<FString>(),
		int32 TargetNumLODs = 3);
}
#endif
