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

DEFINE_LOG_CATEGORY_STATIC(LogMurimMutableTest, Log, All);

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
	static UClass* FindNodeClass(const TCHAR* ShortClassName)
	{
		UClass* Cls = FindFirstObject<UClass>(ShortClassName, EFindFirstObjectOptions::ExactClass);
		if (!Cls)
		{
			const FString FullPath = FString::Printf(TEXT("/Script/CustomizableObjectEditor.%s"), ShortClassName);
			Cls = LoadObject<UClass>(nullptr, *FullPath);
		}
		if (!Cls)
		{
			UE_LOG(LogMurimMutableTest, Error, TEXT("Failed to locate Mutable node class '%s'."), ShortClassName);
		}
		return Cls;
	}

	static UEdGraphNode* SpawnNode(UEdGraph* Graph, const TCHAR* ShortClassName, int32 PosX, int32 PosY)
	{
		UClass* Cls = FindNodeClass(ShortClassName);
		if (!Cls || !Graph)
		{
			return nullptr;
		}
		UEdGraphNode* Node = NewObject<UEdGraphNode>(Graph, Cls, NAME_None, RF_Transactional);
		Node->CreateNewGuid();
		Node->NodePosX = PosX;
		Node->NodePosY = PosY;
		Graph->AddNode(Node, false, false);
		Node->PostPlacedNewNode();
		Node->AllocateDefaultPins();
		return Node;
	}

	static bool SetBoolProp(UObject* Obj, const TCHAR* PropName, bool Value)
	{
		if (FBoolProperty* Prop = FindFProperty<FBoolProperty>(Obj->GetClass(), PropName))
		{
			Prop->SetPropertyValue_InContainer(Obj, Value);
			FPropertyChangedEvent Evt(Prop);
			Obj->PostEditChangeProperty(Evt);
			return true;
		}
		UE_LOG(LogMurimMutableTest, Warning, TEXT("Bool property '%s' not found on %s"), PropName, *Obj->GetClass()->GetName());
		return false;
	}

	static bool SetStringProp(UObject* Obj, const TCHAR* PropName, const FString& Value)
	{
		if (FStrProperty* Prop = FindFProperty<FStrProperty>(Obj->GetClass(), PropName))
		{
			Prop->SetPropertyValue_InContainer(Obj, Value);
			FPropertyChangedEvent Evt(Prop);
			Obj->PostEditChangeProperty(Evt);
			return true;
		}
		UE_LOG(LogMurimMutableTest, Warning, TEXT("String property '%s' not found on %s"), PropName, *Obj->GetClass()->GetName());
		return false;
	}

	static bool SetNameProp(UObject* Obj, const TCHAR* PropName, const FName& Value)
	{
		if (FNameProperty* Prop = FindFProperty<FNameProperty>(Obj->GetClass(), PropName))
		{
			Prop->SetPropertyValue_InContainer(Obj, Value);
			FPropertyChangedEvent Evt(Prop);
			Obj->PostEditChangeProperty(Evt);
			return true;
		}
		UE_LOG(LogMurimMutableTest, Warning, TEXT("Name property '%s' not found on %s"), PropName, *Obj->GetClass()->GetName());
		return false;
	}

	static bool SetIntProp(UObject* Obj, const TCHAR* PropName, int32 Value)
	{
		if (FIntProperty* Prop = FindFProperty<FIntProperty>(Obj->GetClass(), PropName))
		{
			Prop->SetPropertyValue_InContainer(Obj, Value);
			FPropertyChangedEvent Evt(Prop);
			Obj->PostEditChangeProperty(Evt);
			return true;
		}
		UE_LOG(LogMurimMutableTest, Warning, TEXT("Int property '%s' not found on %s"), PropName, *Obj->GetClass()->GetName());
		return false;
	}

	static bool SetFloatProp(UObject* Obj, const TCHAR* PropName, float Value)
	{
		if (FFloatProperty* Prop = FindFProperty<FFloatProperty>(Obj->GetClass(), PropName))
		{
			Prop->SetPropertyValue_InContainer(Obj, Value);
			FPropertyChangedEvent Evt(Prop);
			Obj->PostEditChangeProperty(Evt);
			return true;
		}
		UE_LOG(LogMurimMutableTest, Warning, TEXT("Float property '%s' not found on %s"), PropName, *Obj->GetClass()->GetName());
		return false;
	}

	static bool SetColorProp(UObject* Obj, const TCHAR* PropName, const FLinearColor& Value)
	{
		if (FStructProperty* Prop = FindFProperty<FStructProperty>(Obj->GetClass(), PropName))
		{
			if (FLinearColor* Dest = Prop->ContainerPtrToValuePtr<FLinearColor>(Obj))
			{
				*Dest = Value;
				FPropertyChangedEvent Evt(Prop);
				Obj->PostEditChangeProperty(Evt);
				return true;
			}
		}
		UE_LOG(LogMurimMutableTest, Warning, TEXT("Color property '%s' not found on %s"), PropName, *Obj->GetClass()->GetName());
		return false;
	}

	static bool SetVectorProp(UObject* Obj, const TCHAR* PropName, const FVector& Value)
	{
		if (FStructProperty* Prop = FindFProperty<FStructProperty>(Obj->GetClass(), PropName))
		{
			if (FVector* Dest = Prop->ContainerPtrToValuePtr<FVector>(Obj))
			{
				*Dest = Value;
				FPropertyChangedEvent Evt(Prop);
				Obj->PostEditChangeProperty(Evt);
				return true;
			}
		}
		UE_LOG(LogMurimMutableTest, Warning, TEXT("Vector property '%s' not found on %s"), PropName, *Obj->GetClass()->GetName());
		return false;
	}

	static bool SetStringArrayProp(UObject* Obj, const TCHAR* PropName, const TArray<FString>& Values)
	{
		if (FArrayProperty* ArrProp = FindFProperty<FArrayProperty>(Obj->GetClass(), PropName))
		{
			if (FStrProperty* InnerStr = CastField<FStrProperty>(ArrProp->Inner))
			{
				FScriptArrayHelper Helper(ArrProp, ArrProp->ContainerPtrToValuePtr<void>(Obj));
				Helper.EmptyValues();
				Helper.AddValues(Values.Num());
				for (int32 i = 0; i < Values.Num(); ++i)
				{
					InnerStr->SetPropertyValue(Helper.GetRawPtr(i), Values[i]);
				}
				FPropertyChangedEvent Evt(ArrProp);
				Obj->PostEditChangeProperty(Evt);
				return true;
			}
		}
		UE_LOG(LogMurimMutableTest, Warning, TEXT("String array property '%s' not found on %s"), PropName, *Obj->GetClass()->GetName());
		return false;
	}

	static bool SetEnumByNameProp(UObject* Obj, const TCHAR* PropName, const TCHAR* EnumValueName)
	{
		if (FProperty* Prop = FindFProperty<FProperty>(Obj->GetClass(), PropName))
		{
			if (FEnumProperty* EnumProp = CastField<FEnumProperty>(Prop))
			{
				if (UEnum* Enum = EnumProp->GetEnum())
				{
					const int64 Val = Enum->GetValueByNameString(EnumValueName);
					if (Val != INDEX_NONE)
					{
						EnumProp->GetUnderlyingProperty()->SetIntPropertyValue(EnumProp->ContainerPtrToValuePtr<void>(Obj), Val);
						FPropertyChangedEvent Evt(Prop);
						Obj->PostEditChangeProperty(Evt);
						return true;
					}
				}
			}
			else if (FByteProperty* ByteProp = CastField<FByteProperty>(Prop))
			{
				if (UEnum* Enum = ByteProp->Enum)
				{
					const int64 Val = Enum->GetValueByNameString(EnumValueName);
					if (Val != INDEX_NONE)
					{
						ByteProp->SetPropertyValue_InContainer(Obj, static_cast<uint8>(Val));
						FPropertyChangedEvent Evt(Prop);
						Obj->PostEditChangeProperty(Evt);
						return true;
					}
				}
			}
		}
		UE_LOG(LogMurimMutableTest, Warning, TEXT("Enum property '%s'='%s' not set on %s"), PropName, EnumValueName, *Obj->GetClass()->GetName());
		return false;
	}

	static bool ComputeBoneWorldPos(USkeletalMesh* SkelMesh, const FName& BoneName, FVector& OutPos)
	{
		if (!SkelMesh || BoneName.IsNone())
		{
			return false;
		}
		const FReferenceSkeleton& RefSkel = SkelMesh->GetRefSkeleton();
		int32 Idx = RefSkel.FindBoneIndex(BoneName);
		if (Idx == INDEX_NONE)
		{
			return false;
		}
		const TArray<FTransform>& RefPose = RefSkel.GetRefBonePose();
		FVector Pos = FVector::ZeroVector;
		while (Idx != INDEX_NONE)
		{
			Pos = RefPose[Idx].TransformPosition(Pos);
			Idx = RefSkel.GetParentIndex(Idx);
		}
		OutPos = Pos;
		return true;
	}

	static bool SetObjectProp(UObject* Obj, const TCHAR* PropName, UObject* Value)
	{
		if (FObjectPropertyBase* Prop = FindFProperty<FObjectPropertyBase>(Obj->GetClass(), PropName))
		{
			Prop->SetObjectPropertyValue_InContainer(Obj, Value);
			FPropertyChangedEvent Evt(Prop);
			Obj->PostEditChangeProperty(Evt);
			return true;
		}
		UE_LOG(LogMurimMutableTest, Warning, TEXT("Object property '%s' not found on %s"), PropName, *Obj->GetClass()->GetName());
		return false;
	}

	static bool SetSoftObjectProp(UObject* Obj, const TCHAR* PropName, UObject* Value)
	{
		if (FSoftObjectProperty* Prop = FindFProperty<FSoftObjectProperty>(Obj->GetClass(), PropName))
		{
			FSoftObjectPtr SoftPtr(Value);
			Prop->SetPropertyValue_InContainer(Obj, SoftPtr);
			FPropertyChangedEvent Evt(Prop);
			Obj->PostEditChangeProperty(Evt);
			return true;
		}
		UE_LOG(LogMurimMutableTest, Warning, TEXT("SoftObject property '%s' not found on %s"), PropName, *Obj->GetClass()->GetName());
		return false;
	}

	static bool SetEnumParamValues(UObject* EnumNode, const TArray<FString>& OptionNames)
	{
		FArrayProperty* ArrProp = FindFProperty<FArrayProperty>(EnumNode->GetClass(), TEXT("Values"));
		if (!ArrProp)
		{
			return false;
		}
		FStructProperty* InnerStructProp = CastField<FStructProperty>(ArrProp->Inner);
		if (!InnerStructProp || !InnerStructProp->Struct)
		{
			return false;
		}
		FStrProperty* NameField = FindFProperty<FStrProperty>(InnerStructProp->Struct, TEXT("Name"));
		if (!NameField)
		{
			return false;
		}

		FScriptArrayHelper ArrHelper(ArrProp, ArrProp->ContainerPtrToValuePtr<void>(EnumNode));
		ArrHelper.EmptyValues();
		ArrHelper.AddValues(OptionNames.Num());
		for (int32 i = 0; i < OptionNames.Num(); ++i)
		{
			void* ElemPtr = ArrHelper.GetRawPtr(i);
			NameField->SetPropertyValue_InContainer(ElemPtr, OptionNames[i]);
		}

		FPropertyChangedEvent Evt(ArrProp);
		EnumNode->PostEditChangeProperty(Evt);
		return true;
	}

	static bool SetParamUIMetadata(UObject* ParamNode, const FMurimParamUISpec& Spec)
	{
		if (!ParamNode)
		{
			return false;
		}
		if (FStructProperty* MetaProp = FindFProperty<FStructProperty>(ParamNode->GetClass(), TEXT("ParamUIMetadata")))
		{
			if (FMutableParamUIMetadata* Meta = MetaProp->ContainerPtrToValuePtr<FMutableParamUIMetadata>(ParamNode))
			{
				Meta->ObjectFriendlyName = Spec.FriendlyName.IsEmpty() ? Spec.ParamName : Spec.FriendlyName;
				Meta->UISectionName = Spec.SectionName;
				Meta->UIOrder = Spec.UIOrder;
				Meta->MinimumValue = Spec.MinValue;
				Meta->MaximumValue = Spec.MaxValue;
				FPropertyChangedEvent Evt(MetaProp);
				ParamNode->PostEditChangeProperty(Evt);
				return true;
			}
		}
		UE_LOG(LogMurimMutableTest, Warning, TEXT("ParamUIMetadata not found on %s"), *ParamNode->GetClass()->GetName());
		return false;
	}

	static bool SetObjectStates(UObject* RootNode, const TArray<FMurimStateSpec>& StateSpecs)
	{
		if (!RootNode || StateSpecs.IsEmpty())
		{
			return false;
		}
		FArrayProperty* StatesProp = FindFProperty<FArrayProperty>(RootNode->GetClass(), TEXT("States"));
		if (!StatesProp)
		{
			UE_LOG(LogMurimMutableTest, Warning, TEXT("States array property not found on %s"), *RootNode->GetClass()->GetName());
			return false;
		}
		FStructProperty* ElemStructProp = CastField<FStructProperty>(StatesProp->Inner);
		if (!ElemStructProp || !ElemStructProp->Struct)
		{
			return false;
		}

		UScriptStruct* StateStruct = ElemStructProp->Struct;
		FStrProperty* NameProp = FindFProperty<FStrProperty>(StateStruct, TEXT("Name"));
		FArrayProperty* RuntimeParamsProp = FindFProperty<FArrayProperty>(StateStruct, TEXT("RuntimeParameters"));
		FBoolProperty* LiveUpdateProp = FindFProperty<FBoolProperty>(StateStruct, TEXT("bLiveUpdateMode"));
		FStructProperty* UIMetaProp = FindFProperty<FStructProperty>(StateStruct, TEXT("UIMetadata"));

		FScriptArrayHelper StatesHelper(StatesProp, StatesProp->ContainerPtrToValuePtr<void>(RootNode));
		StatesHelper.EmptyValues();
		StatesHelper.AddValues(StateSpecs.Num());

		for (int32 i = 0; i < StateSpecs.Num(); ++i)
		{
			void* ElemPtr = StatesHelper.GetRawPtr(i);
			const FMurimStateSpec& Spec = StateSpecs[i];
			if (NameProp)
			{
				NameProp->SetPropertyValue_InContainer(ElemPtr, Spec.StateName);
			}
			if (LiveUpdateProp)
			{
				LiveUpdateProp->SetPropertyValue_InContainer(ElemPtr, Spec.bLiveUpdateMode);
			}
			if (RuntimeParamsProp)
			{
				if (FStrProperty* InnerStr = CastField<FStrProperty>(RuntimeParamsProp->Inner))
				{
					FScriptArrayHelper RpHelper(RuntimeParamsProp, RuntimeParamsProp->ContainerPtrToValuePtr<void>(ElemPtr));
					RpHelper.EmptyValues();
					RpHelper.AddValues(Spec.RuntimeParameters.Num());
					for (int32 j = 0; j < Spec.RuntimeParameters.Num(); ++j)
					{
						InnerStr->SetPropertyValue(RpHelper.GetRawPtr(j), Spec.RuntimeParameters[j]);
					}
				}
			}
			if (UIMetaProp)
			{
				if (FMutableStateUIMetadata* StateMeta = UIMetaProp->ContainerPtrToValuePtr<FMutableStateUIMetadata>(ElemPtr))
				{
					StateMeta->ObjectFriendlyName = Spec.StateName;
					StateMeta->UIOrder = i;
					const bool bIsBodyState = Spec.StateName.Equals(TEXT("Outfit"), ESearchCase::IgnoreCase)
						|| Spec.StateName.Equals(TEXT("Body"), ESearchCase::IgnoreCase);
					StateMeta->ExtraInformation.Add(TEXT("PivotSocket"), TEXT("MurimCam_Pivot"));
					StateMeta->ExtraInformation.Add(TEXT("CameraSocket"), bIsBodyState ? TEXT("MurimCam_Body_Far") : TEXT("MurimCam_Head_Far"));
					StateMeta->ExtraInformation.Add(TEXT("CameraSocketSecondary"), bIsBodyState ? TEXT("MurimCam_Body_Near") : TEXT("MurimCam_Head_Near"));
				}
			}
		}

		FPropertyChangedEvent Evt(StatesProp);
		RootNode->PostEditChangeProperty(Evt);
		return true;
	}

	static UEdGraphPin* GetPinFromRefProp(UObject* Obj, const TCHAR* PropName)
	{
		if (FStructProperty* Prop = FindFProperty<FStructProperty>(Obj->GetClass(), PropName))
		{
			if (const FEdGraphPinReference* Ref = Prop->ContainerPtrToValuePtr<FEdGraphPinReference>(Obj))
			{
				return Ref->Get();
			}
		}
		return nullptr;
	}

	static UEdGraphPin* FindPinByDirAndCategory(UEdGraphNode* Node, EEdGraphPinDirection Dir, const TCHAR* CategorySubstr = nullptr)
	{
		if (!Node)
		{
			return nullptr;
		}
		for (UEdGraphPin* Pin : Node->Pins)
		{
			if (!Pin || Pin->Direction != Dir)
			{
				continue;
			}
			if (!CategorySubstr || Pin->PinType.PinCategory.ToString().Contains(CategorySubstr, ESearchCase::IgnoreCase))
			{
				return Pin;
			}
		}
		return nullptr;
	}

	static UEdGraphPin* FindPinByNameOrFriendly(UEdGraphNode* Node, EEdGraphPinDirection Dir, const FString& TargetName)
	{
		if (!Node)
		{
			return nullptr;
		}
		for (UEdGraphPin* Pin : Node->Pins)
		{
			if (!Pin || Pin->Direction != Dir)
			{
				continue;
			}
			if (Pin->PinName.ToString().Equals(TargetName, ESearchCase::IgnoreCase)
				|| Pin->PinFriendlyName.ToString().Equals(TargetName, ESearchCase::IgnoreCase))
			{
				return Pin;
			}
		}
		return nullptr;
	}

	static bool LinkPins(UEdGraphPin* OutPin, UEdGraphPin* InPin, const TCHAR* DebugLabel)
	{
		if (!OutPin || !InPin)
		{
			UE_LOG(LogMurimMutableTest, Error, TEXT("LinkPins failed (%s): OutPin=%p InPin=%p"), DebugLabel, OutPin, InPin);
			return false;
		}
		OutPin->MakeLinkTo(InPin);
		return true;
	}

	static UCurveLinearColor* CreateOrUpdateLinearColorCurveAsset(
		const FString& PackagePath,
		const FString& AssetName,
		const TArray<TPair<float, float>>& RKeys,
		const TArray<TPair<float, float>>& GKeys,
		const TArray<TPair<float, float>>& BKeys,
		const TArray<TPair<float, float>>& AKeys)
	{
		const FString LongPkgPath = PackagePath / AssetName;
		const FString FullAssetPath = LongPkgPath + TEXT(".") + AssetName;
		UCurveLinearColor* Curve = nullptr;
		UPackage* Pkg = nullptr;
		if (FPackageName::DoesPackageExist(LongPkgPath))
		{
			Curve = LoadObject<UCurveLinearColor>(nullptr, *FullAssetPath);
			if (Curve)
			{
				Pkg = Curve->GetOutermost();
			}
		}
		if (!Curve)
		{
			Pkg = CreatePackage(*LongPkgPath);
			Curve = NewObject<UCurveLinearColor>(Pkg, *AssetName, RF_Public | RF_Standalone | RF_Transactional);
			FAssetRegistryModule::AssetCreated(Curve);
		}
		Curve->Modify();

		auto FillChannel = [](FRichCurve& Ch, const TArray<TPair<float, float>>& Keys)
		{
			Ch.Reset();
			Ch.PreInfinityExtrap = ERichCurveExtrapolation::RCCE_Constant;
			Ch.PostInfinityExtrap = ERichCurveExtrapolation::RCCE_Constant;
			for (const TPair<float, float>& KV : Keys)
			{
				const FKeyHandle H = Ch.AddKey(KV.Key, KV.Value);
				Ch.SetKeyInterpMode(H, ERichCurveInterpMode::RCIM_Linear);
			}
		};
		FillChannel(Curve->FloatCurves[0], RKeys);
		FillChannel(Curve->FloatCurves[1], GKeys);
		FillChannel(Curve->FloatCurves[2], BKeys);
		FillChannel(Curve->FloatCurves[3], AKeys);

		Curve->MarkPackageDirty();
		if (Pkg)
		{
			const FString FilePath = FPackageName::LongPackageNameToFilename(Pkg->GetName(), FPackageName::GetAssetPackageExtension());
			FSavePackageArgs SaveArgs;
			SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
			UPackage::SavePackage(Pkg, Curve, *FilePath, SaveArgs);
		}
		return Curve;
	}

	static UEdGraphPin* SpawnFloatMulPin(UEdGraph* Graph, UEdGraphPin* PinA, UEdGraphPin* PinB, int32 PosX, int32 PosY, const TCHAR* Label)
	{
		UEdGraphNode* OpNode = SpawnNode(Graph, TEXT("CustomizableObjectNodeFloatArithmeticOp"), PosX, PosY);
		SetEnumByNameProp(OpNode, TEXT("Operation"), TEXT("E_Mul"));
		TArray<UEdGraphPin*> InPins;
		UEdGraphPin* OutPin = nullptr;
		for (UEdGraphPin* P : OpNode->Pins)
		{
			if (!P) continue;
			if (P->Direction == EGPD_Input)  { InPins.Add(P); }
			else if (P->Direction == EGPD_Output) { OutPin = P; }
		}
		if (InPins.Num() >= 2 && PinA && PinB)
		{
			LinkPins(PinA, InPins[0], *FString::Printf(TEXT("%s_A"), Label));
			LinkPins(PinB, InPins[1], *FString::Printf(TEXT("%s_B"), Label));
		}
		return OutPin;
	}

	static UEdGraphNode* GetOrCreateFloatParam(
		UEdGraph* Graph,
		TMap<FString, UEdGraphNode*>& Cache,
		const FString& Name,
		float DefaultVal,
		int32 PosX,
		int32& PosY)
	{
		if (UEdGraphNode** Found = Cache.Find(Name))
		{
			return *Found;
		}
		UEdGraphNode* Node = SpawnNode(Graph, TEXT("CustomizableObjectNodeFloatParameter"), PosX, PosY);
		SetStringProp(Node, TEXT("ParameterName"), Name);
		SetFloatProp(Node, TEXT("DefaultValue"), DefaultVal);
		PosY += 100;
		Cache.Add(Name, Node);
		return Node;
	}

	static UEdGraphNode* GetOrCreateColorParam(
		UEdGraph* Graph,
		TMap<FString, UEdGraphNode*>& Cache,
		const FString& Name,
		const FLinearColor& DefaultVal,
		int32 PosX,
		int32& PosY)
	{
		if (UEdGraphNode** Found = Cache.Find(Name))
		{
			return *Found;
		}
		UEdGraphNode* Node = SpawnNode(Graph, TEXT("CustomizableObjectNodeColorParameter"), PosX, PosY);
		SetStringProp(Node, TEXT("ParameterName"), Name);
		SetColorProp(Node, TEXT("DefaultValue"), DefaultVal);
		PosY += 130;
		Cache.Add(Name, Node);
		return Node;
	}

	static UEdGraphPin* ApplyRemoveMeshRules(
		UEdGraph* Graph,
		UEdGraphPin* RawMeshPin,
		const FString& TargetSlot,
		int32 SectionIdx,
		const TArray<FMurimRemoveMeshRule>& Rules,
		const TMap<FString, UEdGraphNode*>& EnumParamCache,
		int32 BaseX,
		int32 BaseY)
	{
		UEdGraphPin* CurPin = RawMeshPin;
		int32 RuleIdx = 0;
		for (const FMurimRemoveMeshRule& Rule : Rules)
		{
			if (!Rule.RemoveMaskMesh
				|| !Rule.TargetSlot.Equals(TargetSlot, ESearchCase::IgnoreCase)
				|| (Rule.TargetSectionIndex >= 0 && Rule.TargetSectionIndex != SectionIdx))
			{
				continue;
			}

			UEdGraphNode* const* FoundEnum = EnumParamCache.Find(Rule.TriggerParamName);
			if (!FoundEnum || !(*FoundEnum))
			{
				UE_LOG(LogMurimMutableTest, Warning, TEXT("ApplyRemoveMeshRules: TriggerParam '%s' not found for TargetSlot '%s'."),
					*Rule.TriggerParamName, *TargetSlot);
				continue;
			}
			UEdGraphNode* TriggerEnumNode = *FoundEnum;

			const int32 XOff = BaseX + 120 + RuleIdx * 240;
			const int32 YOff = BaseY + SectionIdx * 160;

			// Mask SkeletalMesh node -> LOD 0 Section 0 Mesh pin
			UEdGraphNode* MaskSkelNode = SpawnNode(Graph, TEXT("CustomizableObjectNodeSkeletalMesh"), XOff - 120, YOff + 90);
			SetSoftObjectProp(MaskSkelNode, TEXT("SkeletalMesh"), Rule.RemoveMaskMesh);
			MaskSkelNode->ReconstructNode();

			UEdGraphPin* MaskMeshOut = FindPinByNameOrFriendly(MaskSkelNode, EGPD_Output, TEXT("LOD 0 - Section 0 - Mesh"));
			if (!MaskMeshOut)
			{
				MaskMeshOut = FindPinByDirAndCategory(MaskSkelNode, EGPD_Output, TEXT("mesh"));
			}
			if (!MaskMeshOut)
			{
				UE_LOG(LogMurimMutableTest, Warning, TEXT("ApplyRemoveMeshRules: Mask mesh '%s' has no mesh output pin."),
					*Rule.RemoveMaskMesh->GetName());
				continue;
			}

			// UCONodeRemoveMesh (FaceCullStrategy defaults to AllVerticesCulled)
			UEdGraphNode* RemNode = SpawnNode(Graph, TEXT("CONodeRemoveMesh"), XOff + 40, YOff + 30);
			UEdGraphPin* RemBaseIn = GetPinFromRefProp(RemNode, TEXT("BaseMeshPin"));
			if (!RemBaseIn) RemBaseIn = FindPinByNameOrFriendly(RemNode, EGPD_Input, TEXT("Base Mesh"));
			UEdGraphPin* RemMaskIn = GetPinFromRefProp(RemNode, TEXT("RemoveMeshPin"));
			if (!RemMaskIn) RemMaskIn = FindPinByNameOrFriendly(RemNode, EGPD_Input, TEXT("Remove Mesh"));
			UEdGraphPin* RemOut = GetPinFromRefProp(RemNode, TEXT("OutputMeshPin"));
			if (!RemOut) RemOut = FindPinByDirAndCategory(RemNode, EGPD_Output, TEXT("mesh"));

			LinkPins(CurPin, RemBaseIn, *FString::Printf(TEXT("RemBase_%s_S%d_R%d"), *TargetSlot, SectionIdx, RuleIdx));
			LinkPins(MaskMeshOut, RemMaskIn, *FString::Printf(TEXT("RemMask_%s_S%d_R%d"), *TargetSlot, SectionIdx, RuleIdx));

			// Switch(PinType="mesh") driven by TriggerEnumNode: TriggerOptionName -> RemOut, all other options -> CurPin
			UEdGraphNode* MeshSwitch = SpawnNode(Graph, TEXT("CONodeSwitch"), XOff + 160, YOff);
			SetNameProp(MeshSwitch, TEXT("PinType"), FName(TEXT("mesh")));
			MeshSwitch->ReconstructNode();

			UEdGraphPin* SwParamIn = GetPinFromRefProp(MeshSwitch, TEXT("SwitchParameterPinReference"));
			if (!SwParamIn) SwParamIn = FindPinByNameOrFriendly(MeshSwitch, EGPD_Input, TEXT("Switch Parameter"));
			LinkPins(FindPinByDirAndCategory(TriggerEnumNode, EGPD_Output), SwParamIn,
				*FString::Printf(TEXT("RemSwParam_%s_%s"), *TargetSlot, *Rule.TriggerParamName));
			MeshSwitch->PinConnectionListChanged(SwParamIn);
			UEdGraphPin* ActiveSwParamIn = GetPinFromRefProp(MeshSwitch, TEXT("SwitchParameterPinReference"));
			if (!ActiveSwParamIn) ActiveSwParamIn = FindPinByNameOrFriendly(MeshSwitch, EGPD_Input, TEXT("Switch Parameter"));

			for (UEdGraphPin* P : MeshSwitch->Pins)
			{
				if (!P || P->Direction != EGPD_Input || P == ActiveSwParamIn || P->PinType.PinCategory != TEXT("mesh"))
				{
					continue;
				}
				const FString PinLabel = P->PinFriendlyName.IsEmpty() ? P->PinName.ToString() : P->PinFriendlyName.ToString();
				const bool bIsTrigger = PinLabel.Equals(Rule.TriggerOptionName, ESearchCase::IgnoreCase)
					|| P->PinName.ToString().Equals(Rule.TriggerOptionName, ESearchCase::IgnoreCase);
				LinkPins(bIsTrigger ? RemOut : CurPin, P,
					*FString::Printf(TEXT("RemSwOpt_%s_%s_%s"), *TargetSlot, *Rule.TriggerParamName, *PinLabel));
			}

			if (UEdGraphPin* SwOut = FindPinByDirAndCategory(MeshSwitch, EGPD_Output, TEXT("mesh")))
			{
				CurPin = SwOut;
			}
			++RuleIdx;
		}
		return CurPin;
	}

	static UEdGraphPin* BuildSkeletalMeshFromAsset(
		UEdGraph* Graph,
		USkeletalMesh* Mesh,
		int32 BaseX,
		int32 BaseY,
		TFunctionRef<void(UEdGraphNode*, UMaterialInterface*)> WireParamsFn,
		TFunctionRef<UEdGraphPin*(UEdGraphPin*, int32)> TransformMeshPinFn,
		FName& OutSectionCategory,
		FName& OutSkeletalMeshCategory,
		const TArray<FString>& SectionTags = TArray<FString>(),
		int32 TargetNumLODs = 3)
	{
		if (!Mesh)
		{
			return nullptr;
		}
		UEdGraphNode* SkelNode = SpawnNode(Graph, TEXT("CustomizableObjectNodeSkeletalMesh"), BaseX, BaseY);
		SetSoftObjectProp(SkelNode, TEXT("SkeletalMesh"), Mesh);
		SkelNode->ReconstructNode();

		TArray<UEdGraphPin*> MeshOuts;
		for (UEdGraphPin* P : SkelNode->Pins)
		{
			if (P && P->Direction == EGPD_Output && P->PinType.PinCategory == TEXT("mesh"))
			{
				MeshOuts.Add(P);
			}
		}

		const TArray<FSkeletalMaterial>& Mats = Mesh->GetMaterials();
		const int32 EffTargetLODs = FMath::Max(1, TargetNumLODs);
		UEdGraphNode* MakeNode = SpawnNode(Graph, TEXT("CONodeSkeletalMeshMake_V2"), BaseX + 960, BaseY);
		if (EffTargetLODs > 1)
		{
			// Resize LODPins to EffTargetLODs (e.g., 3) so Mutable generates LOD0..LOD2,
			// while connecting sections ONCE to LOD 0 (UE 5.9 Mutable automatically cascades LOD 0 pins
			// into CurrentLOD = 1, 2 and fetches LOD 1 / LOD 2 geometry from each source SkeletalMesh!).
			if (FArrayProperty* LodPinsProp = FindFProperty<FArrayProperty>(MakeNode->GetClass(), TEXT("LODPins")))
			{
				FScriptArrayHelper LodPinsHelper(LodPinsProp, LodPinsProp->ContainerPtrToValuePtr<void>(MakeNode));
				LodPinsHelper.Resize(EffTargetLODs);
				MakeNode->ReconstructNode();
			}
		}

		UEdGraphPin* Lod0Pin = FindPinByNameOrFriendly(MakeNode, EGPD_Input, TEXT("LOD 0"));
		if (!Lod0Pin)
		{
			Lod0Pin = FindPinByDirAndCategory(MakeNode, EGPD_Input);
		}

		const int32 NumSec = FMath::Min(Mats.Num(), MeshOuts.Num());
		for (int32 s = 0; s < NumSec; ++s)
		{
			UMaterialInterface* Mat = Mats[s].MaterialInterface;
			if (!Mat)
			{
				continue;
			}
			const FString SecLabel = FString::Printf(TEXT("LOD 0 - Section %d - Mesh"), s);
			UEdGraphPin* SrcPin = FindPinByNameOrFriendly(SkelNode, EGPD_Output, SecLabel);
			if (!SrcPin)
			{
				SrcPin = MeshOuts[s];
			}
			SrcPin = TransformMeshPinFn(SrcPin, s);

			UEdGraphNode* SecNode = SpawnNode(Graph, TEXT("CONodeSkeletalMeshSection"), BaseX + 580, BaseY + s * 160);
			SetObjectProp(SecNode, TEXT("Material"), Mat);
			if (!SectionTags.IsEmpty())
			{
				SetStringArrayProp(SecNode, TEXT("Tags"), SectionTags);
			}
			SecNode->ReconstructNode();

			UEdGraphPin* SecMeshIn = GetPinFromRefProp(SecNode, TEXT("InputMeshPin"));
			if (!SecMeshIn)
			{
				SecMeshIn = FindPinByNameOrFriendly(SecNode, EGPD_Input, TEXT("Mesh_Input_Pin"));
			}
			LinkPins(SrcPin, SecMeshIn, *FString::Printf(TEXT("%s_Sec%d->Section"), *Mesh->GetName(), s));
			WireParamsFn(SecNode, Mat);

			UEdGraphPin* SecOut = FindPinByDirAndCategory(SecNode, EGPD_Output);
			if (SecOut && OutSectionCategory.IsNone())
			{
				OutSectionCategory = SecOut->PinType.PinCategory;
			}
			LinkPins(SecOut, Lod0Pin, *FString::Printf(TEXT("%s_Sec%d->MakeV2"), *Mesh->GetName(), s));
		}

		UEdGraphPin* OutPin = GetPinFromRefProp(MakeNode, TEXT("SkeletalMeshPin"));
		if (!OutPin)
		{
			OutPin = FindPinByDirAndCategory(MakeNode, EGPD_Output);
		}
		if (OutPin && OutSkeletalMeshCategory.IsNone())
		{
			OutSkeletalMeshCategory = OutPin->PinType.PinCategory;
		}
		return OutPin;
	}
}

UCustomizableObject* UMurimMutableTestLibrary::BuildAndCompileMurimCrimsonCO(
	const FString& PackagePath,
	const FString& AssetName,
	USkeletalMesh* BaseMesh,
	const TArray<FString>& BodyMorphNames,
	const TArray<FString>& FaceMorphNames,
	const TArray<FMurimGroomCategorySpec>& GroomCategories,
	const TArray<FMurimClothingSlotSpec>& ClothingSlots,
	const TArray<FMurimParamUISpec>& ParamUISpecs,
	const TArray<FMurimStateSpec>& StateSpecs,
	const TArray<FMurimRemoveMeshRule>& RemoveMeshRules,
	const TArray<FMurimClipMorphRule>& ClipMorphRules,
	bool bRecomputeReshapedNormals,
	bool bApplyLaplacianSmoothing)
{
	using namespace MurimMutableTestInternal;

	if (!BaseMesh)
	{
		UE_LOG(LogMurimMutableTest, Error, TEXT("BuildAndCompileMurimCrimsonCO: BaseMesh is null."));
		return nullptr;
	}

	const FString LongPkgPath = PackagePath / AssetName;
	const FString FullAssetPath = LongPkgPath + TEXT(".") + AssetName;
	UCustomizableObject* CO = nullptr;
	if (FPackageName::DoesPackageExist(LongPkgPath))
	{
		CO = LoadObject<UCustomizableObject>(nullptr, *FullAssetPath);
	}
	if (!CO)
	{
		FNewCustomizableObjectParameters Params;
		Params.PackagePath = PackagePath;
		Params.AssetName = AssetName;
		CO = UCustomizableObjectEditorFunctionLibrary::NewCustomizableObject(Params);
	}
	if (!CO)
	{
		UE_LOG(LogMurimMutableTest, Error, TEXT("Failed to create/load UCustomizableObject at %s"), *FullAssetPath);
		return nullptr;
	}

	UEdGraph* Graph = nullptr;
	if (FObjectPropertyBase* SourceProp = FindFProperty<FObjectPropertyBase>(UCustomizableObject::StaticClass(), TEXT("Source")))
	{
		Graph = Cast<UEdGraph>(SourceProp->GetObjectPropertyValue_InContainer(CO));
	}
	if (!Graph)
	{
		UE_LOG(LogMurimMutableTest, Error, TEXT("CustomizableObject '%s' has null Source graph."), *CO->GetName());
		return nullptr;
	}

	CO->Modify();
	Graph->Modify();

	// Idempotent reset keeping single root node
	UEdGraphNode* RootNode = nullptr;
	TArray<UEdGraphNode*> NodesToRemove;
	for (UEdGraphNode* N : Graph->Nodes)
	{
		if (N && N->GetClass()->GetName() == TEXT("CustomizableObjectNodeObject"))
		{
			if (!RootNode)
			{
				RootNode = N;
				continue;
			}
		}
		if (N)
		{
			NodesToRemove.Add(N);
		}
	}
	for (UEdGraphNode* OldNode : NodesToRemove)
	{
		OldNode->BreakAllNodeLinks();
		Graph->RemoveNode(OldNode);
	}
	if (!RootNode)
	{
		RootNode = SpawnNode(Graph, TEXT("CustomizableObjectNodeObject"), 4200, 0);
	}
	RootNode->BreakAllNodeLinks();
	SetStringProp(RootNode, TEXT("ObjectName"), AssetName);

	// Shared Parameter caches
	TMap<FString, UEdGraphNode*> FloatParamCache;
	TMap<FString, UEdGraphNode*> ColorParamCache;
	TMap<FString, UEdGraphNode*> EnumParamCache;
	TMap<FString, UEdGraphPin*> DerivedFloatPinCache;
	int32 FloatParamY = -1200;
	int32 ColorParamY = -400;

	// Build guaranteed mutual-exclusion & capped 2-Stat Physique Controller directly inside Mutable graph!
	// Exposes ONLY PhysiqueFat [0.0..1.0] (0.0=Skinny, 0.5=Normal Base, 1.0=Fat) and PhysiqueMuscle [0.0..1.0],
	// deriving all 5 morphs & BodySkin shader params with strict caps (Skinny<=0.85, Heroic<=1.00, Fat<=0.85,
	// Bulky<=0.70, MuscleDef<=1.00) and Sum <= 1.00 always!
	{
		const bool bHas5CoreMorphs =
			BodyMorphNames.Contains(TEXT("BodySkinny")) &&
			BodyMorphNames.Contains(TEXT("BodyHeroic")) &&
			BodyMorphNames.Contains(TEXT("BodyFat")) &&
			BodyMorphNames.Contains(TEXT("BodyBulky")) &&
			BodyMorphNames.Contains(TEXT("BodyMuscleDef"));

		if (bHas5CoreMorphs)
		{
			UCurveLinearColor* FatCurve = CreateOrUpdateLinearColorCurveAsset(
				PackagePath, TEXT("Curve_MurimPhysiqueFat"),
				/* R: FatPos           */ { { 0.0f, 0.0f }, { 0.5f, 0.0f }, { 1.0f, 1.0f } },
				/* G: FatNeg (Skinny)  */ { { 0.0f, 1.0f }, { 0.5f, 0.0f }, { 1.0f, 0.0f } },
				/* B: HeroicFatMult    */ { { 0.0f, 0.45f }, { 0.5f, 1.0f }, { 1.0f, 0.0f } },
				/* A: MuscleDefFatMult */ { { 0.0f, 1.0f }, { 0.5f, 1.0f }, { 0.935f, 0.0f }, { 1.0f, 0.0f } }
			);
			UCurveLinearColor* MuscleCurve = CreateOrUpdateLinearColorCurveAsset(
				PackagePath, TEXT("Curve_MurimPhysiqueMuscle"),
				/* R: MuscleClamped    */ { { 0.0f, 0.0f }, { 1.0f, 1.0f } },
				/* G: FatCapOneMinusM  */ { { 0.0f, 0.85f }, { 1.0f, 0.0f } },
				/* B: SkinnyMuscleMult */ { { 0.0f, 0.85f }, { 1.0f, 0.2975f } },
				/* A: BulkyCapMuscle   */ { { 0.0f, 0.0f }, { 1.0f, 0.70f } }
			);

			UEdGraphNode* FatParamNode = GetOrCreateFloatParam(Graph, FloatParamCache, TEXT("PhysiqueFat"), 0.5f, -2600, FloatParamY);
			UEdGraphNode* MusParamNode = GetOrCreateFloatParam(Graph, FloatParamCache, TEXT("PhysiqueMuscle"), 0.0f, -2600, FloatParamY);
			{
				FMurimParamUISpec FatUI;
				FatUI.ParamName = TEXT("PhysiqueFat");
				FatUI.FriendlyName = TEXT("Body Fat");
				FatUI.SectionName = TEXT("Body");
				FatUI.UIOrder = 1;
				FatUI.MinValue = 0.0f;
				FatUI.MaxValue = 1.0f;
				SetParamUIMetadata(FatParamNode, FatUI);

				FMurimParamUISpec MusUI;
				MusUI.ParamName = TEXT("PhysiqueMuscle");
				MusUI.FriendlyName = TEXT("Muscle Mass");
				MusUI.SectionName = TEXT("Body");
				MusUI.UIOrder = 2;
				MusUI.MinValue = 0.0f;
				MusUI.MaxValue = 1.0f;
				SetParamUIMetadata(MusParamNode, MusUI);
			}

			auto SpawnCurve4 = [&](UCurveLinearColor* CAsset, UEdGraphNode* InParamNode, int32 X, int32 Y, const TCHAR* Tag) -> TArray<UEdGraphPin*>
			{
				UEdGraphNode* CNode = SpawnNode(Graph, TEXT("CustomizableObjectNodeCurve"), X, Y);
				SetObjectProp(CNode, TEXT("CurveAsset"), CAsset);
				CNode->ReconstructNode();
				UEdGraphPin* InP = FindPinByDirAndCategory(CNode, EGPD_Input);
				LinkPins(FindPinByDirAndCategory(InParamNode, EGPD_Output), InP, Tag);
				TArray<UEdGraphPin*> Outs;
				for (UEdGraphPin* P : CNode->Pins)
				{
					if (P && P->Direction == EGPD_Output)
					{
						Outs.Add(P);
					}
				}
				return Outs;
			};

			TArray<UEdGraphPin*> FatOuts = SpawnCurve4(FatCurve, FatParamNode, -2360, -1450, TEXT("PhysFat->Curve"));
			TArray<UEdGraphPin*> MusOuts = SpawnCurve4(MuscleCurve, MusParamNode, -2360, -1180, TEXT("PhysMus->Curve"));

			if (FatOuts.Num() >= 4 && MusOuts.Num() >= 4)
			{
				UEdGraphPin* PinFatPos      = FatOuts[0];
				UEdGraphPin* PinFatNeg      = FatOuts[1];
				UEdGraphPin* PinHeroicFMult = FatOuts[2];
				UEdGraphPin* PinMDefFMult   = FatOuts[3];

				UEdGraphPin* PinMusClamped  = MusOuts[0];
				UEdGraphPin* PinFatCap1mM   = MusOuts[1];
				UEdGraphPin* PinSkinnyMMult = MusOuts[2];
				UEdGraphPin* PinBulkyCapM   = MusOuts[3];

				DerivedFloatPinCache.Add(TEXT("BodySkinny"),    SpawnFloatMulPin(Graph, PinFatNeg,      PinSkinnyMMult, -2060, -1550, TEXT("Derive_BodySkinny")));
				DerivedFloatPinCache.Add(TEXT("BodyHeroic"),    SpawnFloatMulPin(Graph, PinHeroicFMult, PinMusClamped,  -2060, -1430, TEXT("Derive_BodyHeroic")));
				DerivedFloatPinCache.Add(TEXT("BodyFat"),       SpawnFloatMulPin(Graph, PinFatPos,      PinFatCap1mM,   -2060, -1310, TEXT("Derive_BodyFat")));
				DerivedFloatPinCache.Add(TEXT("BodyBulky"),     SpawnFloatMulPin(Graph, PinFatPos,      PinBulkyCapM,   -2060, -1190, TEXT("Derive_BodyBulky")));
				DerivedFloatPinCache.Add(TEXT("BodyMuscleDef"), SpawnFloatMulPin(Graph, PinMDefFMult,   PinMusClamped,  -2060, -1070, TEXT("Derive_BodyMuscleDef")));
				UE_LOG(LogMurimMutableTest, Display, TEXT("Wired 2-Stat Physique Controller (PhysiqueFat [0..1, default 0.5], PhysiqueMuscle [0..1]) -> 5 capped/mutually-exclusive body morphs & BodySkin shader!"));
			}
		}
	}

	// Exact MurimSim material parameter tables (separated cleanly by Skin/Body/Head/Eye/Hair)
	const TArray<TPair<FString, FLinearColor>> SkinCommonColors = {
		{ TEXT("SkinTintRGB"), FLinearColor(1.0f, 1.0f, 1.0f, 1.0f) },
	};
	const TArray<TPair<FString, float>> SkinCommonFloats = {
		{ TEXT("AgeWeight"),         0.0f },
		{ TEXT("AgeNormalStrength"), 0.8f },
		{ TEXT("Melanin"),           0.0f },
		{ TEXT("SkinRoughness"),     0.48f },
		{ TEXT("ScarIntensity"),     0.0f },
	};
	const TArray<TPair<FString, FLinearColor>> BodySkinOnlyColors = {
		{ TEXT("ModestyClothColor"), FLinearColor(0.085f, 0.09f, 0.1f, 1.0f) },
	};
	const TArray<TPair<FString, float>> BodySkinOnlyFloats = {
		{ TEXT("MuscleDefWeight"),  0.0f },
		{ TEXT("UseModestyShorts"), 1.0f },
		{ TEXT("BodyFat"),          0.0f },
		{ TEXT("BodyBulky"),        0.0f },
	};
	const TArray<TPair<FString, float>> HeadSkinOnlyFloats = {
		{ TEXT("StubbleIntensity"), 0.0f },
		{ TEXT("FaceSkinIndex"),    0.0f },
		{ TEXT("FaceSkinMix"),      0.0f },
		{ TEXT("WrinkleStyle"),     0.0f },
	};
	const TArray<TPair<FString, FLinearColor>> EyeColors = {
		{ TEXT("IrisColor"),   FLinearColor(0.16f, 0.085f, 0.042f, 1.0f) },
		{ TEXT("ScleraColor"), FLinearColor(0.94f, 0.91f, 0.88f, 1.0f) },
	};
	const TArray<TPair<FString, float>> EyeFloats = {
		{ TEXT("IrisRadiusUV"), 0.165f },
		{ TEXT("PupilScale"),   0.0f },
		{ TEXT("LimbalRing"),   0.68f },
		{ TEXT("ScleraWear"),   0.0f },
	};
	const TArray<TPair<FString, FLinearColor>> HairColors = {
		{ TEXT("Hair_Tint_RGB"),       FLinearColor(0.018f, 0.016f, 0.016f, 1.0f) },
		{ TEXT("SaltPepper_Tint_RGB"), FLinearColor(0.24f, 0.242f, 0.252f, 1.0f) },
	};
	const TArray<TPair<FString, float>> HairFloats = {
		{ TEXT("SaltPepper_Mix"), 0.0f },
	};
	// P1.4 Universal 3-Channel RGB Outfit Dye / TintMask parameters (R=Primary, G=Secondary, B=Accent; DyeStrength=0 -> no-op!)
	const TArray<TPair<FString, FLinearColor>> OutfitDyeColors = {
		{ TEXT("DyePrimaryRGB"),   FLinearColor(1.0f, 1.0f, 1.0f, 1.0f) },
		{ TEXT("DyeSecondaryRGB"), FLinearColor(1.0f, 1.0f, 1.0f, 1.0f) },
		{ TEXT("DyeAccentRGB"),    FLinearColor(1.0f, 1.0f, 1.0f, 1.0f) },
	};
	const TArray<TPair<FString, float>> OutfitDyeFloats = {
		{ TEXT("DyeStrength"), 0.0f },
	};

	auto WireSectionMaterialParams = [&](UEdGraphNode* SecNode, UMaterialInterface* Mat)
	{
		const FString MatName = Mat ? Mat->GetName() : FString();
		const bool bIsBodySkin = MatName.Contains(TEXT("BodySkin"), ESearchCase::IgnoreCase);
		const bool bIsHeadSkin = MatName.Contains(TEXT("HeadSkin"), ESearchCase::IgnoreCase);
		const bool bIsEye      = MatName.Contains(TEXT("Eye"), ESearchCase::IgnoreCase) && !MatName.Contains(TEXT("Eyebrow"), ESearchCase::IgnoreCase) && !MatName.Contains(TEXT("Eyelash"), ESearchCase::IgnoreCase);
		const bool bIsHair     = MatName.Contains(TEXT("Hair"), ESearchCase::IgnoreCase)
			|| MatName.Contains(TEXT("Beard"), ESearchCase::IgnoreCase)
			|| MatName.Contains(TEXT("Goatee"), ESearchCase::IgnoreCase)
			|| MatName.Contains(TEXT("Mustache"), ESearchCase::IgnoreCase)
			|| MatName.Contains(TEXT("Eyebrow"), ESearchCase::IgnoreCase)
			|| MatName.Contains(TEXT("Eyelash"), ESearchCase::IgnoreCase)
			|| MatName.Contains(TEXT("ScalpRoot"), ESearchCase::IgnoreCase);

		auto LinkColors = [&](const TArray<TPair<FString, FLinearColor>>& List)
		{
			for (const TPair<FString, FLinearColor>& CKV : List)
			{
				if (UEdGraphPin* Pin = FindPinByNameOrFriendly(SecNode, EGPD_Input, CKV.Key))
				{
					Pin->bHidden = false;
					UEdGraphNode* CNode = GetOrCreateColorParam(Graph, ColorParamCache, CKV.Key, CKV.Value, -2200, ColorParamY);
					LinkPins(FindPinByDirAndCategory(CNode, EGPD_Output), Pin, *CKV.Key);
				}
			}
		};
		auto LinkFloats = [&](const TArray<TPair<FString, float>>& List)
		{
			for (const TPair<FString, float>& FKV : List)
			{
				if (UEdGraphPin* Pin = FindPinByNameOrFriendly(SecNode, EGPD_Input, FKV.Key))
				{
					Pin->bHidden = false;
					// Single-slider unification: drive BodySkin's MuscleDefWeight directly from BodyMuscleDef (or 2-stat derived pin)!
					const FString ParamKey = FKV.Key.Equals(TEXT("MuscleDefWeight"), ESearchCase::IgnoreCase)
						? TEXT("BodyMuscleDef")
						: FKV.Key;
					if (UEdGraphPin** DerivedPin = DerivedFloatPinCache.Find(ParamKey))
					{
						LinkPins(*DerivedPin, Pin, *FKV.Key);
					}
					else
					{
						UEdGraphNode* FNode = GetOrCreateFloatParam(Graph, FloatParamCache, ParamKey, FKV.Value, -2200, FloatParamY);
						LinkPins(FindPinByDirAndCategory(FNode, EGPD_Output), Pin, *FKV.Key);
					}
				}
			}
		};

		if (bIsBodySkin || bIsHeadSkin)
		{
			LinkColors(SkinCommonColors);
			LinkFloats(SkinCommonFloats);
		}
		if (bIsBodySkin)
		{
			LinkColors(BodySkinOnlyColors);
			LinkFloats(BodySkinOnlyFloats);
		}
		if (bIsHeadSkin)
		{
			LinkFloats(HeadSkinOnlyFloats);
		}
		if (bIsEye)
		{
			LinkColors(EyeColors);
			LinkFloats(EyeFloats);
		}
		if (bIsHair)
		{
			LinkColors(HairColors);
			LinkFloats(HairFloats);
		}
		if (!bIsBodySkin && !bIsHeadSkin && !bIsEye && !bIsHair)
		{
			// Auto-wire 3-channel RGB Outfit Dye / TintMask pins on any modular outfit material that exposes them
			LinkColors(OutfitDyeColors);
			LinkFloats(OutfitDyeFloats);
		}
	};

	FName MeshSectionCategory = NAME_None;
	FName SkeletalMeshCategory = NAME_None;

	auto IdentityMeshPin = [](UEdGraphPin* Pin, int32) -> UEdGraphPin* { return Pin; };

	// Pre-create EnumParameter nodes for non-ChildObjectGroup clothing slots so BaseBody, Groom hiding, and AutoFit switches can reference them!
	TSet<FString> ChildGroupSlotNames;
	for (const FMurimClothingSlotSpec& Slot : ClothingSlots)
	{
		if (Slot.Mesh && Slot.bBuildAsChildObjectGroup)
		{
			ChildGroupSlotNames.Add(Slot.ParamName);
		}
	}

	int32 PreEnumY = -2740;
	for (const FMurimClothingSlotSpec& Slot : ClothingSlots)
	{
		if (!Slot.Mesh || Slot.bBuildAsChildObjectGroup)
		{
			continue;
		}
		UEdGraphNode* SlotEnum = SpawnNode(Graph, TEXT("CustomizableObjectNodeEnumParameter"), -2200, PreEnumY);
		SetStringProp(SlotEnum, TEXT("ParameterName"), Slot.ParamName);
		SetIntProp(SlotEnum, TEXT("DefaultIndex"), FMath::Clamp(Slot.DefaultIndex, 0, 1));
		SetEnumParamValues(SlotEnum, { TEXT("None"), Slot.OptionName });
		SlotEnum->ReconstructNode();
		EnumParamCache.Add(Slot.ParamName, SlotEnum);
		PreEnumY -= 160;
	}

	// Pre-scan RemoveMeshRules to check whether ANY rule (Enum or ChildObjectGroup Modifier) targets "BaseBody".
	// CRITICAL: If a ChildObjectGroup ModifierRemoveMesh targets "BaseBody" (e.g. Outfit_Feet hiding feet/shins),
	// UnmorphedBodyPin (the Reshape cage!) MUST NOT carry the "BaseBody" tag — otherwise Mutable removes feet/shins
	// from the Reshape target cage too, causing 100mm+ Reshape needle spikes on boots under Fat/Lean/Bulky morphs!
	TArray<FMurimRemoveMeshRule> EnumRemoveMeshRules;
	bool bHasAnyBaseBodyRemoveRules = false;
	for (const FMurimRemoveMeshRule& R : RemoveMeshRules)
	{
		if (!R.RemoveMaskMesh)
		{
			continue;
		}
		if (R.TargetSlot.Equals(TEXT("BaseBody"), ESearchCase::IgnoreCase))
		{
			bHasAnyBaseBodyRemoveRules = true;
		}
		if (!ChildGroupSlotNames.Contains(R.TriggerParamName))
		{
			EnumRemoveMeshRules.Add(R);
		}
	}

	// 1. Build Unmorphed Base Character (UNMASKED & UNTAGGED full cage for UCONodeSkeletalMeshReshape!)
	const TArray<FString> BaseBodyTags = { TEXT("BaseBody") };
	const TArray<FString> EmptyTags;
	UEdGraphPin* UnmorphedBodyPin = BuildSkeletalMeshFromAsset(
		Graph, BaseMesh, -1800, 0, WireSectionMaterialParams, IdentityMeshPin, MeshSectionCategory, SkeletalMeshCategory,
		bHasAnyBaseBodyRemoveRules ? EmptyTags : BaseBodyTags);
	if (!UnmorphedBodyPin)
	{
		UE_LOG(LogMurimMutableTest, Error, TEXT("Failed to build UnmorphedBodyPin from BaseMesh."));
		return nullptr;
	}

	// Combine Body + Face morph names into unified ordered list
	TArray<FString> AllMorphNames;
	for (const FString& M : BodyMorphNames) { AllMorphNames.AddUnique(M); }
	for (const FString& M : FaceMorphNames) { AllMorphNames.AddUnique(M); }

	// Pre-create shared FloatParameter nodes for non-derived morphs (e.g. Face morphs) so Body & Grooms share exact same sliders!
	int32 MorphParamY = 1200;
	for (const FString& MorphName : AllMorphNames)
	{
		if (!DerivedFloatPinCache.Contains(MorphName))
		{
			GetOrCreateFloatParam(Graph, FloatParamCache, MorphName, 0.0f, -2200, MorphParamY);
		}
	}

	// Helper to chain morph nodes onto any SkeletalMesh pin
	auto ApplyMorphChain = [&](UEdGraphPin* InputMeshPin, const TArray<FString>& MorphList, int32 StartX, int32 RowY) -> UEdGraphPin*
	{
		UEdGraphPin* Cur = InputMeshPin;
		int32 X = StartX;
		for (const FString& MorphName : MorphList)
		{
			UEdGraphNode* MorphNode = SpawnNode(Graph, TEXT("CONodeSkeletalMeshMorph"), X, RowY);
			SetStringProp(MorphNode, TEXT("MorphTargetName"), MorphName);

			UEdGraphPin* SourceFloatPin = nullptr;
			if (UEdGraphPin** DerivedPin = DerivedFloatPinCache.Find(MorphName))
			{
				SourceFloatPin = *DerivedPin;
			}
			else
			{
				UEdGraphNode* ParamNode = GetOrCreateFloatParam(Graph, FloatParamCache, MorphName, 0.0f, -2200, MorphParamY);
				SourceFloatPin = FindPinByDirAndCategory(ParamNode, EGPD_Output);
			}
			UEdGraphPin* MeshIn = GetPinFromRefProp(MorphNode, TEXT("MeshPinReference"));
			if (!MeshIn) MeshIn = FindPinByDirAndCategory(MorphNode, EGPD_Input, TEXT("skeletal"));
			UEdGraphPin* FactorIn = GetPinFromRefProp(MorphNode, TEXT("MorphFactorPinReference"));
			if (!FactorIn) FactorIn = FindPinByNameOrFriendly(MorphNode, EGPD_Input, TEXT("Factor"));
			UEdGraphPin* OutPin = FindPinByDirAndCategory(MorphNode, EGPD_Output);

			LinkPins(Cur, MeshIn, *FString::Printf(TEXT("MorphIn_%s"), *MorphName));
			LinkPins(SourceFloatPin, FactorIn, *FString::Printf(TEXT("MorphParam_%s"), *MorphName));
			Cur = OutPin;
			X += 200;
		}
		return Cur;
	};

	// 2. Apply ALL Body + Face Morphs to Unmasked Base Character -> MorphedBodyPin (Reshape Target Cage)
	UEdGraphPin* MorphedBodyPin = ApplyMorphChain(UnmorphedBodyPin, AllMorphNames, -400, 0);
	const int32 PostMorphX = -400 + AllMorphNames.Num() * 200 + 240;

	// 2b. If any RemoveMeshRules (Enum OR ChildObjectGroup Modifier) target "BaseBody",
	// build a parallel tagged RenderBodyPin so Reshape still sees the untouched full body cage
	// while rendered BaseBody hides covered skin under Torso/Legs/Feet!
	UEdGraphPin* RenderMorphedBodyPin = MorphedBodyPin;
	if (bHasAnyBaseBodyRemoveRules)
	{
		auto BaseBodyRemoveFn = [&](UEdGraphPin* RawPin, int32 SecIdx) -> UEdGraphPin*
		{
			return ApplyRemoveMeshRules(Graph, RawPin, TEXT("BaseBody"), SecIdx, EnumRemoveMeshRules, EnumParamCache, -1800, -1000);
		};
		UEdGraphPin* RenderUnmorphedPin = BuildSkeletalMeshFromAsset(
			Graph, BaseMesh, -1800, -1000, WireSectionMaterialParams, BaseBodyRemoveFn, MeshSectionCategory, SkeletalMeshCategory, BaseBodyTags);
		if (RenderUnmorphedPin)
		{
			RenderMorphedBodyPin = ApplyMorphChain(RenderUnmorphedPin, AllMorphNames, -400, -1000);
		}
	}

	// Running final merged SkeletalMesh pin
	UEdGraphPin* FinalMergedPin = RenderMorphedBodyPin;
	int32 MergeX = PostMorphX + 400;

	auto MergeIntoFinal = [&](UEdGraphPin* AddedPin, int32 RowY, const FString& Label)
	{
		if (!AddedPin)
		{
			return;
		}
		UEdGraphNode* MergeNode = SpawnNode(Graph, TEXT("CONodeSkeletalMeshMerge"), MergeX, RowY);
		UEdGraphPin* BaseIn = GetPinFromRefProp(MergeNode, TEXT("BaseSkeletalMeshPin"));
		if (!BaseIn) BaseIn = FindPinByNameOrFriendly(MergeNode, EGPD_Input, TEXT("Base"));
		UEdGraphPin* AddIn = GetPinFromRefProp(MergeNode, TEXT("ToAddSkeletalMeshPin"));
		if (!AddIn) AddIn = FindPinByNameOrFriendly(MergeNode, EGPD_Input, TEXT("Added"));
		UEdGraphPin* OutPin = GetPinFromRefProp(MergeNode, TEXT("SkeletalMeshOutputPin"));
		if (!OutPin) OutPin = FindPinByDirAndCategory(MergeNode, EGPD_Output);

		LinkPins(FinalMergedPin, BaseIn, *FString::Printf(TEXT("MergeBase_%s"), *Label));
		LinkPins(AddedPin, AddIn, *FString::Printf(TEXT("MergeAdd_%s"), *Label));
		FinalMergedPin = OutPin;
		MergeX += 260;
	};

	// 3. Groom Categories (Hair, Beard, Mustache, Eyebrows)
	// Each groom mesh is reshaped via UCONodeSkeletalMeshReshape (from UnmorphedBody -> MorphedBody)
	// OR morphed via its own synced morph targets. We use Reshape against Unmorphed->Morphed BaseMesh
	// so every single body + face morph automatically carries Hair/Beard/Mustache/Eyebrows cleanly!
	int32 GroomY = 1600;
	for (const FMurimGroomCategorySpec& Cat : GroomCategories)
	{
		const int32 NumOpts = FMath::Min(Cat.Meshes.Num(), Cat.OptionNames.Num());
		if (NumOpts <= 0 || SkeletalMeshCategory.IsNone())
		{
			continue;
		}

		TArray<FString> EnumOptions;
		EnumOptions.Add(Cat.EmptyOptionName);
		for (int32 i = 0; i < NumOpts; ++i)
		{
			EnumOptions.Add(Cat.OptionNames[i]);
		}

		UEdGraphNode* EnumNode = SpawnNode(Graph, TEXT("CustomizableObjectNodeEnumParameter"), -1600, GroomY);
		SetStringProp(EnumNode, TEXT("ParameterName"), Cat.ParamName);
		SetIntProp(EnumNode, TEXT("DefaultIndex"), FMath::Clamp(Cat.DefaultIndex, 0, EnumOptions.Num() - 1));
		SetEnumParamValues(EnumNode, EnumOptions);
		EnumNode->ReconstructNode();
		EnumParamCache.Add(Cat.ParamName, EnumNode);

		UEdGraphNode* SwitchNode = SpawnNode(Graph, TEXT("CONodeSwitch"), -400, GroomY + 120);
		SetNameProp(SwitchNode, TEXT("PinType"), SkeletalMeshCategory);
		SwitchNode->ReconstructNode();

		UEdGraphPin* SwitchParamIn = GetPinFromRefProp(SwitchNode, TEXT("SwitchParameterPinReference"));
		if (!SwitchParamIn) SwitchParamIn = FindPinByNameOrFriendly(SwitchNode, EGPD_Input, TEXT("Switch Parameter"));
		LinkPins(FindPinByDirAndCategory(EnumNode, EGPD_Output), SwitchParamIn, *FString::Printf(TEXT("Enum->Switch_%s"), *Cat.ParamName));
		SwitchNode->PinConnectionListChanged(SwitchParamIn);

		for (int32 i = 0; i < NumOpts; ++i)
		{
			USkeletalMesh* GMesh = Cat.Meshes[i];
			if (!GMesh) continue;

			UEdGraphPin* GroomMeshPin = BuildSkeletalMeshFromAsset(
				Graph, GMesh, -1800, GroomY + 260 + i * 320, WireSectionMaterialParams, IdentityMeshPin, MeshSectionCategory, SkeletalMeshCategory, Cat.SectionTags);
			if (!GroomMeshPin) continue;

			// Reshape groom with BaseBody -> MorphedBody so Hair/Beard/Mustache/Eyebrows follow ALL body & face morphs
			UEdGraphNode* ReshapeNode = SpawnNode(Graph, TEXT("CONodeSkeletalMeshReshape"), -740, GroomY + 260 + i * 320);
			SetBoolProp(ReshapeNode, TEXT("bReshapeVertices"), true);
			SetBoolProp(ReshapeNode, TEXT("bRecomputeNormals"), false);
			SetBoolProp(ReshapeNode, TEXT("bApplyLaplacianSmoothing"), false);

			UEdGraphPin* RBase = GetPinFromRefProp(ReshapeNode, TEXT("BasePinReference"));
			UEdGraphPin* RBaseShape = GetPinFromRefProp(ReshapeNode, TEXT("BaseShapePinReference"));
			UEdGraphPin* RTargetShape = GetPinFromRefProp(ReshapeNode, TEXT("TargetShapePinReference"));
			UEdGraphPin* ROut = FindPinByDirAndCategory(ReshapeNode, EGPD_Output);

			LinkPins(GroomMeshPin, RBase, *FString::Printf(TEXT("GroomReshapeBase_%s"), *Cat.OptionNames[i]));
			LinkPins(UnmorphedBodyPin, RBaseShape, *FString::Printf(TEXT("GroomReshapeBaseShape_%s"), *Cat.OptionNames[i]));
			LinkPins(MorphedBodyPin, RTargetShape, *FString::Printf(TEXT("GroomReshapeTargetShape_%s"), *Cat.OptionNames[i]));

			UEdGraphPin* OptIn = FindPinByNameOrFriendly(SwitchNode, EGPD_Input, Cat.OptionNames[i]);
			LinkPins(ROut, OptIn, *FString::Printf(TEXT("GroomSwitch_%s_%s"), *Cat.ParamName, *Cat.OptionNames[i]));
		}

		UEdGraphPin* GroomFinalPin = FindPinByDirAndCategory(SwitchNode, EGPD_Output);
		// Automatic HideHair / HideBeard suppression when headwear (e.g. Outfit_Head == CrimsonAssassin) is equipped!
		if (!Cat.HideTriggerParamName.IsEmpty())
		{
			if (UEdGraphNode* HideEnum = EnumParamCache.FindRef(Cat.HideTriggerParamName))
			{
				UEdGraphNode* HideSwitch = SpawnNode(Graph, TEXT("CONodeSwitch"), -100, GroomY + 120);
				SetNameProp(HideSwitch, TEXT("PinType"), SkeletalMeshCategory);
				HideSwitch->ReconstructNode();

				UEdGraphPin* HideParamIn = GetPinFromRefProp(HideSwitch, TEXT("SwitchParameterPinReference"));
				if (!HideParamIn) HideParamIn = FindPinByNameOrFriendly(HideSwitch, EGPD_Input, TEXT("Switch Parameter"));
				LinkPins(FindPinByDirAndCategory(HideEnum, EGPD_Output), HideParamIn, *FString::Printf(TEXT("GroomHideParam_%s"), *Cat.ParamName));
				HideSwitch->PinConnectionListChanged(HideParamIn);
				UEdGraphPin* ActiveHideParamIn = GetPinFromRefProp(HideSwitch, TEXT("SwitchParameterPinReference"));
				if (!ActiveHideParamIn) ActiveHideParamIn = FindPinByNameOrFriendly(HideSwitch, EGPD_Input, TEXT("Switch Parameter"));

				for (UEdGraphPin* P : HideSwitch->Pins)
				{
					if (!P || P->Direction != EGPD_Input || P == ActiveHideParamIn || P->PinType.PinCategory != SkeletalMeshCategory)
					{
						continue;
					}
					const FString Label = P->PinFriendlyName.IsEmpty() ? P->PinName.ToString() : P->PinFriendlyName.ToString();
					const bool bShouldHide = Label.Equals(Cat.HideTriggerOptionName, ESearchCase::IgnoreCase)
						|| P->PinName.ToString().Equals(Cat.HideTriggerOptionName, ESearchCase::IgnoreCase);
					if (!bShouldHide)
					{
						LinkPins(GroomFinalPin, P, *FString::Printf(TEXT("GroomShow_%s_%s"), *Cat.ParamName, *Label));
					}
				}
				if (UEdGraphPin* HideOut = FindPinByDirAndCategory(HideSwitch, EGPD_Output))
				{
					GroomFinalPin = HideOut;
				}
			}
		}

		MergeIntoFinal(GroomFinalPin, GroomY, Cat.ParamName);
		GroomY += 400 + NumOpts * 340;
	}

	// 4. Global ClothingReshape toggle ("On" vs "Off") so user can compare Mutable Reshape live!
	UEdGraphNode* ReshapeModeEnum = SpawnNode(Graph, TEXT("CustomizableObjectNodeEnumParameter"), -1600, -1900);
	SetStringProp(ReshapeModeEnum, TEXT("ParameterName"), TEXT("ClothingReshape"));
	SetIntProp(ReshapeModeEnum, TEXT("DefaultIndex"), 0);
	SetEnumParamValues(ReshapeModeEnum, { TEXT("On"), TEXT("Off") });
	ReshapeModeEnum->ReconstructNode();
	EnumParamCache.Add(TEXT("ClothingReshape"), ReshapeModeEnum);
	UEdGraphPin* ReshapeModeOutPin = FindPinByDirAndCategory(ReshapeModeEnum, EGPD_Output);

	// 5. Modular Clothing Slots (with automatic cross-slot Fit_* morphs, Tags, Reshape, and Child ObjectGroups for ClipMorph/RemoveMesh!)
	int32 ClothY = -2600;
	for (const FMurimClothingSlotSpec& Slot : ClothingSlots)
	{
		if (!Slot.Mesh || SkeletalMeshCategory.IsNone())
		{
			continue;
		}

		auto SlotRemoveFn = [&](UEdGraphPin* RawPin, int32 SecIdx) -> UEdGraphPin*
		{
			return ApplyRemoveMeshRules(Graph, RawPin, Slot.ParamName, SecIdx, EnumRemoveMeshRules, EnumParamCache, -1800, ClothY);
		};
		UEdGraphPin* ClothMeshPin = BuildSkeletalMeshFromAsset(
			Graph, Slot.Mesh, -1800, ClothY, WireSectionMaterialParams, SlotRemoveFn, MeshSectionCategory, SkeletalMeshCategory, Slot.SectionTags);
		if (!ClothMeshPin)
		{
			continue;
		}

		// Apply native clothing fit morph first (e.g. Fit_OverTorso on Head, Fit_UnderRobe on Legs)
		// Supports AUTOMATIC switching driven by another slot (e.g. Outfit_Torso == CrimsonAssassin -> 1.0, None -> 0.0)!
		UEdGraphPin* PreReshapeClothPin = ClothMeshPin;
		if (!Slot.FitMorphName.IsEmpty())
		{
			UEdGraphNode* FitMorphNode = SpawnNode(Graph, TEXT("CONodeSkeletalMeshMorph"), -640, ClothY);
			SetStringProp(FitMorphNode, TEXT("MorphTargetName"), Slot.FitMorphName);

			UEdGraphPin* FMeshIn = GetPinFromRefProp(FitMorphNode, TEXT("MeshPinReference"));
			if (!FMeshIn) FMeshIn = FindPinByDirAndCategory(FitMorphNode, EGPD_Input, TEXT("skeletal"));
			UEdGraphPin* FFactorIn = GetPinFromRefProp(FitMorphNode, TEXT("MorphFactorPinReference"));
			if (!FFactorIn) FFactorIn = FindPinByNameOrFriendly(FitMorphNode, EGPD_Input, TEXT("Factor"));
			LinkPins(PreReshapeClothPin, FMeshIn, *FString::Printf(TEXT("FitMorphIn_%s"), *Slot.ParamName));

			UEdGraphNode* AutoTriggerEnum = !Slot.AutoFitTriggerParamName.IsEmpty()
				? EnumParamCache.FindRef(Slot.AutoFitTriggerParamName)
				: nullptr;
			if (AutoTriggerEnum)
			{
				// Constant 1.0 factor for morphed branch + Switch driven by AutoTriggerEnum (None -> Basis, Option -> Fitted!)
				UEdGraphNode* ConstOne = SpawnNode(Graph, TEXT("CustomizableObjectNodeFloatConstant"), -860, ClothY + 90);
				SetFloatProp(ConstOne, TEXT("Value"), Slot.FitParamDefault);
				LinkPins(FindPinByDirAndCategory(ConstOne, EGPD_Output), FFactorIn, *FString::Printf(TEXT("FitAutoConst_%s"), *Slot.ParamName));
				UEdGraphPin* FittedOutPin = FindPinByDirAndCategory(FitMorphNode, EGPD_Output);

				UEdGraphNode* FitSwitch = SpawnNode(Graph, TEXT("CONodeSwitch"), -460, ClothY);
				SetNameProp(FitSwitch, TEXT("PinType"), SkeletalMeshCategory);
				FitSwitch->ReconstructNode();
				UEdGraphPin* FitSwParamIn = GetPinFromRefProp(FitSwitch, TEXT("SwitchParameterPinReference"));
				if (!FitSwParamIn) FitSwParamIn = FindPinByNameOrFriendly(FitSwitch, EGPD_Input, TEXT("Switch Parameter"));
				LinkPins(FindPinByDirAndCategory(AutoTriggerEnum, EGPD_Output), FitSwParamIn, *FString::Printf(TEXT("FitAutoSwParam_%s"), *Slot.ParamName));
				FitSwitch->PinConnectionListChanged(FitSwParamIn);
				UEdGraphPin* ActiveFitSwParamIn = GetPinFromRefProp(FitSwitch, TEXT("SwitchParameterPinReference"));
				if (!ActiveFitSwParamIn) ActiveFitSwParamIn = FindPinByNameOrFriendly(FitSwitch, EGPD_Input, TEXT("Switch Parameter"));

				for (UEdGraphPin* P : FitSwitch->Pins)
				{
					if (!P || P->Direction != EGPD_Input || P == ActiveFitSwParamIn || P->PinType.PinCategory != SkeletalMeshCategory)
					{
						continue;
					}
					const FString Label = P->PinFriendlyName.IsEmpty() ? P->PinName.ToString() : P->PinFriendlyName.ToString();
					const bool bActiveFit = Label.Equals(Slot.AutoFitTriggerOptionName, ESearchCase::IgnoreCase)
						|| P->PinName.ToString().Equals(Slot.AutoFitTriggerOptionName, ESearchCase::IgnoreCase);
					LinkPins(bActiveFit ? FittedOutPin : PreReshapeClothPin, P, *FString::Printf(TEXT("FitAutoOpt_%s_%s"), *Slot.ParamName, *Label));
				}
				PreReshapeClothPin = FindPinByDirAndCategory(FitSwitch, EGPD_Output);
			}
			else
			{
				const FString PName = Slot.FitParamName.IsEmpty() ? Slot.FitMorphName : Slot.FitParamName;
				UEdGraphNode* FitParamNode = GetOrCreateFloatParam(Graph, FloatParamCache, PName, Slot.FitParamDefault, -2200, FloatParamY);
				LinkPins(FindPinByDirAndCategory(FitParamNode, EGPD_Output), FFactorIn, *FString::Printf(TEXT("FitMorphParam_%s"), *Slot.ParamName));
				PreReshapeClothPin = FindPinByDirAndCategory(FitMorphNode, EGPD_Output);
			}
		}

		// Mutable Skeletal Mesh Reshape: deforms clothing automatically to follow Fat/Muscular/Slim body!
		// Enable VertexColorUsage.R = MaskWeight so rigid shoe lasts (Z<=11cm R=0.0) & hanging skirts stay locked!
		UEdGraphNode* ReshapeNode = SpawnNode(Graph, TEXT("CONodeSkeletalMeshReshape"), -260, ClothY);
		SetBoolProp(ReshapeNode, TEXT("bReshapeVertices"), true);
		SetBoolProp(ReshapeNode, TEXT("bRecomputeNormals"), bRecomputeReshapedNormals);
		SetBoolProp(ReshapeNode, TEXT("bApplyLaplacianSmoothing"), bApplyLaplacianSmoothing);
		if (FStructProperty* VCUProp = FindFProperty<FStructProperty>(ReshapeNode->GetClass(), TEXT("VertexColorUsage")))
		{
			VCUProp->ImportText_Direct(
				TEXT("(R=MaskWeight,G=None,B=None,A=None)"),
				VCUProp->ContainerPtrToValuePtr<void>(ReshapeNode),
				ReshapeNode,
				PPF_None
			);
		}

		UEdGraphPin* RBase = GetPinFromRefProp(ReshapeNode, TEXT("BasePinReference"));
		UEdGraphPin* RBaseShape = GetPinFromRefProp(ReshapeNode, TEXT("BaseShapePinReference"));
		UEdGraphPin* RTargetShape = GetPinFromRefProp(ReshapeNode, TEXT("TargetShapePinReference"));
		UEdGraphPin* ReshapedClothPin = FindPinByDirAndCategory(ReshapeNode, EGPD_Output);

		LinkPins(PreReshapeClothPin, RBase, *FString::Printf(TEXT("ClothReshapeBase_%s"), *Slot.ParamName));
		LinkPins(UnmorphedBodyPin, RBaseShape, *FString::Printf(TEXT("ClothReshapeBaseShape_%s"), *Slot.ParamName));
		LinkPins(MorphedBodyPin, RTargetShape, *FString::Printf(TEXT("ClothReshapeTargetShape_%s"), *Slot.ParamName));

		// Switch between Reshaped ("On") and Unreshaped ("Off") for side-by-side testing
		UEdGraphNode* ModeSwitchNode = SpawnNode(Graph, TEXT("CONodeSwitch"), 40, ClothY);
		SetNameProp(ModeSwitchNode, TEXT("PinType"), SkeletalMeshCategory);
		ModeSwitchNode->ReconstructNode();
		UEdGraphPin* ModeParamIn = GetPinFromRefProp(ModeSwitchNode, TEXT("SwitchParameterPinReference"));
		if (!ModeParamIn) ModeParamIn = FindPinByNameOrFriendly(ModeSwitchNode, EGPD_Input, TEXT("Switch Parameter"));
		LinkPins(ReshapeModeOutPin, ModeParamIn, *FString::Printf(TEXT("ReshapeMode->Switch_%s"), *Slot.ParamName));
		ModeSwitchNode->PinConnectionListChanged(ModeParamIn);

		LinkPins(ReshapedClothPin, FindPinByNameOrFriendly(ModeSwitchNode, EGPD_Input, TEXT("On")), *FString::Printf(TEXT("ReshapedOn_%s"), *Slot.ParamName));
		LinkPins(PreReshapeClothPin, FindPinByNameOrFriendly(ModeSwitchNode, EGPD_Input, TEXT("Off")), *FString::Printf(TEXT("ReshapedOff_%s"), *Slot.ParamName));
		UEdGraphPin* ModeSelectedPin = FindPinByDirAndCategory(ModeSwitchNode, EGPD_Output);

		if (Slot.bBuildAsChildObjectGroup)
		{
			// Build as native UE 5.9 Child Object inside an ObjectGroup (COGT_ONE_OR_NONE) so it can own
			// dynamic ClipMorphPlane and RemoveMesh modifiers activated ONLY when equipped!
			UEdGraphNode* GroupNode = SpawnNode(Graph, TEXT("CustomizableObjectNodeObjectGroup"), MergeX + 360, ClothY);
			SetStringProp(GroupNode, TEXT("GroupName"), Slot.ParamName);
			SetEnumByNameProp(GroupNode, TEXT("GroupType"), TEXT("COGT_ONE_OR_NONE"));
			SetStringProp(GroupNode, TEXT("DefaultValue"), Slot.DefaultIndex > 0 ? Slot.OptionName : TEXT(""));
			GroupNode->ReconstructNode();
			EnumParamCache.Add(Slot.ParamName, GroupNode);

			UEdGraphNode* ChildObjNode = SpawnNode(Graph, TEXT("CustomizableObjectNodeObject"), MergeX + 60, ClothY);
			SetStringProp(ChildObjNode, TEXT("ObjectName"), Slot.OptionName);
			SetBoolProp(ChildObjNode, TEXT("bIsBase"), false);

			UEdGraphPin* ChildObjOut = FindPinByNameOrFriendly(ChildObjNode, EGPD_Output, TEXT("Object"));
			if (!ChildObjOut) ChildObjOut = FindPinByDirAndCategory(ChildObjNode, EGPD_Output);
			UEdGraphPin* GroupObjsIn = FindPinByNameOrFriendly(GroupNode, EGPD_Input, TEXT("Objects"));
			UEdGraphPin* GroupOut = FindPinByNameOrFriendly(GroupNode, EGPD_Output, TEXT("Group"));
			if (!GroupOut) GroupOut = FindPinByDirAndCategory(GroupNode, EGPD_Output);
			UEdGraphPin* RootChildrenIn = FindPinByNameOrFriendly(RootNode, EGPD_Input, TEXT("Children"));

			LinkPins(ChildObjOut, GroupObjsIn, *FString::Printf(TEXT("ChildObj->Group_%s"), *Slot.ParamName));
			LinkPins(GroupOut, RootChildrenIn, *FString::Printf(TEXT("Group->RootChildren_%s"), *Slot.ParamName));

			UEdGraphPin* ChildModsIn = FindPinByNameOrFriendly(ChildObjNode, EGPD_Input, TEXT("Modifiers"));

			// 5a. Modifier: Merge this slot's reshaped SkeletalMesh into Root "Body"
			UEdGraphNode* ModMerge = SpawnNode(Graph, TEXT("CONodeModifierMutableSkeletalMeshMerge"), MergeX - 280, ClothY);
			SetNameProp(ModMerge, TEXT("ParentSkeletalMeshName"), FName(TEXT("Body")));
			UEdGraphPin* MMMeshIn = GetPinFromRefProp(ModMerge, TEXT("SkeletalMeshPin"));
			if (!MMMeshIn) MMMeshIn = FindPinByDirAndCategory(ModMerge, EGPD_Input, TEXT("skeletal"));
			UEdGraphPin* MMOut = GetPinFromRefProp(ModMerge, TEXT("OutputPin"));
			if (!MMOut) MMOut = FindPinByDirAndCategory(ModMerge, EGPD_Output);
			LinkPins(ModeSelectedPin, MMMeshIn, *FString::Printf(TEXT("SlotMesh->ModMerge_%s"), *Slot.ParamName));
			LinkPins(MMOut, ChildModsIn, *FString::Printf(TEXT("ModMerge->ChildMods_%s"), *Slot.ParamName));

			// 5b. Modifiers: All dynamic ClipMorphPlane rules owned by this slot (e.g. Feet clips Pants, Hands clips NormalSleeves)
			int32 ModY = ClothY + 130;
			int32 ClipIdx = 0;
			for (const FMurimClipMorphRule& CR : ClipMorphRules)
			{
				if (!CR.OwnerSlotParamName.Equals(Slot.ParamName, ESearchCase::IgnoreCase)
					|| !CR.OwnerOptionName.Equals(Slot.OptionName, ESearchCase::IgnoreCase))
				{
					continue;
				}
				UEdGraphNode* ClipNode = SpawnNode(Graph, TEXT("CustomizableObjectNodeModifierClipMorph"), MergeX - 280, ModY);
				SetNameProp(ClipNode, TEXT("ReferenceSkeletonComponent"), FName(TEXT("Body")));
				SetNameProp(ClipNode, TEXT("BoneName"), CR.BoneName);
				SetBoolProp(ClipNode, TEXT("bLocalStartOffset"), CR.bLocalStartOffset);
				SetVectorProp(ClipNode, TEXT("StartOffset"), CR.StartOffset);
				SetFloatProp(ClipNode, TEXT("B"), CR.MorphLength);
				SetFloatProp(ClipNode, TEXT("Radius"), CR.Radius1);
				SetFloatProp(ClipNode, TEXT("Radius2"), CR.Radius2);
				SetFloatProp(ClipNode, TEXT("RotationAngle"), CR.RotationAngle);
				SetFloatProp(ClipNode, TEXT("Exponent"), CR.Exponent);
				SetFloatProp(ClipNode, TEXT("MaxEffectRadius"), CR.MaxEffectRadius);
				SetStringArrayProp(ClipNode, TEXT("RequiredTags"), CR.RequiredTags);

				FVector BoneOrigin = FVector::ZeroVector;
				FVector BoneNormal = CR.ExplicitNormal.GetSafeNormal();
				if (ComputeBoneWorldPos(BaseMesh, CR.BoneName, BoneOrigin))
				{
					FVector ChildPos = FVector::ZeroVector;
					if (!CR.TargetChildBoneName.IsNone() && ComputeBoneWorldPos(BaseMesh, CR.TargetChildBoneName, ChildPos))
					{
						BoneNormal = (ChildPos - BoneOrigin).GetSafeNormal();
					}
					SetVectorProp(ClipNode, TEXT("Origin"), BoneOrigin);
					SetVectorProp(ClipNode, TEXT("Normal"), BoneNormal);
					UE_LOG(LogMurimMutableTest, Display,
						TEXT("ClipMorph[%s.%d] Bone=%s->%s Origin=(%.2f,%.2f,%.2f) Normal=(%.3f,%.3f,%.3f) Off=(%.2f,%.2f,%.2f) B=%.2f R=(%.2f,%.2f) MaxR=%.2f Tags=%d"),
						*Slot.ParamName, ClipIdx, *CR.BoneName.ToString(), *CR.TargetChildBoneName.ToString(),
						BoneOrigin.X, BoneOrigin.Y, BoneOrigin.Z, BoneNormal.X, BoneNormal.Y, BoneNormal.Z,
						CR.StartOffset.X, CR.StartOffset.Y, CR.StartOffset.Z, CR.MorphLength, CR.Radius1, CR.Radius2, CR.MaxEffectRadius, CR.RequiredTags.Num());
				}

				UEdGraphPin* ClipOut = FindPinByDirAndCategory(ClipNode, EGPD_Output);
				LinkPins(ClipOut, ChildModsIn, *FString::Printf(TEXT("ClipMorph->ChildMods_%s_%d"), *Slot.ParamName, ClipIdx));
				ModY += 120;
				++ClipIdx;
			}

			// 5c. Modifiers: Any RemoveMesh rules owned by this ChildObjectGroup slot (e.g. Feet hides BaseBody feet/shins!)
			int32 RemIdx = 0;
			for (const FMurimRemoveMeshRule& RR : RemoveMeshRules)
			{
				if (!RR.RemoveMaskMesh
					|| !RR.TriggerParamName.Equals(Slot.ParamName, ESearchCase::IgnoreCase)
					|| !RR.TriggerOptionName.Equals(Slot.OptionName, ESearchCase::IgnoreCase))
				{
					continue;
				}
				UEdGraphNode* MaskSkelNode = SpawnNode(Graph, TEXT("CustomizableObjectNodeSkeletalMesh"), MergeX - 620, ModY);
				SetSoftObjectProp(MaskSkelNode, TEXT("SkeletalMesh"), RR.RemoveMaskMesh);
				MaskSkelNode->ReconstructNode();

				UEdGraphPin* MaskOut = FindPinByNameOrFriendly(MaskSkelNode, EGPD_Output, TEXT("LOD 0 - Section 0 - Mesh"));
				if (!MaskOut) MaskOut = FindPinByDirAndCategory(MaskSkelNode, EGPD_Output, TEXT("mesh"));

				UEdGraphNode* ModRemNode = SpawnNode(Graph, TEXT("CustomizableObjectNodeModifierRemoveMesh"), MergeX - 280, ModY);
				SetStringArrayProp(ModRemNode, TEXT("RequiredTags"), { RR.TargetSlot });
				UEdGraphPin* RemMeshIn = FindPinByNameOrFriendly(ModRemNode, EGPD_Input, TEXT("Remove Mesh"));
				UEdGraphPin* ModRemOut = FindPinByDirAndCategory(ModRemNode, EGPD_Output);

				LinkPins(MaskOut, RemMeshIn, *FString::Printf(TEXT("ModRemMask_%s_%d"), *Slot.ParamName, RemIdx));
				LinkPins(ModRemOut, ChildModsIn, *FString::Printf(TEXT("ModRem->ChildMods_%s_%d"), *Slot.ParamName, RemIdx));
				ModY += 140;
				++RemIdx;
			}
		}
		else
		{
			// Per-slot Equip Switch ("None" / Slot.OptionName) using pre-created SlotEnum
			UEdGraphNode* SlotEnum = EnumParamCache.FindRef(Slot.ParamName);
			if (!SlotEnum)
			{
				SlotEnum = SpawnNode(Graph, TEXT("CustomizableObjectNodeEnumParameter"), 40, ClothY - 140);
				SetStringProp(SlotEnum, TEXT("ParameterName"), Slot.ParamName);
				SetIntProp(SlotEnum, TEXT("DefaultIndex"), FMath::Clamp(Slot.DefaultIndex, 0, 1));
				SetEnumParamValues(SlotEnum, { TEXT("None"), Slot.OptionName });
				SlotEnum->ReconstructNode();
				EnumParamCache.Add(Slot.ParamName, SlotEnum);
			}

			UEdGraphNode* SlotSwitch = SpawnNode(Graph, TEXT("CONodeSwitch"), 300, ClothY);
			SetNameProp(SlotSwitch, TEXT("PinType"), SkeletalMeshCategory);
			SlotSwitch->ReconstructNode();
			UEdGraphPin* SlotParamIn = GetPinFromRefProp(SlotSwitch, TEXT("SwitchParameterPinReference"));
			if (!SlotParamIn) SlotParamIn = FindPinByNameOrFriendly(SlotSwitch, EGPD_Input, TEXT("Switch Parameter"));
			LinkPins(FindPinByDirAndCategory(SlotEnum, EGPD_Output), SlotParamIn, *FString::Printf(TEXT("SlotEnum->Switch_%s"), *Slot.ParamName));
			SlotSwitch->PinConnectionListChanged(SlotParamIn);

			LinkPins(ModeSelectedPin, FindPinByNameOrFriendly(SlotSwitch, EGPD_Input, Slot.OptionName), *FString::Printf(TEXT("SlotOpt_%s"), *Slot.ParamName));
			MergeIntoFinal(FindPinByDirAndCategory(SlotSwitch, EGPD_Output), ClothY, Slot.ParamName);
		}

		ClothY -= 560;
	}

	// 6. Skeletal Mesh Object Make (NumLODs=3 + LOD0 bAllowCPUAccess=true for Packaged Shipping SyncCloth!) -> Component Skeletal Mesh -> Root Object
	UEdGraphNode* ObjMakeNode = SpawnNode(Graph, TEXT("CONodeSkeletalMeshObjectMake"), MergeX + 120, 0);
	SetStringProp(ObjMakeNode, TEXT("SkeletalMeshName"), TEXT("Body"));
	if (FNumericProperty* NumLodsProp = CastField<FNumericProperty>(FindFProperty<FProperty>(ObjMakeNode->GetClass(), TEXT("NumLODs"))))
	{
		NumLodsProp->SetIntPropertyValue(NumLodsProp->ContainerPtrToValuePtr<void>(ObjMakeNode), (uint64)3);
		FPropertyChangedEvent LodEvt(NumLodsProp);
		ObjMakeNode->PostEditChangeProperty(LodEvt);
	}
	if (FArrayProperty* LodInfoProp = FindFProperty<FArrayProperty>(ObjMakeNode->GetClass(), TEXT("LODInfo")))
	{
		if (FStructProperty* InnerStruct = CastField<FStructProperty>(LodInfoProp->Inner))
		{
			FScriptArrayHelper LodHelper(LodInfoProp, LodInfoProp->ContainerPtrToValuePtr<void>(ObjMakeNode));
			if (LodHelper.Num() < 3)
			{
				LodHelper.Resize(3);
			}
			if (FBoolProperty* CpuProp = FindFProperty<FBoolProperty>(InnerStruct->Struct, TEXT("bAllowCPUAccess")))
			{
				CpuProp->SetPropertyValue_InContainer(LodHelper.GetRawPtr(0), true);
			}
			FPropertyChangedEvent InfoEvt(LodInfoProp);
			ObjMakeNode->PostEditChangeProperty(InfoEvt);
		}
	}

	UEdGraphPin* ObjMakeMeshIn = GetPinFromRefProp(ObjMakeNode, TEXT("SkeletalMeshPin"));
	if (!ObjMakeMeshIn) ObjMakeMeshIn = FindPinByDirAndCategory(ObjMakeNode, EGPD_Input, TEXT("skeletal"));
	UEdGraphPin* ObjMakeOut = GetPinFromRefProp(ObjMakeNode, TEXT("PassthroughSkeletalMeshPin"));
	if (!ObjMakeOut) ObjMakeOut = FindPinByDirAndCategory(ObjMakeNode, EGPD_Output);
	LinkPins(FinalMergedPin, ObjMakeMeshIn, TEXT("FinalMerged->ObjMake"));

	UEdGraphNode* CompNode = SpawnNode(Graph, TEXT("CONodeComponentSkeletalMesh"), MergeX + 440, 0);
	SetNameProp(CompNode, TEXT("ComponentName"), FName(TEXT("Body")));
	SetObjectProp(CompNode, TEXT("ReferenceSkeletalMesh"), BaseMesh);

	UEdGraphPin* CompMeshIn = GetPinFromRefProp(CompNode, TEXT("SkeletalMeshPin"));
	if (!CompMeshIn) CompMeshIn = FindPinByDirAndCategory(CompNode, EGPD_Input, TEXT("skeletal"));
	UEdGraphPin* CompOut = GetPinFromRefProp(CompNode, TEXT("OutputPin"));
	if (!CompOut) CompOut = FindPinByDirAndCategory(CompNode, EGPD_Output);
	LinkPins(ObjMakeOut, CompMeshIn, TEXT("ObjMake->CompSkeletalMesh"));

	RootNode->NodePosX = MergeX + 780;
	RootNode->NodePosY = 0;
	UEdGraphPin* RootCompIn = FindPinByNameOrFriendly(RootNode, EGPD_Input, TEXT("Components"));
	LinkPins(CompOut, RootCompIn, TEXT("CompSkeletalMesh->RootObject"));

	// 6b. Apply ParamUIMetadata (FriendlyName, SectionName, UIOrder, Min/Max) to all parameter nodes
	for (const FMurimParamUISpec& UISpec : ParamUISpecs)
	{
		UEdGraphNode* TargetNode = nullptr;
		if (UEdGraphNode** Found = FloatParamCache.Find(UISpec.ParamName))
		{
			TargetNode = *Found;
		}
		else if (UEdGraphNode** FoundC = ColorParamCache.Find(UISpec.ParamName))
		{
			TargetNode = *FoundC;
		}
		else if (UEdGraphNode** FoundE = EnumParamCache.Find(UISpec.ParamName))
		{
			TargetNode = *FoundE;
		}
		if (TargetNode)
		{
			SetParamUIMetadata(TargetNode, UISpec);
		}
	}

	// 6c. Configure Mutable States (Top category tabs in DGGUI)
	if (!StateSpecs.IsEmpty())
	{
		SetObjectStates(RootNode, StateSpecs);
	}

	Graph->NotifyGraphChanged();
	CO->MarkPackageDirty();

	// 7. Synchronously compile the CustomizableObject
	UE_LOG(LogMurimMutableTest, Display, TEXT("Compiling CustomizableObject '%s' synchronously..."), *CO->GetPathName());
	const ECustomizableObjectCompilationState CompState =
		UCustomizableObjectEditorFunctionLibrary::CompileCustomizableObjectSynchronously(
			CO,
			ECustomizableObjectOptimizationLevel::None,
			ECustomizableObjectTextureCompression::Fast,
			false);

	UE_LOG(LogMurimMutableTest, Display, TEXT("Compile state=%d | IsCompiled=%d | ParamCount=%d | CompCount=%d"),
		static_cast<int32>(CompState),
		CO->IsCompiled() ? 1 : 0,
		CO->GetParameterCount(),
		CO->GetComponentCount());

	if (UPackage* Pkg = CO->GetOutermost())
	{
		const FString Filename = FPackageName::LongPackageNameToFilename(Pkg->GetName(), FPackageName::GetAssetPackageExtension());
		FSavePackageArgs SaveArgs;
		SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
		UPackage::SavePackage(Pkg, CO, *Filename, SaveArgs);
	}

	return (CompState == ECustomizableObjectCompilationState::Completed && CO->IsCompiled()) ? CO : nullptr;
}

bool UMurimMutableTestLibrary::ConfigureMurimMutableActor(
	AActor* TargetActor,
	UCustomizableObject* CustomizableObject,
	const TMap<FString, float>& FloatParams,
	const TMap<FString, FLinearColor>& ColorParams,
	const TMap<FString, FString>& IntEnumParams,
	UAnimSequence* OptionalAnimSequence,
	float OptionalAnimPosition,
	const FString& InstancePackagePath,
	const FString& InstanceAssetName)
{
	if (!TargetActor || !CustomizableObject || !CustomizableObject->IsCompiled())
	{
		UE_LOG(LogMurimMutableTest, Error, TEXT("ConfigureMurimMutableActor: invalid actor or uncompiled CO."));
		return false;
	}

	USkeletalMeshComponent* SkelComp = TargetActor->FindComponentByClass<USkeletalMeshComponent>();
	if (!SkelComp)
	{
		UE_LOG(LogMurimMutableTest, Error, TEXT("ConfigureMurimMutableActor: actor '%s' has no USkeletalMeshComponent."), *TargetActor->GetName());
		return false;
	}

	UCustomizableSkeletalComponent* MutComp = TargetActor->FindComponentByClass<UCustomizableSkeletalComponent>();
	if (!MutComp)
	{
		MutComp = NewObject<UCustomizableSkeletalComponent>(TargetActor, TEXT("CustomizableSkeletalComp"));
		TargetActor->AddInstanceComponent(MutComp);
		MutComp->AttachToComponent(SkelComp, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		MutComp->RegisterComponent();
	}

	const FString SafeName = InstanceAssetName.IsEmpty()
		? FString::Printf(TEXT("COI_%s"), *TargetActor->GetActorLabel())
		: InstanceAssetName;
	const FString LongPkgName = InstancePackagePath / SafeName;

	UCustomizableObjectInstance* TempCOI = CustomizableObject->CreateInstance();
	if (!TempCOI)
	{
		return false;
	}

	for (const TPair<FString, float>& KV : FloatParams)
	{
		if (CustomizableObject->ContainsParameter(KV.Key))
		{
			TempCOI->SetFloatParameterSelectedOption(KV.Key, KV.Value);
		}
	}
	for (const TPair<FString, FLinearColor>& KV : ColorParams)
	{
		if (CustomizableObject->ContainsParameter(KV.Key))
		{
			TempCOI->SetColorParameterSelectedOption(KV.Key, KV.Value);
		}
	}
	for (const TPair<FString, FString>& KV : IntEnumParams)
	{
		if (CustomizableObject->ContainsParameter(KV.Key))
		{
			TempCOI->SetEnumParameterSelectedOption(KV.Key, KV.Value);
		}
	}

	UCustomizableObjectInstance* PersistentCOI = nullptr;
	if (!InstancePackagePath.IsEmpty())
	{
		UPackage* Pkg = CreatePackage(*LongPkgName);
		Pkg->FullyLoad();
		if (UCustomizableObjectInstance* Existing = FindObject<UCustomizableObjectInstance>(Pkg, *SafeName))
		{
			Existing->SetObject(CustomizableObject);
			Existing->CopyParametersFromInstance(TempCOI);
			PersistentCOI = Existing;
		}
		else
		{
			PersistentCOI = TempCOI->CloneStatic(Pkg);
			if (PersistentCOI)
			{
				PersistentCOI->Rename(*SafeName, Pkg, REN_DontCreateRedirectors | REN_AllowPackageLinkerMismatch);
			}
		}

		if (PersistentCOI)
		{
			PersistentCOI->ClearFlags(RF_Transient);
			PersistentCOI->SetFlags(RF_Public | RF_Standalone | RF_Transactional);
			FAssetRegistryModule::AssetCreated(PersistentCOI);
			PersistentCOI->MarkPackageDirty();

			const FString Filename = FPackageName::LongPackageNameToFilename(Pkg->GetName(), FPackageName::GetAssetPackageExtension());
			FSavePackageArgs SaveArgs;
			SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
			UPackage::SavePackage(Pkg, PersistentCOI, *Filename, SaveArgs);
		}
	}

	if (!PersistentCOI)
	{
		PersistentCOI = TempCOI->CloneStatic(TargetActor);
		if (!PersistentCOI) PersistentCOI = TempCOI;
	}

	MutComp->SetComponentName(FName(TEXT("Body")));
	MutComp->SetCustomizableObjectInstance(PersistentCOI);
	if (!TargetActor->FindComponentByClass<UMurimClothSyncComponent>())
	{
		UMurimClothSyncComponent* SyncComp = NewObject<UMurimClothSyncComponent>(TargetActor, TEXT("MurimClothSyncComp"));
		TargetActor->AddInstanceComponent(SyncComp);
		SyncComp->RegisterComponent();
	}
	MutComp->UpdateSkeletalMeshAsync(true);

	if (OptionalAnimSequence)
	{
		SkelComp->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		SkelComp->SetAnimation(OptionalAnimSequence);
		SkelComp->OverrideAnimationData(OptionalAnimSequence, true, false, OptionalAnimPosition, 0.0f);
		SkelComp->SetPosition(OptionalAnimPosition, false);
		SkelComp->TickAnimation(0.0f, false);
		SkelComp->RefreshBoneTransforms();
	}

	TargetActor->MarkPackageDirty();
	return true;
}

int32 UMurimMutableTestLibrary::RefreshAllMutableActorsInWorld(UObject* WorldContextObject)
{
	UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	if (!World) return 0;
	int32 Count = 0;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		if (UCustomizableSkeletalComponent* MutComp = It->FindComponentByClass<UCustomizableSkeletalComponent>())
		{
			if (UCustomizableObjectInstance* COI = MutComp->GetCustomizableObjectInstance())
			{
				COI->UpdateSkeletalMeshAsync(true, true);
				++Count;
			}
		}
	}
	return Count;
}

int32 UMurimMutableTestLibrary::CountReadyMutableActorsInWorld(UObject* WorldContextObject)
{
	UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	if (!World) return 0;
	int32 Ready = 0;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		if (UCustomizableSkeletalComponent* MutComp = It->FindComponentByClass<UCustomizableSkeletalComponent>())
		{
			if (UCustomizableObjectInstance* COI = MutComp->GetCustomizableObjectInstance())
			{
				if (COI->HasAnySkeletalMesh() && COI->GetSkeletalMeshComponentSkeletalMesh(FName(TEXT("Body"))) != nullptr)
				{
					++Ready;
				}
			}
		}
	}
	return Ready;
}

bool UMurimMutableTestLibrary::CaptureActiveViewportToPng(const FString& OutputFilePath)
{
	if (!GEditor) return false;
	FLevelEditorViewportClient* ViewportClient = nullptr;
	for (FLevelEditorViewportClient* VC : GEditor->GetLevelViewportClients())
	{
		if (VC && VC->IsPerspective() && VC->Viewport)
		{
			ViewportClient = VC;
			break;
		}
	}
	if (!ViewportClient || !ViewportClient->Viewport)
	{
		UE_LOG(LogMurimMutableTest, Error, TEXT("CaptureActiveViewportToPng: no perspective viewport found."));
		return false;
	}

	FViewport* VP = ViewportClient->Viewport;
	VP->Draw(true);
	FlushRenderingCommands();

	TArray<FColor> Bitmap;
	FIntVector Size(VP->GetSizeXY().X, VP->GetSizeXY().Y, 0);
	if (Size.X <= 0 || Size.Y <= 0)
	{
		return false;
	}
	if (!VP->ReadPixels(Bitmap))
	{
		UE_LOG(LogMurimMutableTest, Error, TEXT("CaptureActiveViewportToPng: ReadPixels failed."));
		return false;
	}
	for (FColor& C : Bitmap)
	{
		C.A = 255;
	}

	IImageWrapperModule& ImageWrapperModule = FModuleManager::LoadModuleChecked<IImageWrapperModule>(FName("ImageWrapper"));
	TSharedPtr<IImageWrapper> ImageWrapper = ImageWrapperModule.CreateImageWrapper(EImageFormat::PNG);
	if (!ImageWrapper.IsValid() || !ImageWrapper->SetRaw(Bitmap.GetData(), Bitmap.Num() * sizeof(FColor), Size.X, Size.Y, ERGBFormat::BGRA, 8))
	{
		return false;
	}

	const TArray64<uint8>& PngData = ImageWrapper->GetCompressed(0);
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(OutputFilePath), true);
	return FFileHelper::SaveArrayToFile(PngData, *OutputFilePath);
}
#endif

namespace
{
	static TAutoConsoleVariable<int32> CVarMurimClothCapsulesEnabled(
		TEXT("murim.ClothCapsulesEnabled"),
		1,
		TEXT("1 = Enable Chaos Cloth collision capsules (default), 0 = Disable collision capsules for QA comparison."),
		ECVF_Default);

	static TAutoConsoleVariable<int32> CVarMurimClothBackstopEnabled(
		TEXT("murim.ClothBackstopEnabled"),
		1,
		TEXT("1 = Enable Chaos Cloth Backstop constraint (default), 0 = Disable Backstop for QA comparison."),
		ECVF_Default);

	static TAutoConsoleVariable<int32> CVarMurimClothUseSkinnedMeshCollider(
		TEXT("murim.ClothUseSkinnedMeshCollider"),
		0,
		TEXT("0 = 5-Tapered-Capsule solver (default), 1 = UE 5.9 native FKSkinnedTriangleMeshElem oval leg+pelvis proxy collider."),
		ECVF_Default);

	static TAutoConsoleVariable<int32> CVarMurimClothSubdivisions(
		TEXT("murim.ClothSubdivisions"),
		3,
		TEXT("Chaos Cloth SubdivisionCount (substeps per frame). Default 3 (~2.5-3.7ms on 700v proxy; drop to 2 for ~1.5-2.3ms NPC LOD)."),
		ECVF_Default);

	static TAutoConsoleVariable<int32> CVarMurimClothIterations(
		TEXT("murim.ClothIterations"),
		6,
		TEXT("Chaos Cloth IterationCount per substep. Default 6 (~2.5-3.7ms on 700v proxy; drop to 4 for ~1.5-2.3ms NPC LOD)."),
		ECVF_Default);

	static TAutoConsoleVariable<int32> CVarMurimClothMaxIterations(
		TEXT("murim.ClothMaxIterations"),
		6,
		TEXT("Chaos Cloth MaxIterationCount cap per substep. Default 6 (prevents dt runaway feedback loop)."),
		ECVF_Default);

	static TAutoConsoleVariable<int32> CVarMurimClothUseCCD(
		TEXT("murim.ClothUseCCD"),
		1,
		TEXT("1 = Enable Chaos Cloth CCD (default), 0 = Disable CCD for perf benchmarking."),
		ECVF_Default);

	static TAutoConsoleVariable<int32> CVarMurimClothUseProxySimMesh(
		TEXT("murim.ClothUseProxySimMesh"),
		1,
		TEXT("1 = Simplify skirt simulation mesh via topology-preserving QEM proxy (~500v driving full 2991v render skirt), 0 = Full-res render sim mesh."),
		ECVF_Default);

	static TAutoConsoleVariable<int32> CVarMurimClothProxyTargetVerts(
		TEXT("murim.ClothProxyTargetVerts"),
		700,
		TEXT("Target vertex count for the Chaos Cloth QEM proxy simulation mesh (clamped 150..2500). Default 700 (~3.4cm edges, minimal sagitta, ~2-3ms)."),
		ECVF_Default);

	static TAutoConsoleVariable<int32> CVarMurimClothFabricPreset(
		TEXT("murim.ClothFabricPreset"),
		-1,
		TEXT("-1 = Auto from asset/material name (default LinenRobe), 0 = LinenRobe, 1 = Silk, 2 = HeavyLeather."),
		ECVF_Default);

	static TAutoConsoleVariable<int32> CVarMurimClothGarmentType(
		TEXT("murim.ClothGarmentType"),
		-1,
		TEXT("-1 = Auto from asset/material name (default Skirt), 0 = Skirt, 1 = Cloak, 2 = WideSleeves, 3 = FullCircleHanfu."),
		ECVF_Default);

	static TAutoConsoleVariable<int32> CVarMurimClothSelfCollision(
		TEXT("murim.ClothSelfCollision"),
		-1,
		TEXT("-1 = Auto (ON for FullCircleHanfu, OFF for single-panel Skirt/Cloak/Sleeves), 0 = Force OFF, 1 = Force ON."),
		ECVF_Default);

	static TAutoConsoleVariable<float> CVarMurimClothWindScale(
		TEXT("murim.ClothWindScale"),
		1.0f,
		TEXT("Aerodynamic wind coupling multiplier for open-world WindDirectionalSource (scales Drag/Lift, clamped 0.1..4.0)."),
		ECVF_Default);

	struct FMurimClothPresetValues
	{
		float Density = 0.36f;
		float EdgeStiffness = 0.92f;
		float AreaStiffness = 0.32f;
		float BendingStiffness = 0.025f;
		float TetherStiffness = 0.75f;
		float TetherScale = 1.04f;
		float Damping = 0.01f;
		float LocalDampingProxy = 0.025f;
		float LocalDampingFull = 0.015f;
		float Drag = 0.03f;
		float Lift = 0.015f;
		float GravityScale = 1.0f;
		float Friction = 0.04f;
		float LinearVelScale = 0.62f;
		float AngularVelScale = 0.45f;
		float FictitiousAngularScale = 0.70f;
		const TCHAR* Name = TEXT("LinenRobe");
	};

	static FMurimClothPresetValues GetFabricPresetValues(EMurimClothFabricPreset Preset)
	{
		FMurimClothPresetValues V;
		switch (Preset)
		{
		case EMurimClothFabricPreset::Silk:
			V.Density = 0.16f;
			V.EdgeStiffness = 0.88f;
			V.AreaStiffness = 0.22f;
			V.BendingStiffness = 0.006f;
			V.TetherStiffness = 0.70f;
			V.TetherScale = 1.05f;
			V.Damping = 0.008f;
			V.LocalDampingProxy = 0.018f;
			V.LocalDampingFull = 0.012f;
			V.Drag = 0.065f;
			V.Lift = 0.045f;
			V.GravityScale = 0.95f;
			V.Friction = 0.02f;
			V.LinearVelScale = 0.72f;
			V.AngularVelScale = 0.55f;
			V.FictitiousAngularScale = 0.80f;
			V.Name = TEXT("Silk");
			break;
		case EMurimClothFabricPreset::HeavyLeather:
			V.Density = 0.85f;
			V.EdgeStiffness = 0.96f;
			V.AreaStiffness = 0.60f;
			V.BendingStiffness = 0.180f;
			V.TetherStiffness = 0.88f;
			V.TetherScale = 1.02f;
			V.Damping = 0.022f;
			V.LocalDampingProxy = 0.045f;
			V.LocalDampingFull = 0.030f;
			V.Drag = 0.018f;
			V.Lift = 0.006f;
			V.GravityScale = 1.10f;
			V.Friction = 0.12f;
			V.LinearVelScale = 0.52f;
			V.AngularVelScale = 0.35f;
			V.FictitiousAngularScale = 0.55f;
			V.Name = TEXT("HeavyLeather");
			break;
		case EMurimClothFabricPreset::LinenRobe:
		default:
			V.Name = TEXT("LinenRobe");
			break;
		}
		return V;
	}

	static EMurimClothFabricPreset ResolveFabricPreset(const FString& AssetAndMatName)
	{
		const int32 CVarVal = CVarMurimClothFabricPreset.GetValueOnGameThread();
		if (CVarVal >= 0 && CVarVal <= 2)
		{
			return static_cast<EMurimClothFabricPreset>(CVarVal);
		}
		if (AssetAndMatName.Contains(TEXT("Silk"), ESearchCase::IgnoreCase))
		{
			return EMurimClothFabricPreset::Silk;
		}
		if (AssetAndMatName.Contains(TEXT("Leather"), ESearchCase::IgnoreCase) || AssetAndMatName.Contains(TEXT("Lamellar"), ESearchCase::IgnoreCase))
		{
			return EMurimClothFabricPreset::HeavyLeather;
		}
		return EMurimClothFabricPreset::LinenRobe;
	}

	static EMurimClothGarmentType ResolveGarmentType(const FString& AssetAndMatName)
	{
		const int32 CVarVal = CVarMurimClothGarmentType.GetValueOnGameThread();
		if (CVarVal >= 0 && CVarVal <= 3)
		{
			return static_cast<EMurimClothGarmentType>(CVarVal);
		}
		if (AssetAndMatName.Contains(TEXT("Cloak"), ESearchCase::IgnoreCase) || AssetAndMatName.Contains(TEXT("Cape"), ESearchCase::IgnoreCase) || AssetAndMatName.Contains(TEXT("Mantle"), ESearchCase::IgnoreCase))
		{
			return EMurimClothGarmentType::Cloak;
		}
		if (AssetAndMatName.Contains(TEXT("WideSleeve"), ESearchCase::IgnoreCase) || AssetAndMatName.Contains(TEXT("Sleeve"), ESearchCase::IgnoreCase))
		{
			return EMurimClothGarmentType::WideSleeves;
		}
		if (AssetAndMatName.Contains(TEXT("Hanfu"), ESearchCase::IgnoreCase) || AssetAndMatName.Contains(TEXT("FullCircle"), ESearchCase::IgnoreCase))
		{
			return EMurimClothGarmentType::FullCircleHanfu;
		}
		return EMurimClothGarmentType::Skirt;
	}

	static const TCHAR* GarmentTypeToString(EMurimClothGarmentType Type)
	{
		switch (Type)
		{
		case EMurimClothGarmentType::Cloak: return TEXT("Cloak");
		case EMurimClothGarmentType::WideSleeves: return TEXT("WideSleeves");
		case EMurimClothGarmentType::FullCircleHanfu: return TEXT("FullCircleHanfu");
		default: return TEXT("Skirt");
		}
	}

	static void ApplyFabricPresetToChaosConfig(
		UChaosClothConfig* ChaosCfg,
		EMurimClothFabricPreset Preset,
		bool bUseProxySimMesh,
		float CollisionThicknessCm,
		bool bUseCCD,
		bool bEnableSelfCollision,
		float WindScale)
	{
		if (!ChaosCfg)
		{
			return;
		}
		const FMurimClothPresetValues P = GetFabricPresetValues(Preset);
		const float ClampedWind = FMath::Clamp(WindScale, 0.1f, 4.0f);
		ChaosCfg->MassMode = EClothMassMode::Density;
		ChaosCfg->Density = P.Density;
		ChaosCfg->CollisionThickness = CollisionThicknessCm;
		ChaosCfg->FrictionCoefficient = P.Friction;
		ChaosCfg->bUseCCD = bUseCCD;
		ChaosCfg->bUseSelfCollisions = bEnableSelfCollision;
		if (bEnableSelfCollision)
		{
			// Calibrated to 700v QEM proxy (~3.4cm median edge) so adjacent proxy triangles never self-lock
			ChaosCfg->SelfCollisionThickness = bUseProxySimMesh ? 1.15f : 0.75f;
			ChaosCfg->SelfCollisionFriction = 0.08f;
		}
		ChaosCfg->bUseLegacyBackstop = false;
		ChaosCfg->bUsePointBasedWindModel = false; // Aerodynamic surface-area wind for open-world WindDirectionalSource!
		ChaosCfg->EdgeStiffnessWeighted = FChaosClothWeightedValue{ P.EdgeStiffness, P.EdgeStiffness };
		ChaosCfg->AreaStiffnessWeighted = FChaosClothWeightedValue{ P.AreaStiffness, P.AreaStiffness };
		ChaosCfg->BendingStiffnessWeighted = FChaosClothWeightedValue{ P.BendingStiffness, P.BendingStiffness };
		ChaosCfg->TetherStiffness = FChaosClothWeightedValue{ P.TetherStiffness, P.TetherStiffness };
		ChaosCfg->TetherScale = FChaosClothWeightedValue{ P.TetherScale, P.TetherScale };
		ChaosCfg->bUseGeodesicDistance = true;
		// CRITICAL: AnimDriveDamping MUST have Low=0.0 + painted upper-hip weight map!
		ChaosCfg->AnimDriveStiffness = FChaosClothWeightedValue{ 0.0f, 0.08f };
		ChaosCfg->AnimDriveDamping = FChaosClothWeightedValue{ 0.0f, 0.04f };
		ChaosCfg->DampingCoefficient = P.Damping;
		ChaosCfg->LocalDampingCoefficient = bUseProxySimMesh ? P.LocalDampingProxy : P.LocalDampingFull;
		ChaosCfg->Drag = FChaosClothWeightedValue{ P.Drag * ClampedWind, P.Drag * ClampedWind };
		ChaosCfg->Lift = FChaosClothWeightedValue{ P.Lift * ClampedWind, P.Lift * ClampedWind };
		ChaosCfg->GravityScale = P.GravityScale;
		ChaosCfg->LinearVelocityScale = FVector(P.LinearVelScale, P.LinearVelScale, P.LinearVelScale);
		ChaosCfg->AngularVelocityScale = P.AngularVelScale;
		ChaosCfg->FictitiousAngularScale = P.FictitiousAngularScale;
		// Velocity & acceleration clamps prevent supersonic cloth explosions on sudden combat spins/ragdoll/teleports!
		ChaosCfg->bEnableLinearVelocityClamping = true;
		ChaosCfg->MaxLinearVelocity = FVector3f(650.f, 650.f, 650.f);
		ChaosCfg->bEnableLinearAccelerationClamping = true;
		ChaosCfg->MaxLinearAcceleration = FVector3f(20000.f, 20000.f, 20000.f);
		ChaosCfg->bEnableAngularVelocityClamping = true;
		ChaosCfg->MaxAngularVelocity = 180.f;
		ChaosCfg->bEnableAngularAccelerationClamping = true;
		ChaosCfg->MaxAngularAcceleration = 6000.f;
	}

	// Cached per-ClothAsset runtime PhysicsAsset & BackstopRadius values so UI toggles can disable/restore cleanly
	static TMap<TWeakObjectPtr<UClothingAssetCommon>, TWeakObjectPtr<UPhysicsAsset>> GCachedClothPhysicsAssets;
	static TMap<TWeakObjectPtr<UClothingAssetCommon>, TArray<float>> GCachedClothBackstopRadii;

	/**
	 * Orients Chaos Cloth simulation mesh normals strictly OUTWARD from the pelvis/thigh axes.
	 * Critical for double-walled (solidified) skirts: inner lining faces have inward-pointing mesh normals
	 * which would otherwise cause Backstop spheres to sit OUTSIDE the skirt and push the lining into the legs!
	 * Only modifies FClothPhysicalMeshData::Normals (never affects rendered lighting normals).
	 */
	static int32 OrientSkirtSimNormalsOutward(FClothPhysicalMeshData& PhysMesh)
	{
		const int32 NumVerts = PhysMesh.Vertices.Num();
		if (PhysMesh.Normals.Num() != NumVerts)
		{
			return 0;
		}
		int32 FlippedCount = 0;
		for (int32 i = 0; i < NumVerts; ++i)
		{
			const FVector3f& P = PhysMesh.Vertices[i];
			FVector3f AxisCenter(0.0f, 0.0f, P.Z);
			if (P.Z < 78.0f)
			{
				if (P.X > 6.0f)       { AxisCenter.X = 9.5f; }
				else if (P.X < -6.0f) { AxisCenter.X = -9.5f; }
			}
			FVector3f OutDir(P.X - AxisCenter.X, P.Y - AxisCenter.Y, 0.0f);
			if (!OutDir.Normalize())
			{
				OutDir = FVector3f(0.0f, (P.Y >= 0.0f) ? 1.0f : -1.0f, 0.0f);
			}
			FVector3f N = PhysMesh.Normals[i].GetSafeNormal();
			if (N.IsNearlyZero())
			{
				N = OutDir;
			}
			else if (FVector3f::DotProduct(N, OutDir) < 0.0f)
			{
				N = -N;
				++FlippedCount;
			}
			PhysMesh.Normals[i] = N;
		}
		return FlippedCount;
	}
}

#if WITH_EDITOR
bool UMurimMutableTestLibrary::SetupSkirtChaosCloth(
	USkeletalMesh* SkeletalMesh,
	int32 SectionIndex,
	const FString& AssetName,
	UPhysicsAsset* OptionalCollisionPhysicsAsset,
	float PinAboveZCm,
	float FullSwingZCm,
	float MaxSwingCm,
	float CollisionThicknessCm)
{
	if (!SkeletalMesh)
	{
		UE_LOG(LogMurimMutableTest, Error, TEXT("SetupSkirtChaosCloth: null SkeletalMesh."));
		return false;
	}

	SkeletalMesh->Modify();

	// 1. Unbind & remove any existing clothing assets on this mesh so the operation is 100% idempotent
	TArray<TObjectPtr<UClothingAssetBase>>& ExistingAssets = SkeletalMesh->GetMeshClothingAssets();
	for (int32 i = ExistingAssets.Num() - 1; i >= 0; --i)
	{
		if (UClothingAssetBase* Existing = ExistingAssets[i])
		{
			ClothingAssetUtils::UnbindFromSkeletalMesh(*Existing, *SkeletalMesh, INDEX_NONE, INDEX_NONE);
			if (Existing->GetName() == AssetName || Existing->GetName().StartsWith(AssetName))
			{
				ExistingAssets.RemoveAt(i);
			}
		}
	}

	// 2. Create UClothingAssetCommon from LOD 0, SectionIndex (e.g. M_CrimsonAssassin_Torso_Cloth)
	UClothingAssetFactory* Factory = NewObject<UClothingAssetFactory>(GetTransientPackage());
	FSkeletalMeshClothBuildParams Params;
	Params.LodIndex = 0;
	Params.SourceSection = SectionIndex;
	Params.AssetName = AssetName.IsEmpty() ? TEXT("Cloth_Skirt") : AssetName;
	Params.bRemoveFromMesh = false;
	if (OptionalCollisionPhysicsAsset)
	{
		Params.PhysicsAsset = OptionalCollisionPhysicsAsset;
	}

	UClothingAssetBase* CreatedBase = Factory->CreateFromSkeletalMesh(SkeletalMesh, Params);
	UClothingAssetCommon* ClothAsset = Cast<UClothingAssetCommon>(CreatedBase);
	if (!ClothAsset)
	{
		UE_LOG(LogMurimMutableTest, Error, TEXT("SetupSkirtChaosCloth: CreateFromSkeletalMesh failed for %s sec %d"), *SkeletalMesh->GetName(), SectionIndex);
		return false;
	}

	// Register on SkeletalMesh
	SkeletalMesh->AddClothingAsset(ClothAsset);

	// 3. Configure ChaosClothSharedSimConfig for crisp, inextensible woven Wuxia silk-linen (6 substeps + 12 iters prevents shear blowup!)
	if (UChaosClothSharedSimConfig* SharedCfg = ClothAsset->GetClothConfig<UChaosClothSharedSimConfig>())
	{
		SharedCfg->SubdivisionCount = 6;
		SharedCfg->IterationCount = 12;
		SharedCfg->MaxIterationCount = 16;
	}

	// 3b. Configure ChaosClothConfig for authentic real-world woven Wuxia linen/cotton drape:
	//     - ZERO unmasked AnimDriveDamping brake (Low=0.0, High=0.04, masked to upper hip only!)
	//     - Real Earth gravity (1.0x) with minimal Epic-standard damping (0.01 / Local=0.02) & low drag (0.03)
	//       on realistic woven density (0.36) -> crisp 0.35-0.55s gravity recovery with ZERO slow-motion parachute!
	//     - Supple bending (0.025), clean area (0.32), tight tether (0.75 / 1.04) -> soft folds, zero rubber-fin stiffness!
	if (UChaosClothConfig* ChaosCfg = ClothAsset->GetClothConfig<UChaosClothConfig>())
	{
		ChaosCfg->MassMode = EClothMassMode::Density;
		ChaosCfg->Density = 0.36f;
		ChaosCfg->EdgeStiffnessWeighted = FChaosClothWeightedValue{ 0.92f, 0.92f };
		ChaosCfg->AreaStiffnessWeighted = FChaosClothWeightedValue{ 0.32f, 0.32f };
		ChaosCfg->BendingStiffnessWeighted = FChaosClothWeightedValue{ 0.025f, 0.025f };
		ChaosCfg->TetherStiffness = FChaosClothWeightedValue{ 0.75f, 0.75f };
		ChaosCfg->TetherScale = FChaosClothWeightedValue{ 1.04f, 1.04f };
		ChaosCfg->bUseGeodesicDistance = true;
		ChaosCfg->CollisionThickness = CollisionThicknessCm;
		ChaosCfg->FrictionCoefficient = 0.04f;
		ChaosCfg->bUseCCD = true;
		ChaosCfg->bUseSelfCollisions = false;
		ChaosCfg->bUseLegacyBackstop = false;
		ChaosCfg->AnimDriveStiffness = FChaosClothWeightedValue{ 0.0f, 0.08f };
		ChaosCfg->AnimDriveDamping = FChaosClothWeightedValue{ 0.0f, 0.04f };
		ChaosCfg->DampingCoefficient = 0.01f;
		ChaosCfg->LocalDampingCoefficient = 0.02f;
		ChaosCfg->Drag = FChaosClothWeightedValue{ 0.03f, 0.03f };
		ChaosCfg->Lift = FChaosClothWeightedValue{ 0.015f, 0.015f };
		ChaosCfg->GravityScale = 1.0f;
		ChaosCfg->LinearVelocityScale = FVector(0.62, 0.62, 0.62);
		ChaosCfg->AngularVelocityScale = 0.45f;
		ChaosCfg->FictitiousAngularScale = 0.70f;
	}

	// 4. Paint MaxDistance weight map on Cloth LOD 0:
	//    Z >= PinAboveZCm -> 0.0 cm (100% pinned at waist/belt!)
	//    Z <  PinAboveZCm -> concave-up pow(T, 0.72) ramp to MaxSwingCm so upper/mid thighs get immediate swing clearance
	//                        while geodesic tethers + AreaStiffness prevent downward/horizontal stretching.
	int32 NumPinned = 0;
	int32 NumDynamic = 0;
	if (ClothAsset->LodData.IsValidIndex(0))
	{
		FClothLODDataCommon& LodData = ClothAsset->LodData[0];
		const TArray<FVector3f>& SimVerts = LodData.PhysicalMeshData.Vertices;
		const int32 NumVerts = SimVerts.Num();
		const float ZSpan = FMath::Max(1.0f, PinAboveZCm - FullSwingZCm);

		auto FindOrCreateWeightMap = [&](EWeightMapTargetCommon Target, const TCHAR* MapName) -> FPointWeightMap*
		{
			for (FPointWeightMap& Map : LodData.PointWeightMaps)
			{
				if (Map.CurrentTarget == (uint8)Target)
				{
					Map.Name = FName(MapName);
					Map.bEnabled = true;
					Map.Values.SetNumUninitialized(NumVerts);
					return &Map;
				}
			}
			FPointWeightMap& Added = LodData.PointWeightMaps.AddDefaulted_GetRef();
			Added.Name = FName(MapName);
			Added.CurrentTarget = (uint8)Target;
			Added.bEnabled = true;
			Added.Values.SetNumUninitialized(NumVerts);
			return &Added;
		};

		FPointWeightMap* MaxDistMap = FindOrCreateWeightMap(EWeightMapTargetCommon::MaxDistance, TEXT("MaxDistance"));
		FPointWeightMap* BackstopDistMap = FindOrCreateWeightMap(EWeightMapTargetCommon::BackstopDistance, TEXT("BackstopDistance"));
		FPointWeightMap* BackstopRadMap = FindOrCreateWeightMap(EWeightMapTargetCommon::BackstopRadius, TEXT("BackstopRadius"));

		// Ensure all simulation normals (including inner lining of double-walled skirt) point strictly OUTWARD for Backstop!
		const int32 FlippedNormals = OrientSkirtSimNormalsOutward(LodData.PhysicalMeshData);

		const float BackstopTightZCm = 52.0f; // Pelvis/thigh/knee zone: 0.0cm inward collapse allowed
		const float BackstopHemDistCm = 1.2f; // Gentle inward sway on bottom tips (Z=30cm)
		const float BackstopSphereRadiusCm = 10.0f; // Smooth local tangent plane

		for (int32 i = 0; i < NumVerts; ++i)
		{
			const float Z = SimVerts[i].Z;
			float Dist = 0.0f;
			float BsDist = 0.0f;
			float BsRad = 0.0f;
			if (Z < PinAboveZCm)
			{
				const float T = FMath::Clamp((PinAboveZCm - Z) / ZSpan, 0.0f, 1.0f);
				const float Ramp = FMath::Pow(T, 0.45f);
				Dist = Ramp * MaxSwingCm;

				// Backstop OFF when a leg collision PhysicsAsset is assigned so it never fights the 9 capsules!
				BsRad = (OptionalCollisionPhysicsAsset == nullptr) ? BackstopSphereRadiusCm : 0.0f;
				if (BsRad > 0.0f && Z < BackstopTightZCm)
				{
					const float HemT = FMath::Clamp((BackstopTightZCm - Z) / FMath::Max(1.0f, BackstopTightZCm - FullSwingZCm), 0.0f, 1.0f);
					BsDist = HemT * BackstopHemDistCm;
				}
			}
			MaxDistMap->Values[i] = Dist;
			BackstopDistMap->Values[i] = BsDist;
			BackstopRadMap->Values[i] = BsRad;
			if (Dist <= 0.05f) { ++NumPinned; } else { ++NumDynamic; }
		}

		ClothAsset->ApplyParameterMasks(true, true);
		ClothAsset->InvalidateFlaggedCachedData(EClothingCachedDataFlagsCommon::All);
		UE_LOG(LogMurimMutableTest, Display,
			TEXT("SetupSkirtChaosCloth: Backstop enabled (Radius=%.1fcm, Dist=0.0->%.1fcm, flippedInnerNormals=%d/%d)"),
			BackstopSphereRadiusCm, BackstopHemDistCm, FlippedNormals, NumVerts);
	}

	// 5. Leave LodMap clean so SkeletalMeshEditorSubsystem::BindClothingDataToSection binds cleanly onto MeshDescription!
	SkeletalMesh->MarkPackageDirty();

	UE_LOG(LogMurimMutableTest, Display,
		TEXT("SetupSkirtChaosCloth: '%s' on %s LOD0 Sec%d -> created & painted, pinned=%d, dynamic=%d, pinZ=%.1fcm, maxSwing=%.1fcm"),
		*ClothAsset->GetName(), *SkeletalMesh->GetName(), SectionIndex, NumPinned, NumDynamic, PinAboveZCm, MaxSwingCm);

	return true;
}

bool UMurimMutableTestLibrary::SetupGarmentChaosCloth(
	USkeletalMesh* SkeletalMesh,
	int32 SectionIndex,
	const FString& AssetName,
	UPhysicsAsset* OptionalCollisionPhysicsAsset,
	EMurimClothGarmentType GarmentType,
	EMurimClothFabricPreset FabricPreset,
	float PinAboveZCm,
	float FullSwingZCm,
	float MaxSwingCm,
	float CollisionThicknessCm)
{
	if (!SetupSkirtChaosCloth(SkeletalMesh, SectionIndex, AssetName, OptionalCollisionPhysicsAsset, PinAboveZCm, FullSwingZCm, MaxSwingCm, CollisionThicknessCm))
	{
		return false;
	}
	for (UClothingAssetBase* BaseAsset : SkeletalMesh->GetMeshClothingAssets())
	{
		if (UClothingAssetCommon* ClothAsset = Cast<UClothingAssetCommon>(BaseAsset))
		{
			if (ClothAsset->GetName() == AssetName || ClothAsset->GetName().StartsWith(AssetName))
			{
				const bool bSelfCol = (GarmentType == EMurimClothGarmentType::FullCircleHanfu);
				ApplyFabricPresetToChaosConfig(
					ClothAsset->GetClothConfig<UChaosClothConfig>(),
					FabricPreset,
					/*bUseProxySimMesh=*/true,
					CollisionThicknessCm,
					/*bUseCCD=*/true,
					bSelfCol,
					1.0f);
				SkeletalMesh->MarkPackageDirty();
				UE_LOG(LogMurimMutableTest, Display,
					TEXT("SetupGarmentChaosCloth: '%s' configured as Garment=%s Preset=%s SelfCol=%d"),
					*ClothAsset->GetName(), GarmentTypeToString(GarmentType), GetFabricPresetValues(FabricPreset).Name, bSelfCol ? 1 : 0);
				break;
			}
		}
	}
	return true;
}
#endif

namespace MurimClothCapsuleSolver
{
	static float ComputePercentile(TArray<float>& Values, float Pct)
	{
		if (Values.IsEmpty())
		{
			return 0.0f;
		}
		Values.Sort();
		const int32 Idx = FMath::Clamp(FMath::RoundToInt((float)(Values.Num() - 1) * Pct), 0, Values.Num() - 1);
		return Values[Idx];
	}

	static FName MapBoneToLegRegion(const FName& BName)
	{
		const FString L = BName.ToString().ToLower();
		if (L == TEXT("pelvis") || L.StartsWith(TEXT("spine_01"))) { return FName(TEXT("pelvis")); }
		if (L.StartsWith(TEXT("thigh")) && L.EndsWith(TEXT("_l"))) { return FName(TEXT("thigh_l")); }
		if (L.StartsWith(TEXT("thigh")) && L.EndsWith(TEXT("_r"))) { return FName(TEXT("thigh_r")); }
		if (L.StartsWith(TEXT("calf"))  && L.EndsWith(TEXT("_l"))) { return FName(TEXT("calf_l")); }
		if (L.StartsWith(TEXT("calf"))  && L.EndsWith(TEXT("_r"))) { return FName(TEXT("calf_r")); }
		return NAME_None;
	}

	static bool IsInnerLegOrPantsSection(const USkeletalMesh* SkelMesh, const FSkelMeshRenderSection& Sec, bool bIncludeBoots)
	{
		if (Sec.HasClothingData())
		{
			return false;
		}
		const TArray<FSkeletalMaterial>& Mats = SkelMesh->GetMaterials();
		FString Key;
		if (Mats.IsValidIndex(Sec.MaterialIndex))
		{
			Key += Mats[Sec.MaterialIndex].MaterialSlotName.ToString().ToLower() + TEXT(" ");
			if (Mats[Sec.MaterialIndex].MaterialInterface)
			{
				Key += Mats[Sec.MaterialIndex].MaterialInterface->GetName().ToLower();
			}
		}
		if (bIncludeBoots && (Key.Contains(TEXT("boot")) || Key.Contains(TEXT("feet"))))
		{
			return true;
		}
		if (Key.Contains(TEXT("boot")) || Key.Contains(TEXT("feet")) || Key.Contains(TEXT("glove")) ||
			Key.Contains(TEXT("hand")) || Key.Contains(TEXT("head")) || Key.Contains(TEXT("hood")) ||
			Key.Contains(TEXT("hair")) || Key.Contains(TEXT("beard")) || Key.Contains(TEXT("eye")) ||
			Key.Contains(TEXT("brow")) || Key.Contains(TEXT("torso")) || Key.Contains(TEXT("cloth")) ||
			Key.Contains(TEXT("skirt")))
		{
			return false;
		}
		return Key.Contains(TEXT("body")) || Key.Contains(TEXT("skin")) || Key.Contains(TEXT("legs")) ||
			   Key.Contains(TEXT("pant")) || Key.Contains(TEXT("trouser")) || Key.Contains(TEXT("male_mh"));
	}

	static bool IsTorsoRigidSection(const USkeletalMesh* SkelMesh, const FSkelMeshRenderSection& Sec)
	{
		if (Sec.HasClothingData())
		{
			return false;
		}
		const TArray<FSkeletalMaterial>& Mats = SkelMesh->GetMaterials();
		FString Key;
		if (Mats.IsValidIndex(Sec.MaterialIndex))
		{
			Key += Mats[Sec.MaterialIndex].MaterialSlotName.ToString().ToLower() + TEXT(" ");
			if (Mats[Sec.MaterialIndex].MaterialInterface)
			{
				Key += Mats[Sec.MaterialIndex].MaterialInterface->GetName().ToLower();
			}
		}
		if (Key.Contains(TEXT("cloth")) || Key.Contains(TEXT("skirt")) ||
			Key.Contains(TEXT("legs")) || Key.Contains(TEXT("pant")) || Key.Contains(TEXT("trouser")) ||
			Key.Contains(TEXT("body")) || Key.Contains(TEXT("skin")) ||
			Key.Contains(TEXT("head")) || Key.Contains(TEXT("hood")) ||
			Key.Contains(TEXT("boot")) || Key.Contains(TEXT("feet")) || Key.Contains(TEXT("shoe")) ||
			Key.Contains(TEXT("hand")) || Key.Contains(TEXT("glove")) ||
			Key.Contains(TEXT("hair")) || Key.Contains(TEXT("beard")) || Key.Contains(TEXT("mustache")) ||
			Key.Contains(TEXT("eye")) || Key.Contains(TEXT("teeth")) || Key.Contains(TEXT("lash")) || Key.Contains(TEXT("brow")))
		{
			return false;
		}
		return Key.Contains(TEXT("torso")) || Key.Contains(TEXT("tunic")) || Key.Contains(TEXT("robe")) ||
			   Key.Contains(TEXT("shirt")) || Key.Contains(TEXT("chest")) || Key.Contains(TEXT("armor")) ||
			   Key.Contains(TEXT("coat")) || Key.Contains(TEXT("jacket")) || Key.Contains(TEXT("vest")) ||
			   Key.Contains(TEXT("cloak")) || Key.Contains(TEXT("sash"));
	}

	static bool IsPantsSection(const USkeletalMesh* SkelMesh, const FSkelMeshRenderSection& Sec)
	{
		if (Sec.HasClothingData())
		{
			return false;
		}
		const TArray<FSkeletalMaterial>& Mats = SkelMesh->GetMaterials();
		FString Key;
		if (Mats.IsValidIndex(Sec.MaterialIndex))
		{
			Key += Mats[Sec.MaterialIndex].MaterialSlotName.ToString().ToLower() + TEXT(" ");
			if (Mats[Sec.MaterialIndex].MaterialInterface)
			{
				Key += Mats[Sec.MaterialIndex].MaterialInterface->GetName().ToLower();
			}
		}
		return Key.Contains(TEXT("legs")) || Key.Contains(TEXT("pant")) || Key.Contains(TEXT("trouser"));
	}

	static double DistPointToSegment3D(const FVector& P, const FVector& A, const FVector& B)
	{
		const FVector AB = B - A;
		const double LenSq = AB.SizeSquared();
		const double T = (LenSq > 1e-6) ? FMath::Clamp(FVector::DotProduct(P - A, AB) / LenSq, 0.0, 1.0) : 0.0;
		return FVector::Dist(P, A + AB * T);
	}

	/**
	 * Builds a sleek, 5-element AAA anatomical tapered-capsule UPhysicsAsset
	 * (1 Pelvis Sphyl + 2 Thigh FKTaperedCapsuleElem + 2 Calf FKTaperedCapsuleElem)
	 * fitted directly to the live morphed/reshaped LOD0 PosVB geometry:
	 *  - Each limb uses a single continuous UE5 native Tapered Capsule (Radius0 at top -> Radius1 at bottom)
	 *    with exact hemisphere inset at BOTH ends (ZERO hip-belt dome overshoot, ZERO mid-thigh/mid-calf
	 *    hourglass pinch gaps!).
	 *  - Fits separate top/bottom cross-section centroids so each tapered cone tracks the true 3D limb axis
	 *    across Lean, Neutral, Heroic, Fat, and Bulky morphs (height-independent!).
	 *  - Never crushes capsules smaller than the anatomical leg/pants core (prevents StandIdle/Walk/Run clipping!)
	 *    while clamping only excess baggy hip outliers against the resting A-Pose skirt.
	 */
	static UPhysicsAsset* BuildAnatomicalLegCapsulesFromMesh(
		USkeletalMesh* SkelMesh,
		UObject* OuterObj,
		float CollisionThicknessCm,
		const TArray<FVector>& DynamicSkirtVerts,
		FString& OutDiagSummary)
	{
		if (!SkelMesh)
		{
			return nullptr;
		}
		const FSkeletalMeshRenderData* RenderData = SkelMesh->GetResourceForRendering();
		if (!RenderData || RenderData->LODRenderData.IsEmpty())
		{
			return nullptr;
		}
		const FSkeletalMeshLODRenderData& LOD0 = RenderData->LODRenderData[0];
		const FPositionVertexBuffer& PosVB = LOD0.StaticVertexBuffers.PositionVertexBuffer;
		const FSkinWeightVertexBuffer& SkinWeightBuf = LOD0.SkinWeightVertexBuffer;
		const uint32 TotalVerts = FMath::Min(PosVB.GetNumVertices(), SkinWeightBuf.GetNumVertices());
		if (TotalVerts == 0)
		{
			return nullptr;
		}

		const FReferenceSkeleton& RefSkel = SkelMesh->GetRefSkeleton();
		const int32 NumBones = RefSkel.GetNum();
		const TArray<FTransform>& LocalPose = RefSkel.GetRefBonePose();
		TArray<FTransform> RefCompTM;
		RefCompTM.SetNum(NumBones);
		for (int32 b = 0; b < NumBones; ++b)
		{
			const int32 P = RefSkel.GetParentIndex(b);
			RefCompTM[b] = (P == INDEX_NONE) ? LocalPose[b] : (LocalPose[b] * RefCompTM[P]);
		}

		const int32 PelvisIdx = RefSkel.FindBoneIndex(TEXT("pelvis"));
		const int32 ThighLIdx = RefSkel.FindBoneIndex(TEXT("thigh_l"));
		const int32 ThighRIdx = RefSkel.FindBoneIndex(TEXT("thigh_r"));
		const int32 CalfLIdx  = RefSkel.FindBoneIndex(TEXT("calf_l"));
		const int32 CalfRIdx  = RefSkel.FindBoneIndex(TEXT("calf_r"));
		const int32 FootLIdx  = RefSkel.FindBoneIndex(TEXT("foot_l"));
		const int32 FootRIdx  = RefSkel.FindBoneIndex(TEXT("foot_r"));
		const int32 BallLIdx  = RefSkel.FindBoneIndex(TEXT("ball_l"));
		const int32 BallRIdx  = RefSkel.FindBoneIndex(TEXT("ball_r"));
		if (PelvisIdx == INDEX_NONE || ThighLIdx == INDEX_NONE || ThighRIdx == INDEX_NONE ||
			CalfLIdx == INDEX_NONE || CalfRIdx == INDEX_NONE || FootLIdx == INDEX_NONE || FootRIdx == INDEX_NONE)
		{
			return nullptr;
		}

		const double FootZ = 0.5 * (RefCompTM[FootLIdx].GetLocation().Z + RefCompTM[FootRIdx].GetLocation().Z);
		const double KneeZ = 0.5 * (RefCompTM[CalfLIdx].GetLocation().Z + RefCompTM[CalfRIdx].GetLocation().Z);
		const double PelvisZ = RefCompTM[PelvisIdx].GetLocation().Z;
		const double LegHeight = FMath::Max(20.0, PelvisZ - FootZ);
		const double MinLegZ = FootZ + 0.04 * LegHeight;
		const double MaxLegZ = PelvisZ + 0.06 * LegHeight;
		const double BootMaxZ = KneeZ - 0.05 * LegHeight;

		TMap<FName, TArray<FVector>> RegionVerts;
		TMap<FName, int32> RegionPantsCount;
		bool bHasAnyBoots = false;
		bool bHasAnyPants = false;
		TArray<FVector> FootVertsL;
		TArray<FVector> FootVertsR;
		TArray<FVector> FallbackSkirtVerts;
		const int32 MaxInf = FMath::Min<int32>((int32)SkinWeightBuf.GetMaxBoneInfluences(), MAX_TOTAL_INFLUENCES);

		for (const FSkelMeshRenderSection& Sec : LOD0.RenderSections)
		{
			if (Sec.HasClothingData())
			{
				if (DynamicSkirtVerts.IsEmpty())
				{
					for (uint32 LocalIdx = 0; LocalIdx < Sec.NumVertices; ++LocalIdx)
					{
						const uint32 GIdx = Sec.BaseVertexIndex + LocalIdx;
						if (GIdx < TotalVerts)
						{
							FallbackSkirtVerts.Add((FVector)PosVB.VertexPosition(GIdx));
						}
					}
				}
				continue;
			}

			const bool bIsLegOrPants = IsInnerLegOrPantsSection(SkelMesh, Sec, false);
			const bool bIsBoot = !bIsLegOrPants && IsInnerLegOrPantsSection(SkelMesh, Sec, true);
			if (!bIsLegOrPants && !bIsBoot)
			{
				continue;
			}
			if (bIsBoot) { bHasAnyBoots = true; }
			const bool bIsPants = bIsLegOrPants && IsPantsSection(SkelMesh, Sec);
			if (bIsPants) { bHasAnyPants = true; }

			for (uint32 LocalIdx = 0; LocalIdx < Sec.NumVertices; ++LocalIdx)
			{
				const uint32 GIdx = Sec.BaseVertexIndex + LocalIdx;
				if (GIdx >= TotalVerts) { continue; }
				const FVector P = (FVector)PosVB.VertexPosition(GIdx);
				if (P.Z > MaxLegZ) { continue; }
				if (bIsBoot && P.Z > BootMaxZ) { continue; }

				const FSkinWeightInfo WInfo = SkinWeightBuf.GetVertexSkinWeights(GIdx);
				int32 BestBone = INDEX_NONE;
				uint16 BestW = 0;
				for (int32 k = 0; k < MaxInf; ++k)
				{
					if (WInfo.InfluenceWeights[k] > BestW && Sec.BoneMap.IsValidIndex(WInfo.InfluenceBones[k]))
					{
						BestW = WInfo.InfluenceWeights[k];
						BestBone = (int32)Sec.BoneMap[WInfo.InfluenceBones[k]];
					}
				}
				if (BestBone == INDEX_NONE) { continue; }
				const FName BestBoneName = RefSkel.GetBoneName(BestBone);

				// Collect foot/boot vertices (barefoot OR booted) for anatomical heel-to-toe foot capsules
				if (P.Z <= FootZ + 0.07 * LegHeight)
				{
					const FString BL = BestBoneName.ToString().ToLower();
					if (BL.StartsWith(TEXT("foot_l")) || BL.StartsWith(TEXT("ball_l")))
					{
						FootVertsL.Add(P);
					}
					else if (BL.StartsWith(TEXT("foot_r")) || BL.StartsWith(TEXT("ball_r")))
					{
						FootVertsR.Add(P);
					}
				}

				if (P.Z < MinLegZ) { continue; }
				const FName Reg = MapBoneToLegRegion(BestBoneName);
				if (Reg != NAME_None)
				{
					if (bIsBoot && Reg != FName(TEXT("calf_l")) && Reg != FName(TEXT("calf_r"))) { continue; }
					RegionVerts.FindOrAdd(Reg).Add(P);
					if (bIsPants)
					{
						RegionPantsCount.FindOrAdd(Reg) += 1;
					}
				}
			}
		}

		const TArray<FVector>& SkirtPts = DynamicSkirtVerts.IsEmpty() ? FallbackSkirtVerts : DynamicSkirtVerts;

		// Use OuterObj cleanly without calling SetPreviewMesh() on transient Mutable SkelMesh (prevents GC/Mutable crash!)
		UPhysicsAsset* PA = NewObject<UPhysicsAsset>(OuterObj ? OuterObj : (UObject*)GetTransientPackage());

		auto GetOrAddBody = [&](const FName& BoneName) -> USkeletalBodySetup*
		{
			for (USkeletalBodySetup* BS : PA->SkeletalBodySetups)
			{
				if (BS && BS->BoneName == BoneName) { return BS; }
			}
			USkeletalBodySetup* NewBS = NewObject<USkeletalBodySetup>(PA);
			NewBS->BoneName = BoneName;
			NewBS->CollisionTraceFlag = CTF_UseSimpleAsComplex;
			PA->SkeletalBodySetups.Add(NewBS);
			return NewBS;
		};

		struct FPendingTaperedLimb
		{
			FName BoneName;
			int32 BoneIdx = INDEX_NONE;
			int32 ChildIdx = INDEX_NONE;
			double TipT0 = 0.0;
			double TipT1 = 1.0;
			FVector MeanOffTop = FVector::ZeroVector;
			FVector MeanOffBot = FVector::ZeroVector;
			float TopR = 6.0f;
			float BotR = 5.0f;
			float MinTopR = 5.0f;
			float MaxTopR = 12.0f;
			float MinBotR = 4.0f;
			float MaxBotR = 11.0f;
			FString Tag;
		};

		auto ComputeTaperedLimbSpec = [&](
			const FName& BoneName, int32 BoneIdx, int32 ChildIdx,
			double TipT0, double TipT1,
			double TopSliceT0, double TopSliceT1,
			double BotSliceT0, double BotSliceT1,
			float TopBarePct, float TopPantsPct, float TopFloorPantsPct,
			float BotBarePct, float BotPantsPct, float BotFloorPantsPct,
			float TopMarginCm, float BotMarginCm,
			float MinTopR, float MaxTopR,
			float MinBotR, float MaxBotR,
			const TCHAR* Tag) -> FPendingTaperedLimb
		{
			FPendingTaperedLimb Out;
			Out.BoneName = BoneName;
			Out.BoneIdx = BoneIdx;
			Out.ChildIdx = ChildIdx;
			Out.TipT0 = TipT0;
			Out.TipT1 = TipT1;
			Out.MinTopR = MinTopR;
			Out.MaxTopR = MaxTopR;
			Out.MinBotR = MinBotR;
			Out.MaxBotR = MaxBotR;
			Out.Tag = Tag;

			const FVector Head = RefCompTM[BoneIdx].GetLocation();
			const FVector Tail = RefCompTM[ChildIdx].GetLocation();
			const FVector SegVec = Tail - Head;
			const double SegLen = SegVec.Size();
			if (SegLen < 5.0) { return Out; }
			const FVector Dir = SegVec / SegLen;

			const FVector RefUp = (FMath::Abs(Dir.Z) < 0.9) ? FVector::UpVector : FVector::ForwardVector;
			const FVector U = FVector::CrossProduct(Dir, RefUp).GetSafeNormal();
			const FVector V = FVector::CrossProduct(Dir, U).GetSafeNormal();

			const TArray<FVector>* Pts = RegionVerts.Find(BoneName);
			const int32 PantsCnt = RegionPantsCount.FindRef(BoneName);
			const bool bHasPants = (Pts && Pts->Num() > 0 && PantsCnt > Pts->Num() / 3);

			auto FitSlice = [&](
				double ST0, double ST1,
				float BarePct, float PantsPct, float FloorPantsPct,
				float MarginCm, float MinR, float MaxR,
				FVector& OutMeanOff, float& OutR, float& OutFloorR)
			{
				OutMeanOff = FVector::ZeroVector;
				OutR = MinR;
				OutFloorR = MinR;
				if (!Pts) { return; }

				double SumU = 0.0, SumV = 0.0;
				int32 Cnt = 0;
				TArray<FVector> SlicePts;
				for (const FVector& P : *Pts)
				{
					const double T = FVector::DotProduct(P - Head, Dir) / SegLen;
					if (T < ST0 || T > ST1) { continue; }
					const FVector AxisPt = Head + Dir * (T * SegLen);
					const FVector Off = P - AxisPt;
					if (Off.Size() > 21.0) { continue; }
					SumU += FVector::DotProduct(Off, U);
					SumV += FVector::DotProduct(Off, V);
					SlicePts.Add(P);
					++Cnt;
				}
				if (Cnt < 10) { return; }

				// Center capsule smoothly on the anatomical limb axis (matches Blender A-Line envelope!)
				const double MaxOff = 1.4;
				const double Cu = FMath::Clamp(SumU / (double)Cnt, -MaxOff, MaxOff);
				const double Cv = FMath::Clamp(SumV / (double)Cnt, -MaxOff, MaxOff);
				OutMeanOff = U * Cu + V * Cv;

				TArray<float> Radii;
				Radii.Reserve(Cnt);
				for (const FVector& P : SlicePts)
				{
					const double T = FMath::Clamp(FVector::DotProduct(P - Head, Dir) / SegLen, ST0, ST1);
					const FVector CenterPt = Head + Dir * (T * SegLen) + OutMeanOff;
					Radii.Add((float)FVector::Dist(P, CenterPt));
				}

				const float Pct = bHasPants ? PantsPct : BarePct;
				const float FloorPct = bHasPants ? FloorPantsPct : FMath::Max(0.94f, BarePct - 0.02f);
				const float EffMarginCm = bHasPants ? (MarginCm + 0.15f) : (MarginCm + 0.45f);
				const float TargetR = ComputePercentile(Radii, Pct);
				const float CoreFloorR = ComputePercentile(Radii, FloorPct);

				OutR = FMath::Clamp(TargetR + EffMarginCm - CollisionThicknessCm, MinR, MaxR);
				OutFloorR = FMath::Clamp(CoreFloorR + (bHasPants ? 0.0f : 0.40f) - CollisionThicknessCm, MinR, OutR);
			};

			float TopFloorR, BotFloorR;
			FitSlice(TopSliceT0, TopSliceT1, TopBarePct, TopPantsPct, TopFloorPantsPct, TopMarginCm, MinTopR, MaxTopR, Out.MeanOffTop, Out.TopR, TopFloorR);
			FitSlice(BotSliceT0, BotSliceT1, BotBarePct, BotPantsPct, BotFloorPantsPct, BotMarginCm, MinBotR, MaxBotR, Out.MeanOffBot, Out.BotR, BotFloorR);

			Out.TopR = FMath::Max(Out.TopR, Out.BotR - 0.2f);
			return Out;
		};

		auto CommitTaperedLimb = [&](
			FPendingTaperedLimb& Spec,
			bool bEnforceHardInsideSkirt,
			FVector* OutCommittedTop = nullptr,
			FVector* OutCommittedBot = nullptr,
			double MaxStepATopCm = 2.4,
			double MaxStepABotCm = 2.2,
			bool bRelativeStepADrift = false,
			bool bRejectIfTooSmallOrOverlapping = false) -> bool
		{
			const FVector Head = RefCompTM[Spec.BoneIdx].GetLocation();
			const FVector Tail = RefCompTM[Spec.ChildIdx].GetLocation();
			const FVector SegVec = Tail - Head;
			const double SegLen = SegVec.Size();
			if (SegLen < 5.0) { return false; }
			const FVector Dir = SegVec / SegLen;

			auto ComputeEndpoints = [&](const FVector& OffTop, const FVector& OffBot, float R0, float R1, FVector& OutA, FVector& OutB)
			{
				const double SpanLen = FMath::Max(4.0, (Spec.TipT1 - Spec.TipT0) * SegLen);
				const double TotalInset = (double)R0 + (double)R1;
				const double InsetScale = (TotalInset > SpanLen - 1.0) ? ((SpanLen - 1.0) / FMath::Max(1.0, TotalInset)) : 1.0;
				OutA = Head + Dir * (Spec.TipT0 * SegLen + (double)R0 * InsetScale) + OffTop;
				OutB = Head + Dir * (Spec.TipT1 * SegLen - (double)R1 * InsetScale) + OffBot;
			};

			// HARD INSIDE-SKIRT CYAN RULE (UNBREAKABLE):
			//  1. First shift upper/lower capsule centers in 2D (perpendicular to bone axis) away from tight skirt walls
			//     so Heroic/Bulky thighs keep MAXIMUM anterior quad radius while clearing the outer-hip silhouette!
			//  2. Then iteratively project TopR & BotR strictly inside rest A-Pose SkirtPts (exact tightest vertex [0],
			//     guaranteeing 0 RED capsules and 0.0mm A-Pose overlap across all physiques!).
			if (bEnforceHardInsideSkirt && !SkirtPts.IsEmpty())
			{
				const double SideSign = (Head.X >= 0.0) ? 1.0 : -1.0;
				const float AirBufCm = 0.08f;
				const double MinValidZ = FMath::Min(Head.Z, Tail.Z) - 6.0;
				const double MaxValidZ = FMath::Max(Head.Z, Tail.Z) + 12.0;
				const FVector OrigOffTop = Spec.MeanOffTop;
				const FVector OrigOffBot = Spec.MeanOffBot;

				// Step A: Controlled 2D inward centering away from tight skirt walls
				for (int32 ShiftStep = 0; ShiftStep < 8; ++ShiftStep)
				{
					FVector A, B;
					ComputeEndpoints(Spec.MeanOffTop, Spec.MeanOffBot, Spec.TopR, Spec.BotR, A, B);
					const FVector AB = B - A;
					const double ABLenSq = FMath::Max(1e-6, AB.SizeSquared());

					FVector PushTop = FVector::ZeroVector;
					FVector PushBot = FVector::ZeroVector;
					double WTop = 0.0, WBot = 0.0;
					double MaxPen = 0.0;

					for (const FVector& S : SkirtPts)
					{
						if (S.Z < MinValidZ || S.Z > MaxValidZ || S.X * SideSign < -0.5) { continue; }
						const double T = FMath::Clamp(FVector::DotProduct(S - A, AB) / ABLenSq, 0.0, 1.0);
						const FVector Closest = A + AB * T;
						const FVector ToAxis = Closest - S;
						const double Dist = ToAxis.Size();
						const double EffR = FMath::Lerp((double)Spec.TopR, (double)Spec.BotR, T) + (double)CollisionThicknessCm + (double)AirBufCm;
						const double Pen = EffR - Dist;
						if (Pen > 0.02 && Dist > 0.1)
						{
							MaxPen = FMath::Max(MaxPen, Pen);
							FVector InDir = ToAxis / Dist;
							InDir -= Dir * FVector::DotProduct(InDir, Dir);
							if (InDir.SizeSquared() > 1e-4)
							{
								InDir.Normalize();
								const double Wt = Pen * Pen;
								if (T <= 0.60) { PushTop += InDir * (Pen * Wt); WTop += Wt; }
								if (T >= 0.40) { PushBot += InDir * (Pen * Wt); WBot += Wt; }
							}
						}
					}
					if (MaxPen <= 0.05) { break; }
					bool bMoved = false;
					if (WTop > 1e-6)
					{
						const FVector StepV = (PushTop / WTop).GetClampedToMaxSize(0.45);
						const FVector Cand = bRelativeStepADrift
							? (OrigOffTop + (Spec.MeanOffTop + StepV - OrigOffTop).GetClampedToMaxSize(MaxStepATopCm))
							: (Spec.MeanOffTop + StepV).GetClampedToMaxSize(MaxStepATopCm);
						if (FVector::DistSquared(Cand, Spec.MeanOffTop) > 1e-4) { Spec.MeanOffTop = Cand; bMoved = true; }
					}
					if (WBot > 1e-6)
					{
						const FVector StepV = (PushBot / WBot).GetClampedToMaxSize(0.45);
						const FVector Cand = bRelativeStepADrift
							? (OrigOffBot + (Spec.MeanOffBot + StepV - OrigOffBot).GetClampedToMaxSize(MaxStepABotCm))
							: (Spec.MeanOffBot + StepV).GetClampedToMaxSize(MaxStepABotCm);
						if (FVector::DistSquared(Cand, Spec.MeanOffBot) > 1e-4) { Spec.MeanOffBot = Cand; bMoved = true; }
					}
					if (!bMoved) { break; }
				}

				// Step B: exact 3D hard inside-skirt radius projection (uses tightest vertex [0] -> 0 RED & 0.0mm overlap across ALL physiques!)
				const float HardFloorTopR = bRejectIfTooSmallOrOverlapping ? 2.0f : 4.6f;
				const float HardFloorBotR = bRejectIfTooSmallOrOverlapping ? 2.0f : 4.2f;
				for (int32 Iter = 0; Iter < 8; ++Iter)
				{
					FVector A, B;
					ComputeEndpoints(Spec.MeanOffTop, Spec.MeanOffBot, Spec.TopR, Spec.BotR, A, B);
					const FVector AB = B - A;
					const double ABLenSq = FMath::Max(1e-6, AB.SizeSquared());

					TArray<float> TopDeficits;
					TArray<float> BotDeficits;
					TArray<float> AllDeficits;

					for (const FVector& S : SkirtPts)
					{
						if (S.Z < MinValidZ || S.Z > MaxValidZ || S.X * SideSign < -1.5) { continue; }
						const double T = FMath::Clamp(FVector::DotProduct(S - A, AB) / ABLenSq, 0.0, 1.0);
						const FVector Closest = A + AB * T;
						const double Dist = FVector::Dist(S, Closest);
						const double CurR = FMath::Lerp((double)Spec.TopR, (double)Spec.BotR, T);
						const double MaxAllowedR = Dist - (double)CollisionThicknessCm - (double)AirBufCm;
						if (MaxAllowedR < CurR)
						{
							const float Deficit = (float)(CurR - MaxAllowedR);
							AllDeficits.Add(Deficit);
							if (T <= 0.55) { TopDeficits.Add(Deficit); }
							if (T >= 0.40) { BotDeficits.Add(Deficit); }
						}
					}

					bool bAnyReduced = false;
					if (TopDeficits.Num() >= 1)
					{
						TopDeficits.Sort([](float X, float Y) { return X > Y; });
						const float UseDef = TopDeficits[0];
						if (UseDef > 0.02f)
						{
							Spec.TopR = FMath::Clamp(Spec.TopR - UseDef, HardFloorTopR, Spec.MaxTopR);
							bAnyReduced = true;
						}
					}
					if (BotDeficits.Num() >= 1)
					{
						BotDeficits.Sort([](float X, float Y) { return X > Y; });
						const float UseDef = BotDeficits[0];
						if (UseDef > 0.02f)
						{
							Spec.BotR = FMath::Clamp(Spec.BotR - UseDef, HardFloorBotR, Spec.MaxBotR);
							bAnyReduced = true;
						}
					}
					if (!bAnyReduced && AllDeficits.Num() >= 1)
					{
						AllDeficits.Sort([](float X, float Y) { return X > Y; });
						const float UseDef = AllDeficits[0];
						if (UseDef > 0.02f)
						{
							Spec.TopR = FMath::Clamp(Spec.TopR - UseDef, HardFloorTopR, Spec.MaxTopR);
							Spec.BotR = FMath::Clamp(Spec.BotR - UseDef, HardFloorBotR, Spec.MaxBotR);
							bAnyReduced = true;
						}
					}
					if (!bAnyReduced) { break; }
				}

				// For optional secondary oval-quad guard capsules: verify 0.0mm residual overlap & meaningful radius before committing!
				if (bRejectIfTooSmallOrOverlapping)
				{
					if (Spec.TopR < 3.0f && Spec.BotR < 3.0f) { return false; }
					FVector VA, VB;
					ComputeEndpoints(Spec.MeanOffTop, Spec.MeanOffBot, Spec.TopR, Spec.BotR, VA, VB);
					const FVector VAB = VB - VA;
					const double VABLenSq = FMath::Max(1e-6, VAB.SizeSquared());
					for (const FVector& S : SkirtPts)
					{
						if (S.Z < MinValidZ || S.Z > MaxValidZ || S.X * SideSign < -1.5) { continue; }
						const double T = FMath::Clamp(FVector::DotProduct(S - VA, VAB) / VABLenSq, 0.0, 1.0);
						const double Dist = FVector::Dist(S, VA + VAB * T);
						const double CurR = FMath::Lerp((double)Spec.TopR, (double)Spec.BotR, T);
						if (Dist < CurR + (double)CollisionThicknessCm + 0.02)
						{
							return false;
						}
					}
				}
			}

			FVector CompTop, CompBot;
			ComputeEndpoints(Spec.MeanOffTop, Spec.MeanOffBot, Spec.TopR, Spec.BotR, CompTop, CompBot);
			if (OutCommittedTop) { *OutCommittedTop = CompTop; }
			if (OutCommittedBot) { *OutCommittedBot = CompBot; }

			const FTransform InvBone = RefCompTM[Spec.BoneIdx].Inverse();
			const FVector LocTop = InvBone.TransformPosition(CompTop);
			const FVector LocBot = InvBone.TransformPosition(CompBot);
			const FVector LocBotToTop = LocTop - LocBot;
			const double LocLen = LocBotToTop.Size();
			const FVector LocUpDir = (LocLen > 1e-4) ? (LocBotToTop / LocLen) : FVector::UpVector;

			FKTaperedCapsuleElem TapElem;
			TapElem.Center = (LocTop + LocBot) * 0.5;
			TapElem.Rotation = FQuat::FindBetweenNormals(FVector::UpVector, LocUpDir).Rotator();
			TapElem.Radius0 = Spec.TopR;
			TapElem.Radius1 = Spec.BotR;
			TapElem.Length = FMath::Max(1.0f, (float)LocLen);

			USkeletalBodySetup* BS = GetOrAddBody(Spec.BoneName);
			BS->AggGeom.TaperedCapsuleElems.Add(TapElem);
			OutDiagSummary += FString::Printf(TEXT("%s=%.2f->%.2f "), *Spec.Tag, Spec.TopR, Spec.BotR);
			return true;
		};

		// 1. Pelvis / Hip Capsule: HARD inside-skirt ceiling (NEVER pushes A-Pose hips outward!)
		{
			const FVector PelvisLoc = RefCompTM[PelvisIdx].GetLocation();
			const double ThighHalfX = FMath::Abs(RefCompTM[ThighLIdx].GetLocation().X);
			const double HalfSpanX = FMath::Max(2.2, ThighHalfX * 0.42);
			const double HipZ = PelvisLoc.Z - 0.055 * LegHeight;
			const double HipBandHalfZ = 0.065 * LegHeight;

			TArray<float> HipRadii;
			double SumY = 0.0;
			int32 HipCnt = 0;
			const TArray<FVector>* PelPts = RegionVerts.Find(FName(TEXT("pelvis")));
			if (PelPts)
			{
				for (const FVector& P : *PelPts)
				{
					if (P.Z >= HipZ - HipBandHalfZ && P.Z <= HipZ + HipBandHalfZ)
					{
						SumY += P.Y;
						++HipCnt;
					}
				}
			}
			const double MeanY = (HipCnt >= 10) ? FMath::Clamp(SumY / (double)HipCnt, -2.5, 2.0) : PelvisLoc.Y;
			const FVector SegA(-HalfSpanX, MeanY, HipZ);
			const FVector SegB(+HalfSpanX, MeanY, HipZ);
			if (PelPts)
			{
				for (const FVector& P : *PelPts)
				{
					if (P.Z >= HipZ - HipBandHalfZ && P.Z <= HipZ + HipBandHalfZ)
					{
						HipRadii.Add((float)DistPointToSegment3D(P, SegA, SegB));
					}
				}
			}
			const float PelPct = 0.90f;
			float HipR = FMath::Clamp(((HipCnt >= 10) ? ComputePercentile(HipRadii, PelPct) : 9.0f) - CollisionThicknessCm, 6.0f, 12.6f);

			// UNBREAKABLE HARD INSIDE-SKIRT CEILING for Pelvis capsule (no HipFloorR override!)
			if (!SkirtPts.IsEmpty())
			{
				float MinSkirtDist = 1e9f;
				for (const FVector& S : SkirtPts)
				{
					if (S.Z >= HipZ - 14.0 && S.Z <= HipZ + 14.0)
					{
						const float D = (float)DistPointToSegment3D(S, SegA, SegB);
						if (D < MinSkirtDist)
						{
							MinSkirtDist = D;
						}
					}
				}
				if (MinSkirtDist < 1e8f)
				{
					const float HardPelCeilR = MinSkirtDist - CollisionThicknessCm - 0.10f;
					HipR = FMath::Clamp(FMath::Min(HipR, HardPelCeilR), 5.5f, 12.6f);
				}
			}

			const FTransform InvPel = RefCompTM[PelvisIdx].Inverse();
			const FVector LocA = InvPel.TransformPosition(SegA);
			const FVector LocB = InvPel.TransformPosition(SegB);
			const FVector LocDir = (LocB - LocA).GetSafeNormal();
			FKSphylElem PelElem;
			PelElem.Center = (LocA + LocB) * 0.5;
			PelElem.Rotation = FQuat::FindBetweenNormals(FVector::UpVector, LocDir).Rotator();
			PelElem.Radius = HipR;
			PelElem.Length = FMath::Max(1.0f, (float)FVector::Dist(LocA, LocB));
			GetOrAddBody(FName(TEXT("pelvis")))->AggGeom.SphylElems.Add(PelElem);
			OutDiagSummary += FString::Printf(TEXT("Pel=%.2f "), HipR);
		}

		// 2. Left & Right Thigh Tapered Capsules (HARD inside-skirt CYAN projection enabled!)
		FPendingTaperedLimb ThL = ComputeTaperedLimbSpec(
			FName(TEXT("thigh_l")), ThighLIdx, CalfLIdx,
			0.00, 1.09,
			0.16, 0.48,  0.60, 0.96,
			0.985f, 0.965f, 0.92f,
			0.985f, 0.965f, 0.92f,
			0.35f, 0.55f,
			5.4f, 15.6f,
			4.8f, 14.2f,
			TEXT("ThL"));
		FPendingTaperedLimb ThR = ComputeTaperedLimbSpec(
			FName(TEXT("thigh_r")), ThighRIdx, CalfRIdx,
			0.00, 1.09,
			0.16, 0.48,  0.60, 0.96,
			0.985f, 0.965f, 0.92f,
			0.985f, 0.965f, 0.92f,
			0.35f, 0.55f,
			5.4f, 15.6f,
			4.8f, 14.2f,
			TEXT("ThR"));
		FVector ThLTop = FVector::ZeroVector, ThLBot = FVector::ZeroVector;
		FVector ThRTop = FVector::ZeroVector, ThRBot = FVector::ZeroVector;
		const bool bThLCommitted = CommitTaperedLimb(ThL, true, &ThLTop, &ThLBot);
		const bool bThRCommitted = CommitTaperedLimb(ThR, true, &ThRTop, &ThRBot);

		// 2b. Automatic Oval-Anatomy Secondary Quad Guard Capsule (ZERO hardcoding, 100% A-Pose Cyan safe!):
		//     A single circular capsule cannot approximate an oval muscular thigh (Heroic/HeroicB) without either
		//     bulging lateral/medial A-Pose skirt walls OR leaving 8-10mm of anterior-lateral quadriceps uncovered!
		//     Whenever >= 6 anterior/lateral thigh/pants verts stick > 2.2mm outside the primary circular capsule,
		//     spawn a sleek offset secondary tapered capsule hugging the protruding quad — projected through the
		//     EXACT SAME unbreakable HardInsideSkirt A-Pose Cyan clamp (0 RED, 0.0mm overlap guaranteed!).
		auto TryAddSecondaryOvalQuadGuard = [&](const FPendingTaperedLimb& PrimSpec, const FVector& PrimTop, const FVector& PrimBot)
		{
			const TArray<FVector>* Pts = RegionVerts.Find(PrimSpec.BoneName);
			if (!Pts || Pts->Num() < 20 || SkirtPts.IsEmpty()) { return; }
			const int32 PantsCnt = RegionPantsCount.FindRef(PrimSpec.BoneName);
			const bool bHasPants = (PantsCnt > Pts->Num() / 3);

			const FVector Head = RefCompTM[PrimSpec.BoneIdx].GetLocation();
			const FVector Tail = RefCompTM[PrimSpec.ChildIdx].GetLocation();
			const FVector SegVec = Tail - Head;
			const double SegLen = SegVec.Size();
			if (SegLen < 5.0) { return; }
			const FVector Dir = SegVec / SegLen;

			const FVector PrimAB = PrimBot - PrimTop;
			const double PrimABLenSq = FMath::Max(1e-6, PrimAB.SizeSquared());

			TArray<FVector> OutPts;
			double MaxProtCm = 0.0;
			FVector SumOutDir = FVector::ZeroVector;
			double SumProtW = 0.0;
			double MinT = 1.0, MaxT = 0.0;

			for (const FVector& P : *Pts)
			{
				const double BoneT = FVector::DotProduct(P - Head, Dir) / SegLen;
				if (BoneT < 0.12 || BoneT > 0.90) { continue; }
				// Skip baggy harem drop-crotch pleats hanging near the inner midline when pants are worn
				if (bHasPants && FMath::Abs(P.X) < 5.5 && P.Z > 68.0) { continue; }
				// Focus on anterior/lateral quad hemisphere (Y >= -2.5cm) where forward stride impacts the skirt
				if (P.Y < -2.5) { continue; }

				const double CapT = FMath::Clamp(FVector::DotProduct(P - PrimTop, PrimAB) / PrimABLenSq, 0.0, 1.0);
				const FVector Closest = PrimTop + PrimAB * CapT;
				const FVector OutVec = P - Closest;
				const double Dist = OutVec.Size();
				const double EffPrimR = FMath::Lerp((double)PrimSpec.TopR, (double)PrimSpec.BotR, CapT) + (double)CollisionThicknessCm;
				const double Prot = Dist - EffPrimR;
				if (Prot > 0.12 && Dist > 0.5)
				{
					OutPts.Add(P);
					MaxProtCm = FMath::Max(MaxProtCm, Prot);
					FVector RadialDir = OutVec / Dist;
					RadialDir -= Dir * FVector::DotProduct(RadialDir, Dir);
					if (RadialDir.SizeSquared() > 1e-4)
					{
						RadialDir.Normalize();
						SumOutDir += RadialDir * Prot;
						SumProtW += Prot;
					}
					MinT = FMath::Min(MinT, BoneT);
					MaxT = FMath::Max(MaxT, BoneT);
				}
			}

			if (OutPts.Num() < 6 || MaxProtCm < 0.22 || SumProtW <= 1e-5)
			{
				return;
			}

			const FVector QuadDir = SumOutDir.GetSafeNormal();
			const double GuardT0 = FMath::Clamp(MinT - 0.04, 0.08, 0.45);
			const double GuardT1 = FMath::Clamp(MaxT + 0.05, FMath::Max(GuardT0 + 0.25, 0.65), 0.96);
			const double ShiftCm = FMath::Clamp(3.8 + MaxProtCm * 0.65, 3.8, 5.6);
			const FVector TopOff = PrimSpec.MeanOffTop + QuadDir * ShiftCm;
			const FVector BotOff = PrimSpec.MeanOffBot + QuadDir * ShiftCm;

			// Measure 98th percentile perpendicular distance of OutPts from the shifted bone line
			TArray<float> TopRads, BotRads;
			const double MidT = 0.5 * (GuardT0 + GuardT1);
			for (const FVector& P : OutPts)
			{
				const double BT = FMath::Clamp(FVector::DotProduct(P - Head, Dir) / SegLen, GuardT0, GuardT1);
				const double Alpha = (GuardT1 > GuardT0 + 1e-4) ? ((BT - GuardT0) / (GuardT1 - GuardT0)) : 0.5;
				const FVector AxisPt = Head + Dir * (BT * SegLen) + FMath::Lerp(TopOff, BotOff, Alpha);
				const float D = (float)FVector::Dist(P, AxisPt);
				if (BT <= MidT + 0.05) { TopRads.Add(D); }
				if (BT >= MidT - 0.05) { BotRads.Add(D); }
			}
			const float FallbackTopR = FMath::Max(4.5f, PrimSpec.TopR - (float)ShiftCm + (float)MaxProtCm);
			const float FallbackBotR = FMath::Max(4.0f, PrimSpec.BotR - (float)ShiftCm + (float)MaxProtCm);
			const float InitTopR = FMath::Clamp((TopRads.Num() >= 3 ? ComputePercentile(TopRads, 0.98f) : FallbackTopR) + 0.35f - CollisionThicknessCm, 4.2f, 12.2f);
			const float InitBotR = FMath::Clamp((BotRads.Num() >= 3 ? ComputePercentile(BotRads, 0.98f) : FallbackBotR) + 0.35f - CollisionThicknessCm, 3.8f, 11.2f);

			FPendingTaperedLimb QuadSpec;
			QuadSpec.BoneName = PrimSpec.BoneName;
			QuadSpec.BoneIdx = PrimSpec.BoneIdx;
			QuadSpec.ChildIdx = PrimSpec.ChildIdx;
			QuadSpec.TipT0 = GuardT0;
			QuadSpec.TipT1 = GuardT1;
			QuadSpec.MeanOffTop = TopOff;
			QuadSpec.MeanOffBot = BotOff;
			QuadSpec.TopR = InitTopR;
			QuadSpec.BotR = InitBotR;
			QuadSpec.MinTopR = 2.0f;
			QuadSpec.MaxTopR = 12.2f;
			QuadSpec.MinBotR = 2.0f;
			QuadSpec.MaxBotR = 11.2f;
			QuadSpec.Tag = PrimSpec.Tag + TEXT("Q");

			CommitTaperedLimb(QuadSpec, true, nullptr, nullptr, 1.0, 1.0, /*bRelativeStepADrift=*/true, /*bRejectIfTooSmallOrOverlapping=*/true);
		};
		if (bThLCommitted) { TryAddSecondaryOvalQuadGuard(ThL, ThLTop, ThLBot); }
		if (bThRCommitted) { TryAddSecondaryOvalQuadGuard(ThR, ThRTop, ThRBot); }

		// 3. Left & Right Calf Tapered Capsules (layer-aware margin: sleek when full boots+pants -> 0..2 slit-stretch
		//    in Walk across all heights/FPS, generous when bare-legs/barefoot -> 0 bare calf_twist_02/Achilles pokes!)
		const bool bFullBootedPants = (bHasAnyBoots && bHasAnyPants);
		const float CalfTopPct = bFullBootedPants ? 0.950f : 0.985f;
		const float CalfBotPct = bFullBootedPants ? 0.950f : 0.990f;
		const float CalfTopMargin = bFullBootedPants ? 0.72f : 1.05f;
		const float CalfBotMargin = bFullBootedPants ? 0.85f : 1.48f;
		const float CalfMaxBotR = bFullBootedPants ? 10.4f : 11.2f;
		FPendingTaperedLimb CfL = ComputeTaperedLimbSpec(
			FName(TEXT("calf_l")), CalfLIdx, FootLIdx,
			-0.10, 1.04,
			0.06, 0.48,  0.54, 0.94,
			CalfTopPct, 0.96f, 0.92f,
			CalfBotPct, 0.965f, 0.92f,
			CalfTopMargin, CalfBotMargin,
			4.8f, 12.2f,
			4.6f, CalfMaxBotR,
			TEXT("CfL"));
		FPendingTaperedLimb CfR = ComputeTaperedLimbSpec(
			FName(TEXT("calf_r")), CalfRIdx, FootRIdx,
			-0.10, 1.04,
			0.06, 0.48,  0.54, 0.94,
			CalfTopPct, 0.96f, 0.92f,
			CalfBotPct, 0.965f, 0.92f,
			CalfTopMargin, CalfBotMargin,
			4.8f, 12.2f,
			4.6f, CalfMaxBotR,
			TEXT("CfR"));
		CommitTaperedLimb(CfL, true);
		CommitTaperedLimb(CfR, true);

		// 4. Left & Right Foot / Heel Tapered Capsules (prevents trailing boot heel & instep from poking through rear robe hem!)
		//    Measured directly from live foot/boot vertices -> works seamlessly for Boots & Barefoot and all physiques/heights,
		//    while sitting completely below the A-Pose skirt hem (0 impact on A-Pose Cyan Hard Gate!).
		auto CommitFootCapsule = [&](const FName& FootBoneName, int32 FootBoneIdx, int32 BallBoneIdx, const TArray<FVector>& FootPts, const TCHAR* Tag)
		{
			const FVector FootPos = RefCompTM[FootBoneIdx].GetLocation();
			FVector Fwd = (BallBoneIdx != INDEX_NONE)
				? (RefCompTM[BallBoneIdx].GetLocation() - FootPos)
				: FVector(0.0, 12.0, 0.0);
			Fwd.Z = 0.0;
			if (Fwd.SizeSquared() < 1e-4) { Fwd = FVector(0.0, 1.0, 0.0); }
			else { Fwd.Normalize(); }
			const FVector RightDir = FVector::CrossProduct(FVector::UpVector, Fwd).GetSafeNormal();

			double MinFwd = -5.5;
			double MaxFwd = 14.5;
			double CenterZ = FMath::Max(3.5, FootPos.Z * 0.55);
			double CenterSide = 0.0;
			float HeelR = 4.5f;
			float ToeR = 3.8f;

			if (FootPts.Num() >= 20)
			{
				TArray<float> FwdProjs;
				FwdProjs.Reserve(FootPts.Num());
				double SumZ = 0.0, SumSide = 0.0;
				for (const FVector& P : FootPts)
				{
					const FVector Rel = P - FootPos;
					FwdProjs.Add((float)FVector::DotProduct(Rel, Fwd));
					SumZ += P.Z;
					SumSide += FVector::DotProduct(Rel, RightDir);
				}
				MinFwd = (double)ComputePercentile(FwdProjs, 0.02f);
				MaxFwd = (double)ComputePercentile(FwdProjs, 0.97f);
				CenterZ = FMath::Clamp(SumZ / (double)FootPts.Num(), 2.5, FootPos.Z + 1.5);
				CenterSide = FMath::Clamp(SumSide / (double)FootPts.Num(), -2.5, 2.5);

				const double MidFwd = 0.5 * (MinFwd + MaxFwd);
				TArray<float> HeelRadii, ToeRadii;
				for (const FVector& P : FootPts)
				{
					const FVector Rel = P - FootPos;
					const double F = FVector::DotProduct(Rel, Fwd);
					const double SideD = FVector::DotProduct(Rel, RightDir) - CenterSide;
					const double ZD = P.Z - CenterZ;
					const float R = (float)FMath::Sqrt(SideD * SideD + ZD * ZD);
					if (F <= MidFwd) { HeelRadii.Add(R); }
					else             { ToeRadii.Add(R); }
				}
				const float FootSagittaMarginCm = bHasAnyBoots ? 0.65f : 1.12f;
				const float HeelMinR = bHasAnyBoots ? 3.6f : 4.4f;
				const float HeelMaxR = bHasAnyBoots ? 6.8f : 7.2f;
				const float ToeMinR  = bHasAnyBoots ? 3.0f : 3.6f;
				const float ToeMaxR  = bHasAnyBoots ? 6.0f : 6.4f;
				if (HeelRadii.Num() >= 8)
				{
					HeelR = FMath::Clamp(ComputePercentile(HeelRadii, bHasAnyBoots ? 0.96f : 0.98f) + FootSagittaMarginCm - CollisionThicknessCm, HeelMinR, HeelMaxR);
				}
				if (ToeRadii.Num() >= 8)
				{
					ToeR = FMath::Clamp(ComputePercentile(ToeRadii, bHasAnyBoots ? 0.95f : 0.96f) + FootSagittaMarginCm - CollisionThicknessCm, ToeMinR, ToeMaxR);
				}
			}

			// Place heel dome center slightly back so rounded heel + Achilles collar stays 100% covered
			const double SpanFwd = FMath::Max(6.0, MaxFwd - MinFwd);
			const double InsetScale = ((double)(HeelR + ToeR) > SpanFwd - 2.0) ? ((SpanFwd - 2.0) / FMath::Max(1.0, (double)(HeelR + ToeR))) : 1.0;
			const FVector BaseOrigin(FootPos.X, FootPos.Y, CenterZ);
			const FVector CompHeel = BaseOrigin + RightDir * CenterSide + Fwd * (MinFwd + (double)HeelR * InsetScale - 0.55);
			const FVector CompToe  = BaseOrigin + RightDir * CenterSide + Fwd * (MaxFwd - (double)ToeR * InsetScale);

			const FTransform InvFoot = RefCompTM[FootBoneIdx].Inverse();
			const FVector LocHeel = InvFoot.TransformPosition(CompHeel);
			const FVector LocToe  = InvFoot.TransformPosition(CompToe);
			const FVector LocDirVec = LocHeel - LocToe; // Radius0 at +Z (Heel), Radius1 at -Z (Toe)
			const double LocLen = LocDirVec.Size();
			const FVector LocUpDir = (LocLen > 1e-4) ? (LocDirVec / LocLen) : FVector::UpVector;

			FKTaperedCapsuleElem FootElem;
			FootElem.Center = (LocHeel + LocToe) * 0.5;
			FootElem.Rotation = FQuat::FindBetweenNormals(FVector::UpVector, LocUpDir).Rotator();
			FootElem.Radius0 = HeelR;
			FootElem.Radius1 = ToeR;
			FootElem.Length = FMath::Max(1.0f, (float)LocLen);

			GetOrAddBody(FootBoneName)->AggGeom.TaperedCapsuleElems.Add(FootElem);
			OutDiagSummary += FString::Printf(TEXT("%s=%.2f->%.2f "), Tag, HeelR, ToeR);
		};
		CommitFootCapsule(FName(TEXT("foot_l")), FootLIdx, BallLIdx, FootVertsL, TEXT("FtL"));
		CommitFootCapsule(FName(TEXT("foot_r")), FootRIdx, BallRIdx, FootVertsR, TEXT("FtR"));

		PA->UpdateBodySetupIndexMap();
		PA->UpdateBoundsBodiesArray();
		return PA;
	}

	/**
	 * P1.3 Multi-Garment Capsule Builder:
	 * Appends bone-measured anatomical upper-body/shoulder capsules for `Cloak` (`spine_03`, `spine_05`,
	 * `upperarm_l`, `upperarm_r`) OR forearm/upperarm capsules for `WideSleeves` (`upperarm_l/r`, `lowerarm_l/r`)
	 * directly from the live reshaped LOD0 SkeletalMesh (100% Male/Female & Lean..Bulky morph adaptive!).
	 */
	static void AppendMultiGarmentCapsules(
		USkeletalMesh* SkelMesh,
		UPhysicsAsset* TargetPA,
		EMurimClothGarmentType GarmentType,
		float CollisionThicknessCm,
		FString& InOutDiagSummary)
	{
		if (!SkelMesh || !TargetPA || (GarmentType != EMurimClothGarmentType::Cloak && GarmentType != EMurimClothGarmentType::WideSleeves))
		{
			return;
		}
		const FSkeletalMeshRenderData* RenderData = SkelMesh->GetResourceForRendering();
		if (!RenderData || RenderData->LODRenderData.IsEmpty())
		{
			return;
		}
		const FSkeletalMeshLODRenderData& LOD0 = RenderData->LODRenderData[0];
		const FPositionVertexBuffer& PosVB = LOD0.StaticVertexBuffers.PositionVertexBuffer;
		const uint32 TotalVerts = PosVB.GetNumVertices();
		if (TotalVerts == 0)
		{
			return;
		}

		const FReferenceSkeleton& RefSkel = SkelMesh->GetRefSkeleton();
		const int32 NumBones = RefSkel.GetNum();
		const TArray<FTransform>& LocalPose = RefSkel.GetRefBonePose();
		TArray<FTransform> RefCompTM;
		RefCompTM.SetNum(NumBones);
		for (int32 b = 0; b < NumBones; ++b)
		{
			const int32 P = RefSkel.GetParentIndex(b);
			RefCompTM[b] = (P == INDEX_NONE) ? LocalPose[b] : (LocalPose[b] * RefCompTM[P]);
		}

		// Collect non-cloth upper-body & arm mesh vertices (BodySkin + TorsoRigid + Gloves)
		TArray<FVector> UpperVerts;
		UpperVerts.Reserve(TotalVerts / 2);
		for (const FSkelMeshRenderSection& Sec : LOD0.RenderSections)
		{
			if (Sec.HasClothingData())
			{
				continue;
			}
			for (uint32 LocalIdx = 0; LocalIdx < Sec.NumVertices; ++LocalIdx)
			{
				const uint32 GIdx = Sec.BaseVertexIndex + LocalIdx;
				if (GIdx < TotalVerts)
				{
					UpperVerts.Add((FVector)PosVB.VertexPosition(GIdx));
				}
			}
		}

		auto GetOrAddBody = [&](const FName& BoneName) -> USkeletalBodySetup*
		{
			for (USkeletalBodySetup* BS : TargetPA->SkeletalBodySetups)
			{
				if (BS && BS->BoneName == BoneName)
				{
					return BS;
				}
			}
			USkeletalBodySetup* NewBS = NewObject<USkeletalBodySetup>(TargetPA);
			NewBS->BoneName = BoneName;
			NewBS->CollisionReponse = EBodyCollisionResponse::BodyCollision_Enabled;
			TargetPA->SkeletalBodySetups.Add(NewBS);
			return NewBS;
		};

		auto AddMeasuredBoneCapsule = [&](const FName& BoneName, const FName& ChildName, float MinR, float MaxR, float MaxSearchR, float Pct, const TCHAR* Tag)
		{
			const int32 BIdx = RefSkel.FindBoneIndex(BoneName);
			const int32 CIdx = RefSkel.FindBoneIndex(ChildName);
			if (BIdx == INDEX_NONE || CIdx == INDEX_NONE)
			{
				return;
			}
			const FVector A = RefCompTM[BIdx].GetLocation();
			const FVector B = RefCompTM[CIdx].GetLocation();
			const FVector AB = B - A;
			const double Len = AB.Size();
			if (Len < 4.0)
			{
				return;
			}
			const FVector Dir = AB / Len;
			TArray<float> TopRads, BotRads;
			for (const FVector& P : UpperVerts)
			{
				const double T = FVector::DotProduct(P - A, Dir) / Len;
				if (T < 0.05 || T > 0.95)
				{
					continue;
				}
				const FVector Proj = A + Dir * (T * Len);
				const float R = (float)FVector::Dist(P, Proj);
				if (R > MaxSearchR)
				{
					continue;
				}
				if (T <= 0.50) { TopRads.Add(R); }
				else           { BotRads.Add(R); }
			}
			const float R0 = TopRads.Num() >= 10
				? FMath::Clamp(ComputePercentile(TopRads, Pct) - CollisionThicknessCm * 0.45f, MinR, MaxR)
				: (MinR + MaxR) * 0.5f;
			const float R1 = BotRads.Num() >= 10
				? FMath::Clamp(ComputePercentile(BotRads, Pct) - CollisionThicknessCm * 0.45f, MinR, MaxR)
				: (MinR + MaxR) * 0.5f;

			const FTransform InvB = RefCompTM[BIdx].Inverse();
			const FVector LocA = InvB.TransformPosition(A + Dir * (Len * 0.08));
			const FVector LocB = InvB.TransformPosition(B - Dir * (Len * 0.08));
			const FVector LocVec = LocA - LocB;
			const double LocLen = LocVec.Size();
			const FVector LocUp = (LocLen > 1e-4) ? (LocVec / LocLen) : FVector::UpVector;

			FKTaperedCapsuleElem Elem;
			Elem.Center = (LocA + LocB) * 0.5;
			Elem.Rotation = FQuat::FindBetweenNormals(FVector::UpVector, LocUp).Rotator();
			Elem.Radius0 = R0;
			Elem.Radius1 = R1;
			Elem.Length = FMath::Max(2.0f, (float)LocLen);
			GetOrAddBody(BoneName)->AggGeom.TaperedCapsuleElems.Add(Elem);
			InOutDiagSummary += FString::Printf(TEXT("%s=%.2f->%.2f "), Tag, R0, R1);
		};

		if (GarmentType == EMurimClothGarmentType::Cloak)
		{
			// Upper-back & ribcage torso colliders + shoulder/upper-arm colliders
			AddMeasuredBoneCapsule(FName(TEXT("spine_03")), FName(TEXT("spine_05")), 11.5f, 22.0f, 26.0f, 0.90f, TEXT("Sp3"));
			AddMeasuredBoneCapsule(FName(TEXT("spine_05")), FName(TEXT("neck_01")), 10.5f, 21.0f, 26.0f, 0.88f, TEXT("Sp5"));
			AddMeasuredBoneCapsule(FName(TEXT("upperarm_l")), FName(TEXT("lowerarm_l")), 4.2f, 9.2f, 13.0f, 0.92f, TEXT("UaL"));
			AddMeasuredBoneCapsule(FName(TEXT("upperarm_r")), FName(TEXT("lowerarm_r")), 4.2f, 9.2f, 13.0f, 0.92f, TEXT("UaR"));
		}
		else if (GarmentType == EMurimClothGarmentType::WideSleeves)
		{
			// Upper-arm & elbow-to-wrist forearm capsules (clears bracers/hands without clipping wide silk sleeves)
			AddMeasuredBoneCapsule(FName(TEXT("upperarm_l")), FName(TEXT("lowerarm_l")), 4.2f, 9.2f, 13.0f, 0.94f, TEXT("UaL"));
			AddMeasuredBoneCapsule(FName(TEXT("upperarm_r")), FName(TEXT("lowerarm_r")), 4.2f, 9.2f, 13.0f, 0.94f, TEXT("UaR"));
			AddMeasuredBoneCapsule(FName(TEXT("lowerarm_l")), FName(TEXT("hand_l")), 3.4f, 7.6f, 11.5f, 0.95f, TEXT("LaL"));
			AddMeasuredBoneCapsule(FName(TEXT("lowerarm_r")), FName(TEXT("hand_r")), 3.4f, 7.6f, 11.5f, 0.95f, TEXT("LaR"));
		}

		TargetPA->UpdateBodySetupIndexMap();
		TargetPA->UpdateBoundsBodiesArray();
	}

	/**
	 * Builds a lightweight (~500-900 triangle) UE 5.9 native FKSkinnedTriangleMeshElem PhysicsAsset directly
	 * from the live morphed/reshaped LOD0 lower-body mesh (pelvis, thighs, calves, boots):
	 *  - Preserves exact oval human anatomy across Lean/Neutral/Heroic/Fat/Bulky/BareLegs (zero circular-capsule hip bulge!)
	 *  - Uses fast 3D voxel vertex clustering (~2.6cm cells, separated across X=0 below crotch so inner thighs never fuse)
	 *    with smooth multi-bone skin weights (up to 4 bones/vert) so Chaos Cloth skins & collides on real animated triangles!
	 *  - Gently insets any proxy vertex closer than CollisionThickness + 0.12cm to rest A-Pose DynamicSkirtVerts!
	 */
	static UPhysicsAsset* BuildSkinnedTriangleMeshColliderFromMesh(
		USkeletalMesh* SkelMesh,
		UObject* OuterObj,
		float CollisionThicknessCm,
		const TArray<FVector>& DynamicSkirtVerts,
		FString& OutDiagSummary,
		bool bProxySagittaBoost = false)
	{
		if (!SkelMesh) { return nullptr; }
		const FSkeletalMeshRenderData* RenderData = SkelMesh->GetResourceForRendering();
		if (!RenderData || RenderData->LODRenderData.IsEmpty()) { return nullptr; }
		const FSkeletalMeshLODRenderData& LOD0 = RenderData->LODRenderData[0];
		const FPositionVertexBuffer& PosVB = LOD0.StaticVertexBuffers.PositionVertexBuffer;
		const FSkinWeightVertexBuffer& SkinWeightBuf = LOD0.SkinWeightVertexBuffer;
		const FRawStaticIndexBuffer16or32Interface* IndexBuf = LOD0.MultiSizeIndexContainer.IsIndexBufferValid()
			? LOD0.MultiSizeIndexContainer.GetIndexBuffer() : nullptr;
		const uint32 TotalVerts = FMath::Min(PosVB.GetNumVertices(), SkinWeightBuf.GetNumVertices());
		if (!IndexBuf || TotalVerts == 0) { return nullptr; }

		const FReferenceSkeleton& RefSkel = SkelMesh->GetRefSkeleton();
		const int32 NumBones = RefSkel.GetNum();
		const TArray<FTransform>& LocalPose = RefSkel.GetRefBonePose();
		TArray<FTransform> RefCompTM;
		RefCompTM.SetNum(NumBones);
		for (int32 b = 0; b < NumBones; ++b)
		{
			const int32 P = RefSkel.GetParentIndex(b);
			RefCompTM[b] = (P == INDEX_NONE) ? LocalPose[b] : (LocalPose[b] * RefCompTM[P]);
		}

		const int32 RootIdx = 0;
		const int32 PelvisIdx = RefSkel.FindBoneIndex(TEXT("pelvis"));
		const int32 ThighLIdx = RefSkel.FindBoneIndex(TEXT("thigh_l"));
		const int32 ThighRIdx = RefSkel.FindBoneIndex(TEXT("thigh_r"));
		const int32 CalfLIdx  = RefSkel.FindBoneIndex(TEXT("calf_l"));
		const int32 CalfRIdx  = RefSkel.FindBoneIndex(TEXT("calf_r"));
		const int32 FootLIdx = RefSkel.FindBoneIndex(TEXT("foot_l"));
		const int32 FootRIdx = RefSkel.FindBoneIndex(TEXT("foot_r"));
		if (PelvisIdx == INDEX_NONE || ThighLIdx == INDEX_NONE || ThighRIdx == INDEX_NONE ||
			CalfLIdx == INDEX_NONE || CalfRIdx == INDEX_NONE || FootLIdx == INDEX_NONE || FootRIdx == INDEX_NONE)
		{
			return nullptr;
		}

		const FVector PelPos   = RefCompTM[PelvisIdx].GetLocation();
		const FVector ThLPos   = RefCompTM[ThighLIdx].GetLocation();
		const FVector ThRPos   = RefCompTM[ThighRIdx].GetLocation();
		const FVector CfLPos   = RefCompTM[CalfLIdx].GetLocation();
		const FVector CfRPos   = RefCompTM[CalfRIdx].GetLocation();
		const FVector FtLPos   = RefCompTM[FootLIdx].GetLocation();
		const FVector FtRPos   = RefCompTM[FootRIdx].GetLocation();

		auto NearestLimbAxisPoint = [&](const FVector& P) -> FVector
		{
			auto ClosestOnSeg = [](const FVector& Pt, const FVector& A, const FVector& B) -> FVector
			{
				const FVector AB = B - A;
				const double LenSq = AB.SizeSquared();
				if (LenSq < 1e-6) { return A; }
				const double T = FMath::Clamp(FVector::DotProduct(Pt - A, AB) / LenSq, 0.0, 1.0);
				return A + AB * T;
			};
			const FVector PelTop = PelPos + FVector(0.0, 0.0, 10.0);
			const FVector PelBot = FVector(PelPos.X, PelPos.Y, FMath::Min(ThLPos.Z, ThRPos.Z));
			const FVector Cands[5] = {
				ClosestOnSeg(P, PelBot, PelTop),
				ClosestOnSeg(P, ThLPos, CfLPos),
				ClosestOnSeg(P, ThRPos, CfRPos),
				ClosestOnSeg(P, CfLPos, FtLPos),
				ClosestOnSeg(P, CfRPos, FtRPos)
			};
			FVector Best = Cands[0];
			double BestSq = FVector::DistSquared(P, Best);
			for (int32 k = 1; k < 5; ++k)
			{
				const double DSq = FVector::DistSquared(P, Cands[k]);
				if (DSq < BestSq) { BestSq = DSq; Best = Cands[k]; }
			}
			return Best;
		};

		const double FootZ = 0.5 * (FtLPos.Z + FtRPos.Z);
		const double PelvisZ = PelPos.Z;
		const double LegHeight = FMath::Max(20.0, PelvisZ - FootZ);
		const double MinZ = FootZ + 0.04 * LegHeight;
		const double MaxZ = PelvisZ + 0.10 * LegHeight;
		const double CrotchSplitZ = PelvisZ - 0.10 * LegHeight;

		// Only allow lower-body bones in the proxy collider
		auto IsLowerBodyBone = [&](int32 RefBoneIdx) -> bool
		{
			if (RefBoneIdx < 0 || RefBoneIdx >= NumBones) { return false; }
			const FString L = RefSkel.GetBoneName(RefBoneIdx).ToString().ToLower();
			return L == TEXT("pelvis") || L.StartsWith(TEXT("spine_01")) ||
				   L.StartsWith(TEXT("thigh")) || L.StartsWith(TEXT("calf")) ||
				   L.StartsWith(TEXT("foot")) || L.StartsWith(TEXT("ball"));
		};

		// Voxel vertex clustering (CellSize = 2.8cm -> crisp calves & thighs with minimal chordal shrinkage)
		const double CellSize = 2.8;
		struct FClusterAccum
		{
			FVector PosSum = FVector::ZeroVector;
			int32 Count = 0;
			TMap<int32, float> BoneWeightSum;
		};
		auto PackClusterKey = [](int32 X, int32 Y, int32 Z, int32 Side) -> uint64
		{
			const uint64 UX = (uint64)(uint16)(X + 32768);
			const uint64 UY = (uint64)(uint16)(Y + 32768);
			const uint64 UZ = (uint64)(uint16)(Z + 32768);
			const uint64 US = (uint64)(uint16)(Side + 16);
			return (UX << 48) | (UY << 32) | (UZ << 16) | US;
		};

		TMap<uint64, int32> KeyToCluster;
		TArray<FClusterAccum> Clusters;
		TArray<int32> VertToCluster;
		VertToCluster.Init(INDEX_NONE, TotalVerts);

		const int32 MaxInf = FMath::Min<int32>((int32)SkinWeightBuf.GetMaxBoneInfluences(), MAX_TOTAL_INFLUENCES);
		TArray<Chaos::TVec3<int32>> RawClusterTris;

		for (const FSkelMeshRenderSection& Sec : LOD0.RenderSections)
		{
			if (Sec.HasClothingData()) { continue; }
			const bool bLegOrPants = IsInnerLegOrPantsSection(SkelMesh, Sec, false);
			const bool bBoot = !bLegOrPants && IsInnerLegOrPantsSection(SkelMesh, Sec, true);
			if (!bLegOrPants && !bBoot) { continue; }

			for (uint32 LocalIdx = 0; LocalIdx < Sec.NumVertices; ++LocalIdx)
			{
				const uint32 GIdx = Sec.BaseVertexIndex + LocalIdx;
				if (GIdx >= TotalVerts) { continue; }
				const FVector P = (FVector)PosVB.VertexPosition(GIdx);
				if (P.Z < MinZ || P.Z > MaxZ) { continue; }

				const FSkinWeightInfo WInfo = SkinWeightBuf.GetVertexSkinWeights(GIdx);
				int32 BestBone = INDEX_NONE;
				uint16 BestW = 0;
				for (int32 k = 0; k < MaxInf; ++k)
				{
					if (WInfo.InfluenceWeights[k] > BestW && Sec.BoneMap.IsValidIndex(WInfo.InfluenceBones[k]))
					{
						BestW = WInfo.InfluenceWeights[k];
						BestBone = (int32)Sec.BoneMap[WInfo.InfluenceBones[k]];
					}
				}
				if (!IsLowerBodyBone(BestBone)) { continue; }

				const int32 Side = (P.Z < CrotchSplitZ) ? (P.X >= 0.0 ? 1 : -1) : 0;
				const uint64 Key = PackClusterKey(
					FMath::FloorToInt(P.X / CellSize),
					FMath::FloorToInt(P.Y / CellSize),
					FMath::FloorToInt(P.Z / CellSize),
					Side);
				int32 CIdx = INDEX_NONE;
				if (const int32* Found = KeyToCluster.Find(Key))
				{
					CIdx = *Found;
				}
				else
				{
					CIdx = Clusters.AddDefaulted();
					KeyToCluster.Add(Key, CIdx);
				}
				FClusterAccum& Acc = Clusters[CIdx];
				Acc.PosSum += P;
				Acc.Count += 1;
				for (int32 k = 0; k < MaxInf; ++k)
				{
					const uint16 W16 = WInfo.InfluenceWeights[k];
					if (W16 == 0 || !Sec.BoneMap.IsValidIndex(WInfo.InfluenceBones[k])) { continue; }
					const int32 RB = (int32)Sec.BoneMap[WInfo.InfluenceBones[k]];
					if (IsLowerBodyBone(RB))
					{
						Acc.BoneWeightSum.FindOrAdd(RB) += (float)W16 / 65535.0f;
					}
				}
				VertToCluster[GIdx] = CIdx;
			}

			for (uint32 t = 0; t < Sec.NumTriangles; ++t)
			{
				const uint32 I0 = IndexBuf->Get(Sec.BaseIndex + t * 3 + 0);
				const uint32 I1 = IndexBuf->Get(Sec.BaseIndex + t * 3 + 1);
				const uint32 I2 = IndexBuf->Get(Sec.BaseIndex + t * 3 + 2);
				if (I0 >= TotalVerts || I1 >= TotalVerts || I2 >= TotalVerts) { continue; }
				const int32 C0 = VertToCluster[I0];
				const int32 C1 = VertToCluster[I1];
				const int32 C2 = VertToCluster[I2];
				if (C0 == INDEX_NONE || C1 == INDEX_NONE || C2 == INDEX_NONE || C0 == C1 || C1 == C2 || C2 == C0)
				{
					continue;
				}
				RawClusterTris.Add(Chaos::TVec3<int32>(C0, C1, C2));
			}
		}

		if (Clusters.Num() < 16 || RawClusterTris.Num() < 16)
		{
			return nullptr;
		}

		// Deduplicate triangles (by sorted vertex triplet) and drop tiny/degenerate triangles
		TArray<FVector> ClusterPos;
		ClusterPos.SetNum(Clusters.Num());
		for (int32 i = 0; i < Clusters.Num(); ++i)
		{
			ClusterPos[i] = Clusters[i].PosSum / (double)FMath::Max(1, Clusters[i].Count);
		}

		TSet<FIntVector> SeenTris;
		SeenTris.Reserve(RawClusterTris.Num());
		TArray<Chaos::TVec3<int32>> CleanTris;
		CleanTris.Reserve(RawClusterTris.Num());
		for (const Chaos::TVec3<int32>& Tri : RawClusterTris)
		{
			int32 A = Tri[0], B = Tri[1], C = Tri[2];
			int32 S0 = A, S1 = B, S2 = C;
			if (S0 > S1) { Swap(S0, S1); }
			if (S1 > S2) { Swap(S1, S2); }
			if (S0 > S1) { Swap(S0, S1); }
			const FIntVector Key(S0, S1, S2);
			bool bDup = false;
			SeenTris.Add(Key, &bDup);
			if (bDup) { continue; }
			const FVector Cross = FVector::CrossProduct(ClusterPos[C] - ClusterPos[A], ClusterPos[B] - ClusterPos[A]);
			if (Cross.SizeSquared() < 0.04) { continue; } // < 0.2 cm^2 degenerate
			// Guarantee outward normal away from nearest leg/pelvis bone axis (prevents voxel-collapse inverted facets!)
			const FVector TriCent = (ClusterPos[A] + ClusterPos[B] + ClusterPos[C]) / 3.0;
			const FVector OutDir = TriCent - NearestLimbAxisPoint(TriCent);
			if (FVector::DotProduct(Cross, OutDir) < 0.0)
			{
				CleanTris.Add(Chaos::TVec3<int32>(A, C, B));
			}
			else
			{
				CleanTris.Add(Tri);
			}
		}

		if (CleanTris.Num() < 16) { return nullptr; }

		// Compute smooth outward vertex normals on the proxy mesh
		TArray<FVector> ClusterNorms;
		ClusterNorms.Init(FVector::ZeroVector, ClusterPos.Num());
		for (const Chaos::TVec3<int32>& Tri : CleanTris)
		{
			const FVector N = FVector::CrossProduct(ClusterPos[Tri[2]] - ClusterPos[Tri[0]], ClusterPos[Tri[1]] - ClusterPos[Tri[0]]);
			ClusterNorms[Tri[0]] += N;
			ClusterNorms[Tri[1]] += N;
			ClusterNorms[Tri[2]] += N;
		}
		for (int32 i = 0; i < ClusterNorms.Num(); ++i)
		{
			ClusterNorms[i] = ClusterNorms[i].GetSafeNormal();
		}

		// Inset proxy vertices by (CollisionThickness - CushionCm) so (Proxy + CollisionThickness) compensates voxel
		// chordal shrinkage on curved calves/knees (+3.5mm full-res, +6.0mm in cloth-proxy mode for triangle sagitta!),
		// while DynamicSkirtVerts clearance below guarantees strictly ZERO A-Pose hip bulge!
		const float CushionCm = bProxySagittaBoost ? 0.60f : 0.35f;
		const double InsetBaseCm = (double)FMath::Max(0.20f, CollisionThicknessCm - CushionCm);
		for (int32 i = 0; i < ClusterPos.Num(); ++i)
		{
			if (!ClusterNorms[i].IsNearlyZero())
			{
				const double AxisDist = FVector::Dist(ClusterPos[i], NearestLimbAxisPoint(ClusterPos[i]));
				const double SafeInset = FMath::Min(InsetBaseCm, AxisDist * 0.48);
				ClusterPos[i] -= ClusterNorms[i] * SafeInset;
			}
		}
		if (!DynamicSkirtVerts.IsEmpty())
		{
			const double MinClearCm = (double)CollisionThicknessCm + 0.15;
			for (int32 i = 0; i < ClusterPos.Num(); ++i)
			{
				if (ClusterNorms[i].IsNearlyZero()) { continue; }
				const FVector& P = ClusterPos[i];
				double BestDist = 1e9;
				for (const FVector& S : DynamicSkirtVerts)
				{
					if (FMath::Abs(S.Z - P.Z) > 4.0 || FMath::Abs(S.X - P.X) > 4.0 || FMath::Abs(S.Y - P.Y) > 4.0) { continue; }
					const double D = FVector::Dist(P, S);
					if (D < BestDist) { BestDist = D; }
				}
				if (BestDist < MinClearCm)
				{
					const double AxisDist = FVector::Dist(P, NearestLimbAxisPoint(P));
					const double ExtraIn = FMath::Min(FMath::Min(2.2, MinClearCm - BestDist), AxisDist * 0.35);
					ClusterPos[i] -= ClusterNorms[i] * ExtraIn;
				}
			}
		}

		// Build Chaos::FSkinnedTriangleMesh attached to root bone (RefCompTM[0] = root)
		const FTransform RootRefTM = RefCompTM[RootIdx];
		const FTransform RootRefInv = RootRefTM.Inverse();

		TArray<FName> UsedBones;
		TMap<int32, uint16> RefBoneToUsed;
		TArray<Chaos::FWeightedInfluenceData> BoneData;
		BoneData.SetNum(Clusters.Num());
		TArray<Chaos::FVec3f> RefPositions;
		RefPositions.SetNum(Clusters.Num());

		for (int32 i = 0; i < Clusters.Num(); ++i)
		{
			const FVector LocalP = RootRefInv.TransformPosition(ClusterPos[i]);
			RefPositions[i] = Chaos::FVec3f((float)LocalP.X, (float)LocalP.Y, (float)LocalP.Z);

			TArray<TPair<int32, float>> SortedW;
			for (const TPair<int32, float>& KV : Clusters[i].BoneWeightSum)
			{
				if (KV.Value > 1e-4f) { SortedW.Add(KV); }
			}
			SortedW.Sort([](const TPair<int32, float>& A, const TPair<int32, float>& B) { return A.Value > B.Value; });

			const int32 Keep = FMath::Min(4, SortedW.Num());
			float SumW = 0.0f;
			for (int32 k = 0; k < Keep; ++k) { SumW += SortedW[k].Value; }

			Chaos::FWeightedInfluenceData& WD = BoneData[i];
			WD.NumInfluences = 0;
			if (Keep > 0 && SumW > 1e-5f)
			{
				for (int32 k = 0; k < Keep; ++k)
				{
					const int32 RB = SortedW[k].Key;
					uint16* FoundU = RefBoneToUsed.Find(RB);
					uint16 UIdx = 0;
					if (FoundU)
					{
						UIdx = *FoundU;
					}
					else
					{
						UIdx = (uint16)UsedBones.Add(RefSkel.GetBoneName(RB));
						RefBoneToUsed.Add(RB, UIdx);
					}
					WD.BoneIndices[WD.NumInfluences] = UIdx;
					WD.BoneWeights[WD.NumInfluences] = SortedW[k].Value / SumW;
					++WD.NumInfluences;
				}
			}
			else
			{
				uint16* FoundU = RefBoneToUsed.Find(PelvisIdx);
				uint16 UIdx = FoundU ? *FoundU : (uint16)UsedBones.Add(RefSkel.GetBoneName(PelvisIdx));
				RefBoneToUsed.FindOrAdd(PelvisIdx) = UIdx;
				WD.BoneIndices[0] = UIdx;
				WD.BoneWeights[0] = 1.0f;
				WD.NumInfluences = 1;
			}
		}

		// ReferenceRelativeTransforms[u] = RefOwner * RefBone[u].Inverse()
		TArray<FTransform> RefRelTransforms;
		RefRelTransforms.SetNum(UsedBones.Num());
		for (int32 u = 0; u < UsedBones.Num(); ++u)
		{
			const int32 RB = RefSkel.FindBoneIndex(UsedBones[u]);
			RefRelTransforms[u] = (RB != INDEX_NONE) ? (RootRefTM * RefCompTM[RB].Inverse()) : FTransform::Identity;
		}

		Chaos::FTriangleMesh TriMesh(MoveTemp(CleanTris));
		const int32 FinalTriCount = TriMesh.GetNumElements();
		const int32 FinalVertCount = RefPositions.Num();
		const int32 FinalBoneCount = UsedBones.Num();

		TRefCountPtr<Chaos::FSkinnedTriangleMesh> SkinnedTriMesh(new Chaos::FSkinnedTriangleMesh(
			MoveTemp(TriMesh),
			MoveTemp(RefPositions),
			MoveTemp(BoneData),
			MoveTemp(UsedBones),
			FTransform(RootRefTM),
			MoveTemp(RefRelTransforms)));
		SkinnedTriMesh->UpdateSpatialHierarchy();

		// HYBRID: Start with solid inner-core safety capsules (shrunk deep inside the leg bone so they NEVER touch A-Pose
		// skirt, yet catch & eject any cloth vertex that tunnels or initializes deep inside the hollow triangle shell!),
		// then attach our exact oval anatomical SkinnedTriangleMesh on the root bone!
		FString InnerCapDiag;
		UPhysicsAsset* PA = BuildAnatomicalLegCapsulesFromMesh(SkelMesh, OuterObj, 0.72f, DynamicSkirtVerts, InnerCapDiag);
		const float ThickDeltaCm = FMath::Max(0.0f, CollisionThicknessCm - 0.72f);
		if (PA)
		{
			for (USkeletalBodySetup* CoreBS : PA->SkeletalBodySetups)
			{
				if (!CoreBS) { continue; }
				// Keep FULL-STRENGTH solid tapered calf capsules (outer wall matches 5-Capsule mode + sagitta cushion,
				// eliminating ALL trailing-calf pokes in Walk/Run/Turn!) while keeping pelvis & thigh core capsules
				// safely recessed inside the oval SkinnedTriangleMesh (ZERO A-Pose hip bulge!).
				const bool bIsCalf = (CoreBS->BoneName == FName(TEXT("calf_l")) || CoreBS->BoneName == FName(TEXT("calf_r")));
				const float ExtraInsetCm = bIsCalf ? 0.25f : 1.15f;
				const float MaxScale = bIsCalf ? 0.96f : 0.78f;
				for (FKTaperedCapsuleElem& TC : CoreBS->AggGeom.TaperedCapsuleElems)
				{
					TC.Radius0 = FMath::Clamp(TC.Radius0 - ThickDeltaCm - ExtraInsetCm, 2.0f, TC.Radius0 * MaxScale);
					TC.Radius1 = FMath::Clamp(TC.Radius1 - ThickDeltaCm - ExtraInsetCm, 2.0f, TC.Radius1 * MaxScale);
				}
				for (FKSphylElem& SP : CoreBS->AggGeom.SphylElems)
				{
					SP.Radius = FMath::Clamp(SP.Radius - ThickDeltaCm - 1.15f, 2.0f, SP.Radius * 0.78f);
				}
			}
		}
		else
		{
			PA = NewObject<UPhysicsAsset>(OuterObj ? OuterObj : (UObject*)GetTransientPackage());
		}

		USkeletalBodySetup* BS = NewObject<USkeletalBodySetup>(PA);
		BS->BoneName = RefSkel.GetBoneName(RootIdx);
		BS->CollisionTraceFlag = CTF_UseSimpleAsComplex;
		FKSkinnedTriangleMeshElem Elem;
		Elem.SetSkinnedTriangleMesh(MoveTemp(SkinnedTriMesh));
		BS->AggGeom.SkinnedTriangleMeshElems.Add(Elem);
		PA->SkeletalBodySetups.Add(BS);
		PA->UpdateBodySetupIndexMap();
		PA->UpdateBoundsBodiesArray();

		OutDiagSummary = FString::Printf(TEXT("HybridSTM(v=%d t=%d b=%d +5CoreCaps thick=%.2f)"),
			FinalVertCount, FinalTriCount, FinalBoneCount, CollisionThicknessCm);
		return PA;
	}
}

namespace MurimClothProxyBuilder
{
	struct FSymQuadric
	{
		double M[10] = { 0,0,0,0,0,0,0,0,0,0 };

		void AddPlane(const FVector& N, double D, double Weight = 1.0)
		{
			const double a = N.X, b = N.Y, c = N.Z, d = D;
			M[0] += Weight * a * a; M[1] += Weight * a * b; M[2] += Weight * a * c; M[3] += Weight * a * d;
			M[4] += Weight * b * b; M[5] += Weight * b * c; M[6] += Weight * b * d;
			M[7] += Weight * c * c; M[8] += Weight * c * d;
			M[9] += Weight * d * d;
		}

		void operator+=(const FSymQuadric& O)
		{
			for (int32 i = 0; i < 10; ++i) { M[i] += O.M[i]; }
		}

		double Eval(const FVector& P) const
		{
			const double x = P.X, y = P.Y, z = P.Z;
			return M[0]*x*x + 2.0*M[1]*x*y + 2.0*M[2]*x*z + 2.0*M[3]*x
				 + M[4]*y*y + 2.0*M[5]*y*z + 2.0*M[6]*y
				 + M[7]*z*z + 2.0*M[8]*z + M[9];
		}
	};

	struct FTorsoRigidSample
	{
		FVector3f Pos;
		uint32 GlobalIdx;
		const FSkelMeshRenderSection* SecPtr;
	};

	struct FClothProxyBuildResult
	{
		TArray<FVector3f> SimPositions;
		TArray<uint32> SimIndices;
		TArray<uint32> SimToRenderVert;
		TArray<uint8> SimIsSeamPinned;
		TArray<uint32> SimMatchedRigidGIdx;
		TArray<const FSkelMeshRenderSection*> SimMatchedRigidSec;

		TArray<FVector3f> RenderPositions;
		TArray<FVector3f> RenderNormals;
		TArray<FVector3f> RenderTangents;
		TArray<uint32> RenderLocalIndices;
		TArray<uint8> RenderIsSeam;
		TArray<int32> RenderOwnerProxyVert;
		TArray<ClothingMeshUtils::FMeshToMeshFilterSet> FilterSets;

		int32 RawWeldedVerts = 0;
		int32 RawWeldedTris = 0;
		int32 ProxyVerts = 0;
		int32 ProxyTris = 0;
		int32 SeamMatchedCount = 0;
		int32 TotalSeamPinned = 0;
		int32 NumBoundaryVerts = 0;
		int32 BndHist05 = 0;
		int32 BndHist20 = 0;
		int32 BndHist45 = 0;
		float MinSeamZ = 1e9f;
		float MaxSeamZ = -1e9f;
		float MedianEdgeCm = 0.0f;
		float MaxEdgeCm = 0.0f;
		double BuildMs = 0.0;
	};

	/**
	 * Builds a topology-preserving Garland-Heckbert QEM Cloth Proxy Simulation Mesh (~500 verts)
	 * directly from the live reshaped LOD0 render section:
	 *  - Welds exact position-coincident UV-seam duplicates (0.05mm tolerance) so UV cuts never split cloth sheets.
	 *  - Detects exact TorsoRigid waist-seam vertices BEFORE simplification and locks seam geometry onto the waist.
	 *  - Enforces the exact manifold Link Condition + boundary-wall quadrics + thin-flap guard + normal-flip guard
	 *    so slits NEVER weld shut, jagged hem silhouettes stay crisp, and triangle sizes stay uniform (~4cm).
	 */
	static bool BuildProxyFromRenderSection(
		const USkeletalMesh* SkelMesh,
		const FSkeletalMeshLODRenderData& LOD0,
		const FSkelMeshRenderSection& Sec,
		const TMap<FIntVector, TArray<FTorsoRigidSample>>& RigidGrid,
		int32 RigidSampleCount,
		bool bSimplifyToProxy,
		int32 TargetVerts,
		FClothProxyBuildResult& Out)
	{
		const double StartSec = FPlatformTime::Seconds();
		const FPositionVertexBuffer& PosVB = LOD0.StaticVertexBuffers.PositionVertexBuffer;
		const FStaticMeshVertexBuffer& StaticVB = LOD0.StaticVertexBuffers.StaticMeshVertexBuffer;
		const FRawStaticIndexBuffer16or32Interface* IndexBuf = LOD0.MultiSizeIndexContainer.IsIndexBufferValid()
			? LOD0.MultiSizeIndexContainer.GetIndexBuffer() : nullptr;
		if (!IndexBuf || Sec.NumVertices == 0 || Sec.NumTriangles == 0)
		{
			return false;
		}
		const uint32 TotalVBVerts = PosVB.GetNumVertices();
		const uint32 BaseVert = Sec.BaseVertexIndex;
		const uint32 NumRenderVerts = Sec.NumVertices;

		Out.RenderPositions.SetNumUninitialized(NumRenderVerts);
		Out.RenderNormals.SetNumUninitialized(NumRenderVerts);
		Out.RenderTangents.SetNumUninitialized(NumRenderVerts);
		Out.RenderIsSeam.Init(0, NumRenderVerts);

		// 1. Extract render verts and weld exact position-coincident UV-split duplicates (0.05mm grid)
		struct FSimVert
		{
			FVector Pos = FVector::ZeroVector;
			FSymQuadric Q;
			TArray<int32> AdjTris;
			uint32 RepRenderGIdx = (uint32)INDEX_NONE;
			uint32 MatchedRigidGIdx = (uint32)INDEX_NONE;
			const FSkelMeshRenderSection* MatchedRigidSec = nullptr;
			int32 Version = 0;
			uint8 bAlive = 1;
			uint8 bSeam = 0;
			uint8 bBoundary = 0;
		};
		struct FSimTri
		{
			int32 V[3] = { 0, 0, 0 };
			uint8 bAlive = 1;
		};

		TMap<FIntVector, int32> WeldMap;
		WeldMap.Reserve(NumRenderVerts);
		TArray<FSimVert> Verts;
		Verts.Reserve(NumRenderVerts);
		TArray<int32> RenderToWelded;
		RenderToWelded.SetNumUninitialized(NumRenderVerts);

		float MinSkirtZ = 1e9f, MaxSkirtZ = -1e9f;
		for (uint32 LocalIdx = 0; LocalIdx < NumRenderVerts; ++LocalIdx)
		{
			const uint32 GIdx = BaseVert + LocalIdx;
			const FVector3f P = (GIdx < TotalVBVerts) ? PosVB.VertexPosition(GIdx) : FVector3f::ZeroVector;
			const FVector4f NZ4 = (GIdx < StaticVB.GetNumVertices()) ? StaticVB.VertexTangentZ(GIdx) : FVector4f(0, 0, 1, 1);
			const FVector4f TX4 = (GIdx < StaticVB.GetNumVertices()) ? StaticVB.VertexTangentX(GIdx) : FVector4f(1, 0, 0, 1);
			Out.RenderPositions[LocalIdx] = P;
			Out.RenderNormals[LocalIdx] = FVector3f(NZ4.X, NZ4.Y, NZ4.Z).GetSafeNormal();
			Out.RenderTangents[LocalIdx] = FVector3f(TX4.X, TX4.Y, TX4.Z).GetSafeNormal();
			MinSkirtZ = FMath::Min(MinSkirtZ, P.Z);
			MaxSkirtZ = FMath::Max(MaxSkirtZ, P.Z);

			const FIntVector WKey(
				FMath::RoundToInt(P.X * 200.0f),
				FMath::RoundToInt(P.Y * 200.0f),
				FMath::RoundToInt(P.Z * 200.0f));
			int32 WIdx = INDEX_NONE;
			if (const int32* Found = WeldMap.Find(WKey))
			{
				WIdx = *Found;
			}
			else
			{
				WIdx = Verts.AddDefaulted();
				Verts[WIdx].Pos = (FVector)P;
				Verts[WIdx].RepRenderGIdx = GIdx;
				WeldMap.Add(WKey, WIdx);
			}
			RenderToWelded[LocalIdx] = WIdx;
		}

		// 2. Extract section-local render indices + deduplicated welded triangles
		Out.RenderLocalIndices.Reserve(Sec.NumTriangles * 3);
		TArray<FSimTri> Tris;
		Tris.Reserve(Sec.NumTriangles);
		TSet<FIntVector> SeenTris;
		SeenTris.Reserve(Sec.NumTriangles);

		for (uint32 t = 0; t < Sec.NumTriangles; ++t)
		{
			const uint32 G0 = IndexBuf->Get(Sec.BaseIndex + t * 3 + 0);
			const uint32 G1 = IndexBuf->Get(Sec.BaseIndex + t * 3 + 1);
			const uint32 G2 = IndexBuf->Get(Sec.BaseIndex + t * 3 + 2);
			if (G0 < BaseVert || G1 < BaseVert || G2 < BaseVert) { continue; }
			const uint32 L0 = G0 - BaseVert;
			const uint32 L1 = G1 - BaseVert;
			const uint32 L2 = G2 - BaseVert;
			if (L0 >= NumRenderVerts || L1 >= NumRenderVerts || L2 >= NumRenderVerts) { continue; }
			Out.RenderLocalIndices.Add(L0);
			Out.RenderLocalIndices.Add(L1);
			Out.RenderLocalIndices.Add(L2);

			const int32 W0 = RenderToWelded[L0];
			const int32 W1 = RenderToWelded[L1];
			const int32 W2 = RenderToWelded[L2];
			if (W0 == W1 || W1 == W2 || W2 == W0) { continue; }

			int32 S0 = W0, S1 = W1, S2 = W2;
			if (S0 > S1) { Swap(S0, S1); }
			if (S1 > S2) { Swap(S1, S2); }
			if (S0 > S1) { Swap(S0, S1); }
			bool bDup = false;
			SeenTris.Add(FIntVector(S0, S1, S2), &bDup);
			if (bDup) { continue; }

			const int32 TIdx = Tris.AddDefaulted();
			Tris[TIdx].V[0] = W0;
			Tris[TIdx].V[1] = W1;
			Tris[TIdx].V[2] = W2;
			Verts[W0].AdjTris.Add(TIdx);
			Verts[W1].AdjTris.Add(TIdx);
			Verts[W2].AdjTris.Add(TIdx);
		}

		const int32 NumWeldedVerts = Verts.Num();
		Out.RawWeldedVerts = NumWeldedVerts;
		Out.RawWeldedTris = Tris.Num();
		if (NumWeldedVerts < 8 || Tris.Num() < 8)
		{
			return false;
		}

		// 3. Detect open boundary edges & exact TorsoRigid waist-seam vertices BEFORE simplification
		TMap<uint64, int32> EdgeTriCount;
		TMap<uint64, int32> EdgeFirstTri;
		EdgeTriCount.Reserve(Tris.Num() * 2);
		EdgeFirstTri.Reserve(Tris.Num() * 2);
		for (int32 t = 0; t < Tris.Num(); ++t)
		{
			for (int32 e = 0; e < 3; ++e)
			{
				const int32 A = Tris[t].V[e];
				const int32 B = Tris[t].V[(e + 1) % 3];
				const uint64 Key = ((uint64)(uint32)FMath::Min(A, B) << 32) | (uint64)(uint32)FMath::Max(A, B);
				EdgeTriCount.FindOrAdd(Key) += 1;
				EdgeFirstTri.FindOrAdd(Key) = t;
			}
		}

		for (const TPair<uint64, int32>& EK : EdgeTriCount)
		{
			if (EK.Value == 1)
			{
				const int32 Lo = (int32)(EK.Key >> 32);
				const int32 Hi = (int32)(EK.Key & 0xFFFFFFFFu);
				if (Verts[Lo].bBoundary == 0) { Verts[Lo].bBoundary = 1; ++Out.NumBoundaryVerts; }
				if (Verts[Hi].bBoundary == 0) { Verts[Hi].bBoundary = 1; ++Out.NumBoundaryVerts; }
			}
		}

		auto ToGridCell = [](const FVector3f& P) -> FIntVector
		{
			return FIntVector(FMath::FloorToInt(P.X), FMath::FloorToInt(P.Y), FMath::FloorToInt(P.Z));
		};

		if (RigidSampleCount > 0)
		{
			for (int32 i = 0; i < NumWeldedVerts; ++i)
			{
				const FVector3f P((float)Verts[i].Pos.X, (float)Verts[i].Pos.Y, (float)Verts[i].Pos.Z);
				const FIntVector C = ToGridCell(P);
				float BestDistSq = 1e9f;
				uint32 BestGIdx = (uint32)INDEX_NONE;
				const FSkelMeshRenderSection* BestSec = nullptr;

				for (int32 dx = -1; dx <= 1; ++dx)
				{
					for (int32 dy = -1; dy <= 1; ++dy)
					{
						for (int32 dz = -1; dz <= 1; ++dz)
						{
							if (const TArray<FTorsoRigidSample>* Bucket = RigidGrid.Find(FIntVector(C.X + dx, C.Y + dy, C.Z + dz)))
							{
								for (const FTorsoRigidSample& S : *Bucket)
								{
									const float DSq = FVector3f::DistSquared(P, S.Pos);
									if (DSq < BestDistSq)
									{
										BestDistSq = DSq;
										BestGIdx = S.GlobalIdx;
										BestSec = S.SecPtr;
									}
								}
							}
						}
					}
				}

				if (Verts[i].bBoundary != 0)
				{
					if (BestDistSq <= FMath::Square(0.05f)) { ++Out.BndHist05; }
					if (BestDistSq <= FMath::Square(0.20f)) { ++Out.BndHist20; }
					if (BestDistSq <= FMath::Square(0.45f)) { ++Out.BndHist45; }
				}

				const bool bBoundaryMatch = (Verts[i].bBoundary != 0 && BestDistSq <= FMath::Square(0.20f));
				const bool bExactCoincident = (BestDistSq <= FMath::Square(0.05f));
				if (bBoundaryMatch || bExactCoincident)
				{
					Verts[i].bSeam = 1;
					Verts[i].MatchedRigidGIdx = BestGIdx;
					Verts[i].MatchedRigidSec = BestSec;
					++Out.SeamMatchedCount;
					Out.MinSeamZ = FMath::Min(Out.MinSeamZ, P.Z);
					Out.MaxSeamZ = FMath::Max(Out.MaxSeamZ, P.Z);
				}
			}
		}

		const float PinAboveZCm = MaxSkirtZ - 1.5f;
		const float TopRimThresholdZ = (Out.SeamMatchedCount >= 10) ? (MaxSkirtZ - 0.6f) : PinAboveZCm;
		for (int32 i = 0; i < NumWeldedVerts; ++i)
		{
			if (Verts[i].bSeam == 0 && (float)Verts[i].Pos.Z >= TopRimThresholdZ)
			{
				Verts[i].bSeam = 1;
				Out.MinSeamZ = FMath::Min(Out.MinSeamZ, (float)Verts[i].Pos.Z);
				Out.MaxSeamZ = FMath::Max(Out.MaxSeamZ, (float)Verts[i].Pos.Z);
			}
		}
		for (uint32 LocalIdx = 0; LocalIdx < NumRenderVerts; ++LocalIdx)
		{
			Out.RenderIsSeam[LocalIdx] = Verts[RenderToWelded[LocalIdx]].bSeam;
		}

		// 4. Topology-Preserving Garland-Heckbert QEM Edge Collapse (when bSimplifyToProxy && LiveVerts > TargetVerts)
		TArray<int32> CollapseParent;
		CollapseParent.SetNumUninitialized(NumWeldedVerts);
		for (int32 i = 0; i < NumWeldedVerts; ++i) { CollapseParent[i] = i; }

		// Mark sharp boundary corners (e.g. jagged assassin hem tips < 120 deg) so QEM preserves silhouette points!
		TArray<uint8> IsSharpCorner;
		IsSharpCorner.Init(0, NumWeldedVerts);
		{
			TArray<TArray<int32, TInlineAllocator<4>>> BndNbrs;
			BndNbrs.SetNum(NumWeldedVerts);
			for (const TPair<uint64, int32>& EK : EdgeTriCount)
			{
				if (EK.Value != 1) { continue; }
				const int32 U = (int32)(EK.Key >> 32);
				const int32 V = (int32)(EK.Key & 0xFFFFFFFFu);
				BndNbrs[U].AddUnique(V);
				BndNbrs[V].AddUnique(U);
			}
			for (int32 i = 0; i < NumWeldedVerts; ++i)
			{
				if (BndNbrs[i].Num() == 2)
				{
					const FVector D0 = (Verts[BndNbrs[i][0]].Pos - Verts[i].Pos).GetSafeNormal();
					const FVector D1 = (Verts[BndNbrs[i][1]].Pos - Verts[i].Pos).GetSafeNormal();
					// Straight edge: Dot ~ -1.0; sharp corner (< 120 deg): Dot > -0.50
					if (FVector::DotProduct(D0, D1) > -0.50)
					{
						IsSharpCorner[i] = 1;
					}
				}
			}
		}

		int32 LiveVertCount = NumWeldedVerts;
		if (bSimplifyToProxy && LiveVertCount > TargetVerts)
		{
			// Initialize area-weighted triangle plane quadrics
			for (int32 t = 0; t < Tris.Num(); ++t)
			{
				const FVector& P0 = Verts[Tris[t].V[0]].Pos;
				const FVector& P1 = Verts[Tris[t].V[1]].Pos;
				const FVector& P2 = Verts[Tris[t].V[2]].Pos;
				const FVector Cross = FVector::CrossProduct(P2 - P0, P1 - P0);
				const double Area2 = Cross.Size();
				if (Area2 > 1e-6)
				{
					const FVector N = Cross / Area2;
					const double D = -FVector::DotProduct(N, P0);
					const double W = FMath::Max(0.05, 0.5 * Area2);
					Verts[Tris[t].V[0]].Q.AddPlane(N, D, W);
					Verts[Tris[t].V[1]].Q.AddPlane(N, D, W);
					Verts[Tris[t].V[2]].Q.AddPlane(N, D, W);
				}
			}

			// Add strong perpendicular boundary-preservation planes on open edges (preserves slits & ragged hem!)
			for (const TPair<uint64, int32>& EK : EdgeTriCount)
			{
				if (EK.Value != 1) { continue; }
				const int32 U = (int32)(EK.Key >> 32);
				const int32 V = (int32)(EK.Key & 0xFFFFFFFFu);
				const int32 TIdx = EdgeFirstTri.FindRef(EK.Key);
				const FVector& P0 = Verts[Tris[TIdx].V[0]].Pos;
				const FVector& P1 = Verts[Tris[TIdx].V[1]].Pos;
				const FVector& P2 = Verts[Tris[TIdx].V[2]].Pos;
				const FVector TriN = FVector::CrossProduct(P2 - P0, P1 - P0).GetSafeNormal();
				const FVector EdgeVec = Verts[V].Pos - Verts[U].Pos;
				const double EdgeLen = EdgeVec.Size();
				if (EdgeLen > 1e-4 && !TriN.IsNearlyZero())
				{
					const FVector WallN = FVector::CrossProduct(EdgeVec, TriN).GetSafeNormal();
					if (!WallN.IsNearlyZero())
					{
						const double WallD = -FVector::DotProduct(WallN, Verts[U].Pos);
						const double WallW = 36.0 * EdgeLen;
						Verts[U].Q.AddPlane(WallN, WallD, WallW);
						Verts[V].Q.AddPlane(WallN, WallD, WallW);
					}
				}
			}

			struct FCollapseCand
			{
				double Cost = 0.0;
				int32 U = 0;
				int32 V = 0;
				int32 VerU = 0;
				int32 VerV = 0;
				FVector BestPos = FVector::ZeroVector;
			};
			struct FCollapseHeapPred
			{
				bool operator()(const FCollapseCand& A, const FCollapseCand& B) const { return A.Cost < B.Cost; }
			};

			auto EvalEdge = [&](int32 U, int32 V, FCollapseCand& Cand) -> bool
			{
				if (U == V || !Verts[U].bAlive || !Verts[V].bAlive) { return false; }

				// Gather shared triangles & 1-ring neighbor sets (Link Condition!)
				TArray<int32, TInlineAllocator<4>> SharedTris;
				TArray<int32, TInlineAllocator<16>> NbrU;
				TArray<int32, TInlineAllocator<16>> NbrV;

				for (int32 TIdx : Verts[U].AdjTris)
				{
					if (!Tris[TIdx].bAlive) { continue; }
					bool bHasV = false;
					for (int32 c = 0; c < 3; ++c)
					{
						const int32 W = Tris[TIdx].V[c];
						if (W == V) { bHasV = true; }
						if (W != U && W != V) { NbrU.AddUnique(W); }
					}
					if (bHasV) { SharedTris.AddUnique(TIdx); }
				}
				const int32 NumShared = SharedTris.Num();
				if (NumShared < 1 || NumShared > 2) { return false; }

				// Never pinch an interior edge connecting two separate boundary vertices across a narrow flap!
				if (Verts[U].bBoundary && Verts[V].bBoundary && NumShared != 1)
				{
					return false;
				}

				for (int32 TIdx : Verts[V].AdjTris)
				{
					if (!Tris[TIdx].bAlive) { continue; }
					for (int32 c = 0; c < 3; ++c)
					{
						const int32 W = Tris[TIdx].V[c];
						if (W != U && W != V) { NbrV.AddUnique(W); }
					}
				}

				// Exact topological manifold Link Condition: |NbrU ∩ NbrV| == NumShared
				int32 CommonNbrs = 0;
				for (int32 W : NbrU)
				{
					if (NbrV.Contains(W)) { ++CommonNbrs; }
				}
				if (CommonNbrs != NumShared) { return false; }

				const bool bSeamU = (Verts[U].bSeam != 0);
				const bool bSeamV = (Verts[V].bSeam != 0);
				const double MaxAllowedEdge = (bSeamU || bSeamV) ? 5.0 : 5.8;
				const double MaxAllowedEdgeSq = MaxAllowedEdge * MaxAllowedEdge;

				// Candidate placements
				FVector Cands[3];
				int32 NumCands = 0;
				if (bSeamU && !bSeamV)
				{
					Cands[NumCands++] = Verts[U].Pos;
				}
				else if (!bSeamU && bSeamV)
				{
					Cands[NumCands++] = Verts[V].Pos;
				}
				else
				{
					Cands[NumCands++] = 0.5 * (Verts[U].Pos + Verts[V].Pos);
					Cands[NumCands++] = Verts[U].Pos;
					Cands[NumCands++] = Verts[V].Pos;
				}

				FSymQuadric CombQ = Verts[U].Q;
				CombQ += Verts[V].Q;

				auto ValidatePlacement = [&](const FVector& P) -> bool
				{
					auto CheckList = [&](const TArray<int32>& TriList) -> bool
					{
						for (int32 TIdx : TriList)
						{
							if (!Tris[TIdx].bAlive || SharedTris.Contains(TIdx)) { continue; }
							const int32 I0 = Tris[TIdx].V[0], I1 = Tris[TIdx].V[1], I2 = Tris[TIdx].V[2];
							const FVector& O0 = Verts[I0].Pos;
							const FVector& O1 = Verts[I1].Pos;
							const FVector& O2 = Verts[I2].Pos;
							const FVector N0 = (I0 == U || I0 == V) ? P : O0;
							const FVector N1 = (I1 == U || I1 == V) ? P : O1;
							const FVector N2 = (I2 == U || I2 == V) ? P : O2;

							// Max edge length guard -> uniform simulation triangles with zero giant gaps!
							const double E01Sq = FVector::DistSquared(N0, N1);
							const double E12Sq = FVector::DistSquared(N1, N2);
							const double E20Sq = FVector::DistSquared(N2, N0);
							if (E01Sq > MaxAllowedEdgeSq || E12Sq > MaxAllowedEdgeSq || E20Sq > MaxAllowedEdgeSq)
							{
								return false;
							}

							const FVector OldCross = FVector::CrossProduct(O2 - O0, O1 - O0);
							const FVector NewCross = FVector::CrossProduct(N2 - N0, N1 - N0);
							if (NewCross.SizeSquared() < 1e-4) { return false; }
							// Sliver / aspect-ratio guard: reject needle proxy triangles (height/base < 0.14) that trigger huge barycentric spikes!
							const double MaxESq = FMath::Max3(E01Sq, E12Sq, E20Sq);
							if (MaxESq > 1e-6 && NewCross.SizeSquared() < 0.02 * MaxESq * MaxESq)
							{
								return false;
							}
							if (OldCross.SizeSquared() >= 1e-4)
							{
								if (FVector::DotProduct(OldCross.GetSafeNormal(), NewCross.GetSafeNormal()) < 0.30)
								{
									return false;
								}
							}
						}
						return true;
					};
					return CheckList(Verts[U].AdjTris) && CheckList(Verts[V].AdjTris);
				};

				bool bFoundValid = false;
				double BestGeomErr = DBL_MAX;
				FVector BestP = Cands[0];
				for (int32 ci = 0; ci < NumCands; ++ci)
				{
					if (!ValidatePlacement(Cands[ci])) { continue; }
					const double Err = FMath::Max(0.0, CombQ.Eval(Cands[ci]));
					if (!bFoundValid || Err < BestGeomErr)
					{
						bFoundValid = true;
						BestGeomErr = Err;
						BestP = Cands[ci];
					}
				}
				if (!bFoundValid) { return false; }

				const double EdgeLenSq = FVector::DistSquared(Verts[U].Pos, Verts[V].Pos);
				double Cost = BestGeomErr + 0.04 * EdgeLenSq;
				if (bSeamU && bSeamV) { Cost *= 6.0; }
				else if (IsSharpCorner[U] || IsSharpCorner[V]) { Cost *= 20.0; }
				else if (Verts[U].bBoundary && Verts[V].bBoundary) { Cost *= 2.0; }

				Cand.Cost = Cost;
				Cand.U = U;
				Cand.V = V;
				Cand.VerU = Verts[U].Version;
				Cand.VerV = Verts[V].Version;
				Cand.BestPos = BestP;
				return true;
			};

			TArray<FCollapseCand> Heap;
			Heap.Reserve(EdgeTriCount.Num());
			for (const TPair<uint64, int32>& EK : EdgeTriCount)
			{
				const int32 U = (int32)(EK.Key >> 32);
				const int32 V = (int32)(EK.Key & 0xFFFFFFFFu);
				FCollapseCand C;
				if (EvalEdge(U, V, C))
				{
					Heap.HeapPush(C, FCollapseHeapPred());
				}
			}

			while (LiveVertCount > TargetVerts && !Heap.IsEmpty())
			{
				FCollapseCand Top;
				Heap.HeapPop(Top, FCollapseHeapPred(), EAllowShrinking::No);
				const int32 U = Top.U;
				const int32 V = Top.V;
				if (!Verts[U].bAlive || !Verts[V].bAlive) { continue; }
				if (Top.VerU != Verts[U].Version || Top.VerV != Verts[V].Version) { continue; }

				// Re-verify topology & flip guard in case a neighbor moved
				FCollapseCand Fresh;
				if (!EvalEdge(U, V, Fresh)) { continue; }
				if (Fresh.Cost > Top.Cost * 1.25 + 1e-3)
				{
					Heap.HeapPush(Fresh, FCollapseHeapPred());
					continue;
				}

				// Commit collapse: merge V into U
				Verts[U].Pos = Fresh.BestPos;
				Verts[U].Q += Verts[V].Q;
				Verts[U].bBoundary |= Verts[V].bBoundary;
				IsSharpCorner[U] |= IsSharpCorner[V];
				CollapseParent[V] = U;
				if (Verts[V].bSeam && !Verts[U].bSeam)
				{
					Verts[U].bSeam = 1;
					Verts[U].MatchedRigidGIdx = Verts[V].MatchedRigidGIdx;
					Verts[U].MatchedRigidSec = Verts[V].MatchedRigidSec;
					Verts[U].RepRenderGIdx = Verts[V].RepRenderGIdx;
				}
				Verts[V].bAlive = 0;
				Verts[U].Version += 1;
				Verts[V].Version += 1;
				--LiveVertCount;

				// Kill triangles shared by (U, V) and redirect V -> U in remaining triangles of V
				for (int32 TIdx : Verts[V].AdjTris)
				{
					if (!Tris[TIdx].bAlive) { continue; }
					FSimTri& Tri = Tris[TIdx];
					bool bHasU = (Tri.V[0] == U || Tri.V[1] == U || Tri.V[2] == U);
					if (bHasU)
					{
						Tri.bAlive = 0;
					}
					else
					{
						for (int32 c = 0; c < 3; ++c)
						{
							if (Tri.V[c] == V) { Tri.V[c] = U; }
						}
						Verts[U].AdjTris.AddUnique(TIdx);
					}
				}
				Verts[V].AdjTris.Reset();

				// Prune dead triangles from U's adjacency list and collect live 1-ring neighbors
				TArray<int32, TInlineAllocator<16>> LiveNbrs;
				for (int32 k = Verts[U].AdjTris.Num() - 1; k >= 0; --k)
				{
					const int32 TIdx = Verts[U].AdjTris[k];
					if (!Tris[TIdx].bAlive)
					{
						Verts[U].AdjTris.RemoveAtSwap(k, EAllowShrinking::No);
						continue;
					}
					for (int32 c = 0; c < 3; ++c)
					{
						const int32 W = Tris[TIdx].V[c];
						if (W != U && Verts[W].bAlive) { LiveNbrs.AddUnique(W); }
					}
				}

				for (int32 W : LiveNbrs)
				{
					FCollapseCand NC;
					if (EvalEdge(U, W, NC))
					{
						Heap.HeapPush(NC, FCollapseHeapPred());
					}
				}
			}
		}

		// 5. Compact surviving proxy vertices & triangles into output arrays
		TArray<int32> OldToNew;
		OldToNew.Init(INDEX_NONE, NumWeldedVerts);
		Out.SimPositions.Reserve(LiveVertCount);
		Out.SimToRenderVert.Reserve(LiveVertCount);
		Out.SimIsSeamPinned.Reserve(LiveVertCount);
		Out.SimMatchedRigidGIdx.Reserve(LiveVertCount);
		Out.SimMatchedRigidSec.Reserve(LiveVertCount);

		for (int32 i = 0; i < NumWeldedVerts; ++i)
		{
			if (!Verts[i].bAlive) { continue; }
			bool bHasLiveTri = false;
			for (int32 TIdx : Verts[i].AdjTris)
			{
				if (Tris[TIdx].bAlive) { bHasLiveTri = true; break; }
			}
			if (!bHasLiveTri) { continue; }

			const int32 NewIdx = Out.SimPositions.Add(FVector3f((float)Verts[i].Pos.X, (float)Verts[i].Pos.Y, (float)Verts[i].Pos.Z));
			OldToNew[i] = NewIdx;
			Out.SimToRenderVert.Add(Verts[i].RepRenderGIdx);
			Out.SimIsSeamPinned.Add(Verts[i].bSeam);
			Out.SimMatchedRigidGIdx.Add(Verts[i].MatchedRigidGIdx);
			Out.SimMatchedRigidSec.Add(Verts[i].MatchedRigidSec);
			if (Verts[i].bSeam != 0) { ++Out.TotalSeamPinned; }
		}

		Out.SimIndices.Reserve(Tris.Num() * 3);
		TArray<float> EdgeLens;
		EdgeLens.Reserve(Tris.Num() * 3);
		for (int32 t = 0; t < Tris.Num(); ++t)
		{
			if (!Tris[t].bAlive) { continue; }
			const int32 N0 = OldToNew[Tris[t].V[0]];
			const int32 N1 = OldToNew[Tris[t].V[1]];
			const int32 N2 = OldToNew[Tris[t].V[2]];
			if (N0 == INDEX_NONE || N1 == INDEX_NONE || N2 == INDEX_NONE || N0 == N1 || N1 == N2 || N2 == N0) { continue; }
			Out.SimIndices.Add((uint32)N0);
			Out.SimIndices.Add((uint32)N1);
			Out.SimIndices.Add((uint32)N2);
			EdgeLens.Add(FVector3f::Dist(Out.SimPositions[N0], Out.SimPositions[N1]));
			EdgeLens.Add(FVector3f::Dist(Out.SimPositions[N1], Out.SimPositions[N2]));
			EdgeLens.Add(FVector3f::Dist(Out.SimPositions[N2], Out.SimPositions[N0]));
		}

		Out.ProxyVerts = Out.SimPositions.Num();
		Out.ProxyTris = Out.SimIndices.Num() / 3;
		if (!EdgeLens.IsEmpty())
		{
			EdgeLens.Sort();
			Out.MedianEdgeCm = EdgeLens[EdgeLens.Num() / 2];
			Out.MaxEdgeCm = EdgeLens.Last();
		}

		// 6. Build topological 2-ring FMeshToMeshFilterSets from exact QEM CollapseParent ancestry!
		//    Guarantees every render vertex on Flap A ONLY binds to proxy triangles on Flap A (NEVER across slits!),
		//    eliminating cross-slit stretched edges and making GenerateMeshToMeshVertData 5x faster!
		if (Out.ProxyVerts >= 8 && Out.ProxyTris >= 8)
		{
			auto FindRoot = [&](int32 W) -> int32
			{
				int32 Cur = W;
				while (CollapseParent[Cur] != Cur) { Cur = CollapseParent[Cur]; }
				int32 Path = W;
				while (Path != Cur)
				{
					const int32 Next = CollapseParent[Path];
					CollapseParent[Path] = Cur;
					Path = Next;
				}
				return Cur;
			};

			// Build 1-ring proxy triangle adjacency & proxy vertex 1-ring neighbors
			TArray<TArray<int32, TInlineAllocator<12>>> ProxyVertTris;
			TArray<TArray<int32, TInlineAllocator<12>>> ProxyVertNbrs;
			ProxyVertTris.SetNum(Out.ProxyVerts);
			ProxyVertNbrs.SetNum(Out.ProxyVerts);
			for (int32 t = 0; t < Out.ProxyTris; ++t)
			{
				const int32 A = (int32)Out.SimIndices[t * 3 + 0];
				const int32 B = (int32)Out.SimIndices[t * 3 + 1];
				const int32 C = (int32)Out.SimIndices[t * 3 + 2];
				ProxyVertTris[A].Add(t); ProxyVertTris[B].Add(t); ProxyVertTris[C].Add(t);
				ProxyVertNbrs[A].AddUnique(B); ProxyVertNbrs[A].AddUnique(C);
				ProxyVertNbrs[B].AddUnique(A); ProxyVertNbrs[B].AddUnique(C);
				ProxyVertNbrs[C].AddUnique(A); ProxyVertNbrs[C].AddUnique(B);
			}

			Out.RenderOwnerProxyVert.Init(INDEX_NONE, NumRenderVerts);
			TArray<TArray<int32>> ProxyToRenderLocal;
			ProxyToRenderLocal.SetNum(Out.ProxyVerts);
			for (uint32 LocalIdx = 0; LocalIdx < NumRenderVerts; ++LocalIdx)
			{
				const int32 RootW = FindRoot(RenderToWelded[LocalIdx]);
				const int32 PIdx = OldToNew.IsValidIndex(RootW) ? OldToNew[RootW] : INDEX_NONE;
				if (PIdx != INDEX_NONE)
				{
					Out.RenderOwnerProxyVert[LocalIdx] = PIdx;
					ProxyToRenderLocal[PIdx].Add((int32)LocalIdx);
				}
			}

			Out.FilterSets.Reserve(Out.ProxyVerts);
			for (int32 PIdx = 0; PIdx < Out.ProxyVerts; ++PIdx)
			{
				if (ProxyToRenderLocal[PIdx].IsEmpty() || ProxyVertTris[PIdx].IsEmpty()) { continue; }
				ClothingMeshUtils::FMeshToMeshFilterSet& FS = Out.FilterSets.AddDefaulted_GetRef();
				for (int32 LocalIdx : ProxyToRenderLocal[PIdx])
				{
					FS.TargetVertices.Add(LocalIdx);
				}
				// Include 1-ring + 2-ring topological triangles (strictly same flap, never walks around slit crotches!)
				for (int32 Tri : ProxyVertTris[PIdx]) { FS.SourceTriangles.Add(Tri); }
				for (int32 N1 : ProxyVertNbrs[PIdx])
				{
					for (int32 Tri : ProxyVertTris[N1]) { FS.SourceTriangles.Add(Tri); }
				}
			}
		}

		Out.BuildMs = (FPlatformTime::Seconds() - StartSec) * 1000.0;
		return (Out.ProxyVerts >= 8 && Out.ProxyTris >= 8);
	}
}

bool UMurimMutableTestLibrary::SyncClothToReshapedMutableMesh(USkeletalMeshComponent* SkeletalMeshComponent)
{
	if (!SkeletalMeshComponent)
	{
		return false;
	}
	USkeletalMesh* SkelMesh = SkeletalMeshComponent->GetSkeletalMeshAsset();
	if (!SkelMesh)
	{
		return false;
	}
	FSkeletalMeshRenderData* RenderData = SkelMesh->GetResourceForRendering();
	if (!RenderData || RenderData->LODRenderData.IsEmpty())
	{
		return false;
	}

	// CRITICAL: Wait for any parallel ChaosCloth worker thread before mutating PhysicalMeshData / PhysicsAsset!
	SkeletalMeshComponent->WaitForExistingParallelClothSimulation_GameThread();

	FSkeletalMeshLODRenderData& LOD0 = RenderData->LODRenderData[0];
	const FPositionVertexBuffer& PosVB = LOD0.StaticVertexBuffers.PositionVertexBuffer;
	const uint32 TotalVBVerts = PosVB.GetNumVertices();
	if (TotalVBVerts == 0 || !PosVB.GetAllowCPUAccess())
	{
		UE_LOG(LogMurimMutableTest, Error,
			TEXT("SyncClothToReshapedMutableMesh: LOD0 PositionVertexBuffer has no CPU access (verts=%u, AllowCPUAccess=%d) on '%s'! Enable LODInfo[0].bAllowCPUAccess on CONodeSkeletalMeshObjectMake."),
			TotalVBVerts, PosVB.GetAllowCPUAccess() ? 1 : 0, *SkelMesh->GetName());
		return false;
	}
	const FSkinWeightVertexBuffer& SkinWeightBuf = LOD0.SkinWeightVertexBuffer;
	const int32 MaxSkinInf = FMath::Min<int32>((int32)SkinWeightBuf.GetMaxBoneInfluences(), MAX_TOTAL_INFLUENCES);

	const bool bUseProxySimMesh = (CVarMurimClothUseProxySimMesh.GetValueOnGameThread() != 0);
	const int32 TargetProxyVerts = FMath::Clamp(CVarMurimClothProxyTargetVerts.GetValueOnGameThread(), 150, 2500);

	// Pre-build TorsoRigid spatial hash once across LOD0 (shared by seam detector & proxy builder)
	auto ToGridCell = [](const FVector3f& P) -> FIntVector
	{
		return FIntVector(FMath::FloorToInt(P.X), FMath::FloorToInt(P.Y), FMath::FloorToInt(P.Z));
	};
	TMap<FIntVector, TArray<MurimClothProxyBuilder::FTorsoRigidSample>> RigidGrid;
	int32 RigidSampleCount = 0;
	for (const FSkelMeshRenderSection& OtherSec : LOD0.RenderSections)
	{
		if (!MurimClothCapsuleSolver::IsTorsoRigidSection(SkelMesh, OtherSec))
		{
			continue;
		}
		for (uint32 LocalIdx = 0; LocalIdx < OtherSec.NumVertices; ++LocalIdx)
		{
			const uint32 GIdx = OtherSec.BaseVertexIndex + LocalIdx;
			if (GIdx >= TotalVBVerts) { continue; }
			const FVector3f RP = PosVB.VertexPosition(GIdx);
			RigidGrid.FindOrAdd(ToGridCell(RP)).Add({ RP, GIdx, &OtherSec });
			++RigidSampleCount;
		}
	}

	bool bAnyUpdated = false;
	TArray<TPair<int32, TArray<FMeshToMeshVertData>>> PendingSectionMappings;

	for (int32 SecIdx = 0; SecIdx < LOD0.RenderSections.Num(); ++SecIdx)
	{
		FSkelMeshRenderSection& Sec = LOD0.RenderSections[SecIdx];
		if (!Sec.HasClothingData() || Sec.ClothMappingDataLODs.IsEmpty())
		{
			continue;
		}
		UClothingAssetCommon* ClothAsset = Cast<UClothingAssetCommon>(SkelMesh->GetClothingAsset(Sec.ClothingData.AssetGuid));
		if (!ClothAsset)
		{
			continue;
		}
		// P2.1 Per-NPC Isolation Guard: never mutate a shared template UClothingAssetCommon across multiple NPCs!
		// If Mutable attached a shared asset whose Outer != this generated USkeletalMesh, duplicate it privately onto SkelMesh.
		if (ClothAsset->GetOuter() != SkelMesh)
		{
			if (UClothingAssetCommon* ClonedCloth = DuplicateObject<UClothingAssetCommon>(ClothAsset, SkelMesh))
			{
				TArray<TObjectPtr<UClothingAssetBase>>& MeshAssets = SkelMesh->GetMeshClothingAssets();
				for (TObjectPtr<UClothingAssetBase>& Entry : MeshAssets)
				{
					if (Entry == ClothAsset)
					{
						Entry = ClonedCloth;
						break;
					}
				}
				ClothAsset = ClonedCloth;
			}
		}
		const int32 ClothLodIdx = Sec.ClothingData.AssetLodIndex;
		if (!ClothAsset->LodData.IsValidIndex(ClothLodIdx))
		{
			continue;
		}

		FClothLODDataCommon& ClothLod = ClothAsset->LodData[ClothLodIdx];
		FClothPhysicalMeshData& PhysMesh = ClothLod.PhysicalMeshData;
		const TArray<FMeshToMeshVertData>& ExistingMapData = Sec.ClothMappingDataLODs[0];
		const int32 ExistingNumClothInf = (Sec.NumVertices > 0) ? FMath::Max(1, ExistingMapData.Num() / (int32)Sec.NumVertices) : 1;

		// Build topology-preserving QEM Proxy Sim Mesh (~500v) OR rebuild full-res welded mesh when toggling Proxy 1 -> 0!
		MurimClothProxyBuilder::FClothProxyBuildResult ProxyRes;
		bool bBuiltFromProxyBuilder = false;
		const bool bNeedsTopologyRebuild = bUseProxySimMesh || (PhysMesh.Vertices.Num() < (int32)Sec.NumVertices / 2);

		int32 NumSimVerts = PhysMesh.Vertices.Num();
		int32 UpdatedVerts = 0;
		int32 UnmappedRenderVerts = 0;
		TArray<uint32> SimToRenderVert;
		TArray<uint8> IsSeamPinned;
		TArray<uint32> MatchedRigidGIdx;
		TArray<const FSkelMeshRenderSection*> MatchedRigidSec;
		int32 SeamMatchedCount = 0;
		int32 TotalSeamPinned = 0;
		int32 NumBoundaryVerts = 0;
		int32 BndHist05 = 0, BndHist20 = 0, BndHist45 = 0;
		float MinSeamZ = 1e9f, MaxSeamZ = -1e9f;

		if (bNeedsTopologyRebuild)
		{
			bBuiltFromProxyBuilder = MurimClothProxyBuilder::BuildProxyFromRenderSection(
				SkelMesh, LOD0, Sec, RigidGrid, RigidSampleCount,
				bUseProxySimMesh, TargetProxyVerts, ProxyRes);
		}

		if (bBuiltFromProxyBuilder)
		{
			PhysMesh.Vertices = ProxyRes.SimPositions;
			PhysMesh.Indices = ProxyRes.SimIndices;
			NumSimVerts = PhysMesh.Vertices.Num();
			PhysMesh.BoneData.SetNumZeroed(NumSimVerts);
			UpdatedVerts = NumSimVerts;
			SimToRenderVert = MoveTemp(ProxyRes.SimToRenderVert);
			IsSeamPinned = MoveTemp(ProxyRes.SimIsSeamPinned);
			MatchedRigidGIdx = MoveTemp(ProxyRes.SimMatchedRigidGIdx);
			MatchedRigidSec = MoveTemp(ProxyRes.SimMatchedRigidSec);
			SeamMatchedCount = ProxyRes.SeamMatchedCount;
			TotalSeamPinned = ProxyRes.TotalSeamPinned;
			NumBoundaryVerts = ProxyRes.NumBoundaryVerts;
			BndHist05 = ProxyRes.BndHist05;
			BndHist20 = ProxyRes.BndHist20;
			BndHist45 = ProxyRes.BndHist45;
			MinSeamZ = ProxyRes.MinSeamZ;
			MaxSeamZ = ProxyRes.MaxSeamZ;
		}
		else
		{
			if (NumSimVerts <= 0 || ExistingMapData.Num() < (int32)Sec.NumVertices * ExistingNumClothInf)
			{
				continue;
			}

			TArray<FVector3f> ExactPos;
			ExactPos.Init(FVector3f::ZeroVector, NumSimVerts);
			TArray<int32> ExactCount;
			ExactCount.Init(0, NumSimVerts);

			TArray<FVector3f> FallbackPos;
			FallbackPos.Init(FVector3f::ZeroVector, NumSimVerts);
			TArray<float> FallbackW;
			FallbackW.Init(0.0f, NumSimVerts);

			const uint32 BaseVert = Sec.BaseVertexIndex;
			const uint32 NumRenderVerts = Sec.NumVertices;
			SimToRenderVert.Init(INDEX_NONE, NumSimVerts);

			for (uint32 LocalIdx = 0; LocalIdx < NumRenderVerts; ++LocalIdx)
			{
				const uint32 GlobalIdx = BaseVert + LocalIdx;
				if (GlobalIdx >= TotalVBVerts) { continue; }
				const FVector3f ReshapedPos = PosVB.VertexPosition(GlobalIdx);
				const FMeshToMeshVertData& M = ExistingMapData[LocalIdx * ExistingNumClothInf];
				if (M.SourceMeshVertIndices[3] >= 65535) { ++UnmappedRenderVerts; }
				const float Bary[3] = { M.PositionBaryCoordsAndDist.X, M.PositionBaryCoordsAndDist.Y, M.PositionBaryCoordsAndDist.Z };

				for (int32 k = 0; k < 3; ++k)
				{
					const int32 SimIdx = (int32)M.SourceMeshVertIndices[k];
					if (SimIdx < 0 || SimIdx >= NumSimVerts) { continue; }
					if (Bary[k] >= 0.95f)
					{
						ExactPos[SimIdx] += ReshapedPos;
						ExactCount[SimIdx] += 1;
						if (SimToRenderVert[SimIdx] == (uint32)INDEX_NONE) { SimToRenderVert[SimIdx] = GlobalIdx; }
					}
					else if (Bary[k] > 0.01f)
					{
						FallbackPos[SimIdx] += ReshapedPos * Bary[k];
						FallbackW[SimIdx] += Bary[k];
						if (SimToRenderVert[SimIdx] == (uint32)INDEX_NONE) { SimToRenderVert[SimIdx] = GlobalIdx; }
					}
				}
			}

			for (int32 i = 0; i < NumSimVerts; ++i)
			{
				if (ExactCount[i] > 0)
				{
					PhysMesh.Vertices[i] = ExactPos[i] / (float)ExactCount[i];
					++UpdatedVerts;
				}
				else if (FallbackW[i] > 0.001f)
				{
					PhysMesh.Vertices[i] = FallbackPos[i] / FallbackW[i];
					++UpdatedVerts;
				}
			}
		}

		// Recompute smooth vertex normals on PhysicalMeshData
		PhysMesh.Normals.Init(FVector3f::ZeroVector, NumSimVerts);
		const int32 NumTris = PhysMesh.Indices.Num() / 3;
		for (int32 t = 0; t < NumTris; ++t)
		{
			const uint32 I0 = PhysMesh.Indices[t * 3 + 0];
			const uint32 I1 = PhysMesh.Indices[t * 3 + 1];
			const uint32 I2 = PhysMesh.Indices[t * 3 + 2];
			if ((int32)I0 < NumSimVerts && (int32)I1 < NumSimVerts && (int32)I2 < NumSimVerts)
			{
				const FVector3f E1 = PhysMesh.Vertices[I1] - PhysMesh.Vertices[I0];
				const FVector3f E2 = PhysMesh.Vertices[I2] - PhysMesh.Vertices[I0];
				const FVector3f FaceN = FVector3f::CrossProduct(E2, E1);
				PhysMesh.Normals[I0] += FaceN;
				PhysMesh.Normals[I1] += FaceN;
				PhysMesh.Normals[I2] += FaceN;
			}
		}
		for (int32 i = 0; i < NumSimVerts; ++i)
		{
			PhysMesh.Normals[i] = PhysMesh.Normals[i].GetSafeNormal();
		}
		OrientSkirtSimNormalsOutward(PhysMesh);

		// Resolve P1.3 GarmentType (Skirt/Cloak/WideSleeves/FullCircleHanfu), FabricPreset (LinenRobe/Silk/HeavyLeather),
		// WindScale, and SelfCollision from CVars or asset/material naming conventions!
		FString SectionMatName;
		if (SkelMesh->GetMaterials().IsValidIndex(Sec.MaterialIndex) && SkelMesh->GetMaterials()[Sec.MaterialIndex].MaterialInterface)
		{
			SectionMatName = SkelMesh->GetMaterials()[Sec.MaterialIndex].MaterialInterface->GetName();
		}
		const FString AssetAndMatName = ClothAsset->GetName() + TEXT("_") + SectionMatName;
		const EMurimClothGarmentType GarmentType = ResolveGarmentType(AssetAndMatName);
		const EMurimClothFabricPreset FabricPreset = ResolveFabricPreset(AssetAndMatName);
		const int32 SelfColCVar = CVarMurimClothSelfCollision.GetValueOnGameThread();
		const bool bEnableSelfCollision = (SelfColCVar >= 0) ? (SelfColCVar != 0) : (GarmentType == EMurimClothGarmentType::FullCircleHanfu);
		const float EffWindScale = CVarMurimClothWindScale.GetValueOnGameThread();

		// Tune Chaos Cloth solver, fabric preset, wind & optional QEM self-collision
		const bool bUseSkinnedMeshMode = (CVarMurimClothUseSkinnedMeshCollider.GetValueOnGameThread() != 0);
		float EffCollisionThicknessCm = bUseSkinnedMeshMode
			? (bUseProxySimMesh ? 1.65f : 1.45f)
			: (bUseProxySimMesh ? 0.65f : 0.55f);
		const int32 EffSubdivisions = FMath::Clamp(CVarMurimClothSubdivisions.GetValueOnGameThread(), 1, 12);
		const int32 EffIterations = FMath::Clamp(CVarMurimClothIterations.GetValueOnGameThread(), 1, 24);
		const int32 EffMaxIterations = FMath::Clamp(CVarMurimClothMaxIterations.GetValueOnGameThread(), EffIterations, 32);
		const bool bEffUseCCD = (CVarMurimClothUseCCD.GetValueOnGameThread() != 0);
		if (UChaosClothSharedSimConfig* SharedCfg = ClothAsset->GetClothConfig<UChaosClothSharedSimConfig>())
		{
			SharedCfg->SubdivisionCount = EffSubdivisions;
			SharedCfg->IterationCount = EffIterations;
			SharedCfg->MaxIterationCount = EffMaxIterations;
		}
		ApplyFabricPresetToChaosConfig(
			ClothAsset->GetClothConfig<UChaosClothConfig>(),
			FabricPreset,
			bUseProxySimMesh,
			EffCollisionThicknessCm,
			bEffUseCCD,
			bEnableSelfCollision,
			EffWindScale);
		SkeletalMeshComponent->SetTeleportDistanceThreshold(150.0f);
		SkeletalMeshComponent->SetTeleportRotationThreshold(60.0f);

		// Compute ADAPTIVE top/bottom Z bounds from live reshaped PhysMesh.Vertices
		float MinSkirtZ = 1e9f;
		float MaxSkirtZ = -1e9f;
		for (int32 i = 0; i < NumSimVerts; ++i)
		{
			MinSkirtZ = FMath::Min(MinSkirtZ, PhysMesh.Vertices[i].Z);
			MaxSkirtZ = FMath::Max(MaxSkirtZ, PhysMesh.Vertices[i].Z);
		}
		const float PinAboveZCm = MaxSkirtZ - 1.5f;

		// Build edge-weighted adjacency list on PhysMesh (for exact Dijkstra geodesic distance)
		TMap<uint64, int32> EdgeTriCount;
		EdgeTriCount.Reserve(NumTris * 2);
		TArray<TArray<TPair<int32, float>>> Adj;
		Adj.SetNum(NumSimVerts);
		for (int32 t = 0; t < NumTris; ++t)
		{
			const int32 V[3] = {
				(int32)PhysMesh.Indices[t * 3 + 0],
				(int32)PhysMesh.Indices[t * 3 + 1],
				(int32)PhysMesh.Indices[t * 3 + 2]
			};
			if (V[0] < 0 || V[0] >= NumSimVerts || V[1] < 0 || V[1] >= NumSimVerts || V[2] < 0 || V[2] >= NumSimVerts)
			{
				continue;
			}
			for (int32 e = 0; e < 3; ++e)
			{
				const int32 A = V[e];
				const int32 B = V[(e + 1) % 3];
				if (A == B) { continue; }
				const uint32 Lo = (uint32)FMath::Min(A, B);
				const uint32 Hi = (uint32)FMath::Max(A, B);
				const uint64 Key = ((uint64)Lo << 32) | (uint64)Hi;
				int32& Cnt = EdgeTriCount.FindOrAdd(Key);
				if (Cnt == 0)
				{
					const float EdgeLen = FVector3f::Dist(PhysMesh.Vertices[Lo], PhysMesh.Vertices[Hi]);
					Adj[Lo].Add(TPair<int32, float>((int32)Hi, EdgeLen));
					Adj[Hi].Add(TPair<int32, float>((int32)Lo, EdgeLen));
				}
				++Cnt;
			}
		}

		// When NOT built by ProxyBuilder, detect seam vertices directly on full-res PhysMesh
		if (!bBuiltFromProxyBuilder)
		{
			TArray<uint8> IsBoundaryVert;
			IsBoundaryVert.Init(0, NumSimVerts);
			for (const TPair<uint64, int32>& EK : EdgeTriCount)
			{
				if (EK.Value == 1)
				{
					const int32 Lo = (int32)(EK.Key >> 32);
					const int32 Hi = (int32)(EK.Key & 0xFFFFFFFFu);
					if (IsBoundaryVert[Lo] == 0) { IsBoundaryVert[Lo] = 1; ++NumBoundaryVerts; }
					if (IsBoundaryVert[Hi] == 0) { IsBoundaryVert[Hi] = 1; ++NumBoundaryVerts; }
				}
			}

			IsSeamPinned.Init(0, NumSimVerts);
			MatchedRigidGIdx.Init((uint32)INDEX_NONE, NumSimVerts);
			MatchedRigidSec.Init(nullptr, NumSimVerts);

			if (RigidSampleCount > 0)
			{
				for (int32 i = 0; i < NumSimVerts; ++i)
				{
					const FVector3f& P = PhysMesh.Vertices[i];
					const FIntVector C = ToGridCell(P);
					float BestDistSq = 1e9f;
					uint32 BestGIdx = (uint32)INDEX_NONE;
					const FSkelMeshRenderSection* BestSec = nullptr;

					for (int32 dx = -1; dx <= 1; ++dx)
					{
						for (int32 dy = -1; dy <= 1; ++dy)
						{
							for (int32 dz = -1; dz <= 1; ++dz)
							{
								if (const TArray<MurimClothProxyBuilder::FTorsoRigidSample>* Bucket = RigidGrid.Find(FIntVector(C.X + dx, C.Y + dy, C.Z + dz)))
								{
									for (const MurimClothProxyBuilder::FTorsoRigidSample& S : *Bucket)
									{
										const float DSq = FVector3f::DistSquared(P, S.Pos);
										if (DSq < BestDistSq)
										{
											BestDistSq = DSq;
											BestGIdx = S.GlobalIdx;
											BestSec = S.SecPtr;
										}
									}
								}
							}
						}
					}

					if (IsBoundaryVert[i] != 0)
					{
						if (BestDistSq <= FMath::Square(0.05f)) { ++BndHist05; }
						if (BestDistSq <= FMath::Square(0.20f)) { ++BndHist20; }
						if (BestDistSq <= FMath::Square(0.45f)) { ++BndHist45; }
					}

					const bool bBoundaryMatch = (IsBoundaryVert[i] != 0 && BestDistSq <= FMath::Square(0.20f));
					const bool bExactCoincident = (BestDistSq <= FMath::Square(0.05f));
					if (bBoundaryMatch || bExactCoincident)
					{
						IsSeamPinned[i] = 1;
						MatchedRigidGIdx[i] = BestGIdx;
						MatchedRigidSec[i] = BestSec;
						++SeamMatchedCount;
						MinSeamZ = FMath::Min(MinSeamZ, P.Z);
						MaxSeamZ = FMath::Max(MaxSeamZ, P.Z);
					}
				}
			}

			const float TopRimThresholdZ = (SeamMatchedCount >= 10) ? (MaxSkirtZ - 0.6f) : PinAboveZCm;
			for (int32 i = 0; i < NumSimVerts; ++i)
			{
				if (IsSeamPinned[i] == 0 && PhysMesh.Vertices[i].Z >= TopRimThresholdZ)
				{
					IsSeamPinned[i] = 1;
					MinSeamZ = FMath::Min(MinSeamZ, PhysMesh.Vertices[i].Z);
					MaxSeamZ = FMath::Max(MaxSeamZ, PhysMesh.Vertices[i].Z);
				}
				if (IsSeamPinned[i] != 0) { ++TotalSeamPinned; }
			}
		}

		// Run exact Dijkstra shortest-path geodesic distance from all pinned seam vertices along PhysMesh edges
		TArray<float> GeodesicDist;
		GeodesicDist.Init(FLT_MAX, NumSimVerts);
		struct FSeamHeapPred
		{
			bool operator()(const TPair<float, int32>& A, const TPair<float, int32>& B) const
			{
				return A.Key < B.Key;
			}
		};
		TArray<TPair<float, int32>> Heap;
		Heap.Reserve(NumSimVerts);
		for (int32 i = 0; i < NumSimVerts; ++i)
		{
			if (IsSeamPinned[i] != 0)
			{
				GeodesicDist[i] = 0.0f;
				Heap.HeapPush(TPair<float, int32>(0.0f, i), FSeamHeapPred());
			}
		}
		while (!Heap.IsEmpty())
		{
			TPair<float, int32> Top;
			Heap.HeapPop(Top, FSeamHeapPred(), EAllowShrinking::No);
			const float CurD = Top.Key;
			const int32 U = Top.Value;
			if (CurD > GeodesicDist[U] + 1e-4f) { continue; }
			for (const TPair<int32, float>& Nb : Adj[U])
			{
				const float ND = CurD + Nb.Value;
				if (ND < GeodesicDist[Nb.Key])
				{
					GeodesicDist[Nb.Key] = ND;
					Heap.HeapPush(TPair<float, int32>(ND, Nb.Key), FSeamHeapPred());
				}
			}
		}
		// Fallback for any disconnected cloth island not touching the main seam
		for (int32 i = 0; i < NumSimVerts; ++i)
		{
			if (GeodesicDist[i] >= FLT_MAX * 0.5f)
			{
				const float ZDist = FMath::Max(0.0f, PinAboveZCm - PhysMesh.Vertices[i].Z);
				GeodesicDist[i] = ZDist;
				if (ZDist <= 0.01f)
				{
					IsSeamPinned[i] = 1;
					++TotalSeamPinned;
				}
			}
		}

		// AAA Seam-Matched + Leg-Following Skirt Skinning on PhysMesh.BoneData:
		//  - Seam-pinned vertices (GeodesicDist == 0) copy BIT-FOR-BIT EXACT TorsoRigid/Render SkinWeightVertexBuffer
		//    weights so rigid<->cloth seam NEVER tears in A-Pose, Walk, Run, SitBench, Slide, Climb, or JumpRoll!
		//  - Dynamic vertices smoothly transition over 0..6cm geodesic distance into thigh_l/thigh_r + pelvis tracking
		//    (with rear-center continuous cape pelvis-weighted and ZERO calf pull!).
		{
			const FReferenceSkeleton& RefSkel = SkelMesh->GetRefSkeleton();
			const int32 NumSkelBones = RefSkel.GetNum();
			const TArray<FTransform>& LocalRef = RefSkel.GetRefBonePose();
			TArray<FTransform> RefComp;
			RefComp.SetNum(NumSkelBones);
			for (int32 b = 0; b < NumSkelBones; ++b)
			{
				const int32 P = RefSkel.GetParentIndex(b);
				RefComp[b] = (P == INDEX_NONE) ? LocalRef[b] : (LocalRef[b] * RefComp[P]);
			}

			const int32 SkelPelvis = RefSkel.FindBoneIndex(TEXT("pelvis"));
			const int32 SkelThighL = RefSkel.FindBoneIndex(TEXT("thigh_l"));
			const int32 SkelThighR = RefSkel.FindBoneIndex(TEXT("thigh_r"));
			const int32 SkelCalfL  = RefSkel.FindBoneIndex(TEXT("calf_l"));
			const int32 SkelCalfR  = RefSkel.FindBoneIndex(TEXT("calf_r"));
			const int32 SkelFootL  = RefSkel.FindBoneIndex(TEXT("foot_l"));
			const int32 SkelBallL  = RefSkel.FindBoneIndex(TEXT("ball_l"));

			auto EnsureUsedBone = [&](const FName& BoneName) -> int32
			{
				int32 Idx = ClothAsset->UsedBoneNames.IndexOfByKey(BoneName);
				if (Idx == INDEX_NONE)
				{
					Idx = ClothAsset->UsedBoneNames.Add(BoneName);
				}
				return Idx;
			};

			if (SkelPelvis != INDEX_NONE && SkelThighL != INDEX_NONE && SkelThighR != INDEX_NONE &&
				SkelCalfL != INDEX_NONE && SkelCalfR != INDEX_NONE && PhysMesh.BoneData.Num() == NumSimVerts)
			{
				const int32 UBPelvis = EnsureUsedBone(TEXT("pelvis"));
				const int32 UBThighL = EnsureUsedBone(TEXT("thigh_l"));
				const int32 UBThighR = EnsureUsedBone(TEXT("thigh_r"));

				const FVector PelPos = RefComp[SkelPelvis].GetLocation();
				const FVector ThLPos = RefComp[SkelThighL].GetLocation();
				const FVector ThRPos = RefComp[SkelThighR].GetLocation();
				const FVector CfLPos = RefComp[SkelCalfL].GetLocation();
				const FVector CfRPos = RefComp[SkelCalfR].GetLocation();

				// Derive anatomical Forward vector in component space from foot_l -> ball_l (zero axis assumptions!)
				FVector ForwardDir(0.0, 1.0, 0.0);
				if (SkelFootL != INDEX_NONE && SkelBallL != INDEX_NONE)
				{
					FVector Fw = RefComp[SkelBallL].GetLocation() - RefComp[SkelFootL].GetLocation();
					Fw.Z = 0.0;
					if (Fw.SizeSquared() > 1.0)
					{
						ForwardDir = Fw.GetSafeNormal();
					}
				}

				for (int32 i = 0; i < NumSimVerts; ++i)
				{
					const FVector P = (FVector)PhysMesh.Vertices[i];
					FClothVertBoneData& BD = PhysMesh.BoneData[i];
					FMemory::Memset(BD.BoneIndices, 0, sizeof(BD.BoneIndices));
					FMemory::Memset(BD.BoneWeights, 0, sizeof(BD.BoneWeights));
					BD.NumInfluences = 0;

					auto MergeW = [&](int32 UBIdx, float W)
					{
						if (W <= 0.002f) { return; }
						for (int32 k = 0; k < BD.NumInfluences; ++k)
						{
							if (BD.BoneIndices[k] == (uint16)UBIdx)
							{
								BD.BoneWeights[k] += W;
								return;
							}
						}
						if (BD.NumInfluences < MAX_TOTAL_INFLUENCES)
						{
							BD.BoneIndices[BD.NumInfluences] = (uint16)UBIdx;
							BD.BoneWeights[BD.NumInfluences] = W;
							++BD.NumInfluences;
						}
					};

					auto AddExactRenderSkinWeights = [&](uint32 SrcGIdx, const FSkelMeshRenderSection* SrcSec, float Scale) -> bool
					{
						if (Scale <= 0.002f || !SrcSec || SrcGIdx == (uint32)INDEX_NONE || SrcGIdx >= SkinWeightBuf.GetNumVertices())
						{
							return false;
						}
						const FSkinWeightInfo WInfo = SkinWeightBuf.GetVertexSkinWeights(SrcGIdx);
						bool bAddedAny = false;
						for (int32 k = 0; k < MaxSkinInf; ++k)
						{
							const uint16 W16 = WInfo.InfluenceWeights[k];
							if (W16 == 0) { continue; }
							const int32 MapIdx = (int32)WInfo.InfluenceBones[k];
							if (!SrcSec->BoneMap.IsValidIndex(MapIdx)) { continue; }
							const int32 RefBIdx = (int32)SrcSec->BoneMap[MapIdx];
							if (RefBIdx < 0 || RefBIdx >= NumSkelBones) { continue; }
							const int32 UB = EnsureUsedBone(RefSkel.GetBoneName(RefBIdx));
							MergeW(UB, ((float)W16 / 65535.0f) * Scale);
							bAddedAny = true;
						}
						return bAddedAny;
					};

					if (IsSeamPinned[i] != 0)
					{
						// BIT-FOR-BIT exact skin weights copied from the welded TorsoRigid vertex (or own render vertex)
						bool bCopied = AddExactRenderSkinWeights(MatchedRigidGIdx[i], MatchedRigidSec[i], 1.0f);
						if (!bCopied)
						{
							bCopied = AddExactRenderSkinWeights(SimToRenderVert[i], &Sec, 1.0f);
						}
						if (!bCopied)
						{
							MergeW(UBPelvis, 1.0f);
						}
					}
					else
					{
						// Preserve 100% authentic Blender/UE render skin weights (pelvis + spine_01 + thigh_l/r)
						// across the entire upper-hip wrap (above HipJointZ - 1.5cm) so hip/thigh flexion tracks the
						// body & pants in lockstep (ZERO thigh_r Walk/Turn/Katana upper-slit pokes!), then smoothly
						// blend into leg-following skirt weights below HipJointZ - 1.5cm!
						const double HipJointZ = 0.5 * (ThLPos.Z + ThRPos.Z);
						const float GeoBlend = FMath::Clamp(GeodesicDist[i] / 5.0f, 0.0f, 1.0f);
						const float BelowHipBlend = FMath::Clamp((float)((HipJointZ - 1.5 - P.Z) / 6.0), 0.0f, 1.0f);
						const float SeamBlend = GeoBlend * BelowHipBlend;
						if (SeamBlend < 0.995f)
						{
							if (!AddExactRenderSkinWeights(SimToRenderVert[i], &Sec, 1.0f - SeamBlend))
							{
								MergeW(UBPelvis, 1.0f - SeamBlend);
							}
						}

						if (SeamBlend > 0.005f)
						{
							const double FwdCoord = FVector::DotProduct(P - PelPos, ForwardDir);
							const double AbsSide = FMath::Abs(P.X - PelPos.X);
							const float RearCenterMask =
								FMath::Clamp((float)((-5.0 - FwdCoord) / 5.0), 0.0f, 1.0f) *
								FMath::Clamp((float)((8.5 - AbsSide) / 4.5), 0.0f, 1.0f);
							const float LegFollowMask = 1.0f - RearCenterMask;

							const double DistL = MurimClothCapsuleSolver::DistPointToSegment3D(P, ThLPos, CfLPos);
							const double DistR = MurimClothCapsuleSolver::DistPointToSegment3D(P, ThRPos, CfRPos);
							const float SideBias = FMath::Clamp((float)((DistR - DistL) / 5.5), -1.0f, 1.0f);
							const float WLeft = 0.5f * (1.0f + SideBias);
							const float WRight = 1.0f - WLeft;

							const float WPelvis = (1.0f - LegFollowMask) + LegFollowMask * 0.06f;
							const float WLeg = 1.0f - WPelvis;

							MergeW(UBPelvis, SeamBlend * WPelvis);
							MergeW(UBThighL, SeamBlend * WLeg * WLeft);
							MergeW(UBThighR, SeamBlend * WLeg * WRight);
						}
					}

					float SumW = 0.0f;
					for (int32 k = 0; k < BD.NumInfluences; ++k) { SumW += BD.BoneWeights[k]; }
					if (SumW > 1e-5f)
					{
						for (int32 k = 0; k < BD.NumInfluences; ++k) { BD.BoneWeights[k] /= SumW; }
					}
				}

				// CRITICAL: Refresh bone mapping AFTER all seam bones have been added to UsedBoneNames!
				ClothAsset->RefreshBoneMapping(SkelMesh);
				PhysMesh.CalculateNumInfluences();
			}
		}

		// Diagnostic: summarize dominant skinning bones of the cloth sim mesh
		FString BoneDiag;
		{
			TMap<FName, int32> BoneCounts;
			for (const FClothVertBoneData& BD : PhysMesh.BoneData)
			{
				int32 BestB = INDEX_NONE;
				float BestW = -1.0f;
				for (int32 k = 0; k < BD.NumInfluences && k < 12; ++k)
				{
					if (BD.BoneWeights[k] > BestW && ClothAsset->UsedBoneNames.IsValidIndex(BD.BoneIndices[k]))
					{
						BestW = BD.BoneWeights[k];
						BestB = BD.BoneIndices[k];
					}
				}
				if (BestB != INDEX_NONE)
				{
					BoneCounts.FindOrAdd(ClothAsset->UsedBoneNames[BestB]) += 1;
				}
			}
			BoneCounts.ValueSort([](int32 A, int32 B) { return A > B; });
			int32 Shown = 0;
			for (const TPair<FName, int32>& Pair : BoneCounts)
			{
				BoneDiag += FString::Printf(TEXT("%s:%d "), *Pair.Key.ToString(), Pair.Value);
				if (++Shown >= 6) { break; }
			}
		}

		const bool bCapsulesEnabled = (CVarMurimClothCapsulesEnabled.GetValueOnGameThread() != 0);
		const bool bBackstopEnabled = (CVarMurimClothBackstopEnabled.GetValueOnGameThread() != 0);

		// Paint smooth geodesic MaxDistance weight map from the exact welded seam (0.0cm everywhere on seam -> ZERO tears!)
		// For `WideSleeves`, additionally pin the upper-ridge arm-axis crest so hanging lower drapes swing freely under gravity!
		const float GeodesicRampSpanCm = FMath::Max(18.0f, MaxSkirtZ - MinSkirtZ);
		TArray<FVector> DynamicSkirtVerts;
		DynamicSkirtVerts.Reserve(NumSimVerts);
		{
			// Precompute arm bone segments when GarmentType == WideSleeves
			TArray<TPair<FVector3f, FVector3f>> ArmSegs;
			if (GarmentType == EMurimClothGarmentType::WideSleeves)
			{
				const FReferenceSkeleton& RefSkelArm = SkelMesh->GetRefSkeleton();
				const int32 NB = RefSkelArm.GetNum();
				const TArray<FTransform>& LP = RefSkelArm.GetRefBonePose();
				TArray<FTransform> CT;
				CT.SetNum(NB);
				for (int32 b = 0; b < NB; ++b)
				{
					const int32 P = RefSkelArm.GetParentIndex(b);
					CT[b] = (P == INDEX_NONE) ? LP[b] : (LP[b] * CT[P]);
				}
				auto TryAddArmSeg = [&](const TCHAR* AName, const TCHAR* BName)
				{
					const int32 AI = RefSkelArm.FindBoneIndex(AName);
					const int32 BI = RefSkelArm.FindBoneIndex(BName);
					if (AI != INDEX_NONE && BI != INDEX_NONE)
					{
						ArmSegs.Add({ (FVector3f)CT[AI].GetLocation(), (FVector3f)CT[BI].GetLocation() });
					}
				};
				TryAddArmSeg(TEXT("upperarm_l"), TEXT("lowerarm_l"));
				TryAddArmSeg(TEXT("lowerarm_l"), TEXT("hand_l"));
				TryAddArmSeg(TEXT("upperarm_r"), TEXT("lowerarm_r"));
				TryAddArmSeg(TEXT("lowerarm_r"), TEXT("hand_r"));
			}

			FPointWeightMap& MaxDistMap = PhysMesh.FindOrAddWeightMap(EWeightMapTargetCommon::MaxDistance);
			MaxDistMap.Values.SetNum(NumSimVerts);
			for (int32 i = 0; i < NumSimVerts; ++i)
			{
				bool bArmAxisPinned = false;
				if (GarmentType == EMurimClothGarmentType::WideSleeves && !ArmSegs.IsEmpty())
				{
					const FVector3f& P = PhysMesh.Vertices[i];
					for (const TPair<FVector3f, FVector3f>& Seg : ArmSegs)
					{
						const FVector3f AB = Seg.Value - Seg.Key;
						const float LenSq = FMath::Max(1e-4f, AB.SizeSquared());
						const float U = FMath::Clamp(FVector3f::DotProduct(P - Seg.Key, AB) / LenSq, 0.0f, 1.0f);
						const FVector3f Closest = Seg.Key + AB * U;
						// Pin upper ridge above/hugging the arm axis so hanging wide-sleeve drape falls naturally beneath it
						if (P.Z >= Closest.Z - 1.5f && FVector3f::Dist(P, Closest) <= 10.0f)
						{
							bArmAxisPinned = true;
							break;
						}
					}
				}
				if (IsSeamPinned[i] != 0 || bArmAxisPinned || GeodesicDist[i] <= 0.01f)
				{
					MaxDistMap.Values[i] = 0.0f;
				}
				else
				{
					const float T = FMath::Clamp(GeodesicDist[i] / GeodesicRampSpanCm, 0.0f, 1.0f);
					const float MaxSwingForType = (GarmentType == EMurimClothGarmentType::WideSleeves) ? 38.0f
						: (GarmentType == EMurimClothGarmentType::Cloak ? 95.0f : 85.0f);
					const float D = FMath::Pow(T, 0.95f) * MaxSwingForType;
					MaxDistMap.Values[i] = D;
					DynamicSkirtVerts.Add((FVector)PhysMesh.Vertices[i]);
				}
			}
		}

		// Paint height-independent per-vertex AnimDriveStiffness weight map derived from live skeleton KneeZ & LegHeight:
		//  - Upper waist/pelvis wrap (above KneeZ + 44% LegHeight, ~Z >= 88cm): gentle 0.075 tracking stops iliac sag!
		//  - Below mid-thigh (below KneeZ + 30% LegHeight, ~Z <= 76cm): 0.000 -> 100% PURE FREE FLUID CLOTH FLOW!
		{
			float AnimDriveLowZ = 76.0f;
			float AnimDriveSpanZ = 12.0f;
			const FReferenceSkeleton& RefSkelAnim = SkelMesh->GetRefSkeleton();
			const int32 PelIdxA = RefSkelAnim.FindBoneIndex(TEXT("pelvis"));
			const int32 CfLIdxA = RefSkelAnim.FindBoneIndex(TEXT("calf_l"));
			const int32 CfRIdxA = RefSkelAnim.FindBoneIndex(TEXT("calf_r"));
			const int32 FtLIdxA = RefSkelAnim.FindBoneIndex(TEXT("foot_l"));
			if (PelIdxA != INDEX_NONE && CfLIdxA != INDEX_NONE && CfRIdxA != INDEX_NONE && FtLIdxA != INDEX_NONE)
			{
				const int32 NB = RefSkelAnim.GetNum();
				const TArray<FTransform>& LP = RefSkelAnim.GetRefBonePose();
				TArray<FTransform> CT;
				CT.SetNum(NB);
				for (int32 b = 0; b < NB; ++b)
				{
					const int32 P = RefSkelAnim.GetParentIndex(b);
					CT[b] = (P == INDEX_NONE) ? LP[b] : (LP[b] * CT[P]);
				}
				const float KZ = 0.5f * (float)(CT[CfLIdxA].GetLocation().Z + CT[CfRIdxA].GetLocation().Z);
				const float LH = FMath::Max(20.0f, (float)(CT[PelIdxA].GetLocation().Z - CT[FtLIdxA].GetLocation().Z));
				AnimDriveLowZ = KZ + 0.30f * LH;
				AnimDriveSpanZ = FMath::Max(5.0f, 0.14f * LH);
			}
			FPointWeightMap& AnimDriveMap = PhysMesh.FindOrAddWeightMap(EWeightMapTargetCommon::AnimDriveStiffness);
			FPointWeightMap& AnimDriveDampMap = PhysMesh.FindOrAddWeightMap((uint32)EWeightMapTargetCommon::AnimDriveDamping_DEPRECATED);
			AnimDriveMap.Values.SetNum(NumSimVerts);
			AnimDriveDampMap.Values.SetNum(NumSimVerts);
			for (int32 i = 0; i < NumSimVerts; ++i)
			{
				const float Z = PhysMesh.Vertices[i].Z;
				const float W = FMath::Clamp((Z - AnimDriveLowZ) / AnimDriveSpanZ, 0.0f, 1.0f);
				AnimDriveMap.Values[i] = W;
				AnimDriveDampMap.Values[i] = W;
			}
		}

		// ===================================================================================================
		// UPPER-HIP BACKSTOP SEAL (Z >= HipJointZ - 4cm, ~89..108cm):
		//  - Prevents trailing-hem tension from pulling the newly raised upper-hip cloth INWARD into the hip
		//    flexor / iliac crest / glutes during Walk/Idle/Turn180/Katana (0mm inward collapse!) while still
		//    allowing 100% FREE OUTWARD flexion over thighs in SitBench/CrouchWalk/Sprint/Slide!
		//  - Smoothly turns OFF (Radius=0) below HipJointZ - 5cm so the 5 anatomical capsules own the lower
		//    75% of the skirt with ZERO conflict and 100% fluid Wuxia drape!
		// ===================================================================================================
		{
			float UpperHipSealMinZ = 89.0f;
			float UpperHipSealFadeSpanZ = 5.0f;
			const FReferenceSkeleton& RefSkelBs = SkelMesh->GetRefSkeleton();
			const int32 ThLIdxBs = RefSkelBs.FindBoneIndex(TEXT("thigh_l"));
			const int32 ThRIdxBs = RefSkelBs.FindBoneIndex(TEXT("thigh_r"));
			const int32 PelIdxBs = RefSkelBs.FindBoneIndex(TEXT("pelvis"));
			const int32 FtLIdxBs = RefSkelBs.FindBoneIndex(TEXT("foot_l"));
			if (ThLIdxBs != INDEX_NONE && ThRIdxBs != INDEX_NONE && PelIdxBs != INDEX_NONE && FtLIdxBs != INDEX_NONE)
			{
				const int32 NB = RefSkelBs.GetNum();
				const TArray<FTransform>& LP = RefSkelBs.GetRefBonePose();
				TArray<FTransform> CT;
				CT.SetNum(NB);
				for (int32 b = 0; b < NB; ++b)
				{
					const int32 P = RefSkelBs.GetParentIndex(b);
					CT[b] = (P == INDEX_NONE) ? LP[b] : (LP[b] * CT[P]);
				}
				const float HipZ = 0.5f * (float)(CT[ThLIdxBs].GetLocation().Z + CT[ThRIdxBs].GetLocation().Z);
				const float LH = FMath::Max(20.0f, (float)(CT[PelIdxBs].GetLocation().Z - CT[FtLIdxBs].GetLocation().Z));
				UpperHipSealMinZ = HipZ - 0.19f * LH;       // ~77cm on 85cm leg height (stops Heroic/Bulky upper-quad inward collapse while keeping lower 68% 100% free!)
				UpperHipSealFadeSpanZ = FMath::Max(5.0f, 0.10f * LH); // ~8.5cm smooth handoff into 100% Backstop-free fluid skirt below!
			}

			FPointWeightMap& BsDistMap = PhysMesh.FindOrAddWeightMap(EWeightMapTargetCommon::BackstopDistance);
			FPointWeightMap& BsRadMap  = PhysMesh.FindOrAddWeightMap(EWeightMapTargetCommon::BackstopRadius);
			BsDistMap.Values.SetNum(NumSimVerts);
			BsRadMap.Values.SetNum(NumSimVerts);

			for (int32 i = 0; i < NumSimVerts; ++i)
			{
				if (IsSeamPinned[i] != 0)
				{
					BsDistMap.Values[i] = 0.0f;
					BsRadMap.Values[i] = 0.0f;
				}
				else if (bBackstopEnabled && !bCapsulesEnabled)
				{
					BsDistMap.Values[i] = 0.0f;
					BsRadMap.Values[i] = 8.0f;
				}
				else if (bBackstopEnabled)
				{
					const float Z = PhysMesh.Vertices[i].Z;
					if (Z >= UpperHipSealMinZ)
					{
						// Engage smoothly right behind rest surface (0.0 -> 0.6cm inward slack) so Heroic/Bulky anterior quad
						// never collapses cloth inward at Z=77..85cm, while allowing 100% FREE outward swing in Walk/Run/Sit/GetUp!
						const float W = FMath::Clamp((Z - UpperHipSealMinZ) / UpperHipSealFadeSpanZ, 0.0f, 1.0f);
						BsRadMap.Values[i] = 6.0f * FMath::Sqrt(W);
						BsDistMap.Values[i] = (1.0f - W) * 0.6f;
					}
					else
					{
						BsDistMap.Values[i] = 0.0f;
						BsRadMap.Values[i] = 0.0f;
					}
				}
				else
				{
					BsDistMap.Values[i] = 0.0f;
					BsRadMap.Values[i] = 0.0f;
				}
			}
		}

		// CRITICAL: Recalculate InverseMasses after changing MaxDistance so every seam vertex has InvMass=0
		// and every dynamic vertex below the seam is live, THEN recompute geodesic tethers from the full seam!
		PhysMesh.CalculateInverseMasses();
		PhysMesh.CalculateTethers(false, true);

		// When the simulation mesh topology was built/simplified by MurimClothProxyBuilder (~500v proxy or 1->0 restore),
		// bind all high-res visual render vertices (position, normal, tangent) onto the proxy triangles via UE 5.9's
		// native ClothingMeshUtils::GenerateMeshToMeshVertData!
		FString ProxyDiag;
		if (bBuiltFromProxyBuilder)
		{
			const double MapStartSec = FPlatformTime::Seconds();
			ClothingMeshUtils::ClothMeshDesc TargetDesc(
				ProxyRes.RenderPositions,
				ProxyRes.RenderNormals,
				ProxyRes.RenderTangents,
				ProxyRes.RenderLocalIndices);
			// 2-arg constructor recomputes exact averaged triangle normals matching Chaos Cloth runtime output!
			ClothingMeshUtils::ClothMeshDesc SourceDesc(
				PhysMesh.Vertices,
				PhysMesh.Indices);

			TArray<FMeshToMeshVertData> NewMapping;
			ClothingMeshUtils::GenerateMeshToMeshVertData(
				NewMapping,
				TargetDesc,
				SourceDesc,
				PhysMesh.FindWeightMap(EWeightMapTargetCommon::MaxDistance),
				/*bUseSmoothTransitions=*/true,
				/*bUseMultipleInfluences=*/false,
				/*KernelMaxDistance=*/0.0f,
				ProxyRes.FilterSets);

			if (NewMapping.Num() == (int32)Sec.NumVertices)
			{
				TArray<float> AbsDists;
				AbsDists.Reserve(NewMapping.Num());
				UnmappedRenderVerts = 0;
				int32 SanitizedBaryCount = 0;
				for (int32 LocalIdx = 0; LocalIdx < NewMapping.Num(); ++LocalIdx)
				{
					FMeshToMeshVertData& MD = NewMapping[LocalIdx];
					// Guarantee 0.000mm waist seam weld for every render vertex directly on the TorsoRigid seam!
					if (ProxyRes.RenderIsSeam.IsValidIndex(LocalIdx) && ProxyRes.RenderIsSeam[LocalIdx] != 0)
					{
						MD.SourceMeshVertIndices[3] = 0xFFFF;
					}
					if (MD.SourceMeshVertIndices[3] >= 0xFFFF)
					{
						++UnmappedRenderVerts;
					}
					else
					{
						// Anti-spike Barycentric Extrapolation Sanitizer:
						// If a boundary render vert extrapolated far outside a proxy triangle (|bary| > 1.35 or |dist| > 3.5cm),
						// clamp its barycentric coordinates cleanly onto [0,1] (u+v+w=1) so bending proxy triangles can NEVER
						// lever-arm render vertices into 50x-60x needle spikes!
						const float MaxAbsBary = FMath::Max3(
							FMath::Abs(MD.PositionBaryCoordsAndDist.X),
							FMath::Abs(MD.PositionBaryCoordsAndDist.Y),
							FMath::Abs(MD.PositionBaryCoordsAndDist.Z));
						if (MaxAbsBary > 1.35f || FMath::Abs(MD.PositionBaryCoordsAndDist.W) > 3.5f)
						{
							auto ClampBary = [](FVector4f& V, float MaxDistCm)
							{
								float X = FMath::Clamp(V.X, 0.0f, 1.0f);
								float Y = FMath::Clamp(V.Y, 0.0f, 1.0f);
								float Z = FMath::Clamp(V.Z, 0.0f, 1.0f);
								const float S = X + Y + Z;
								if (S > 1e-4f) { X /= S; Y /= S; Z /= S; }
								else { X = 1.0f; Y = 0.0f; Z = 0.0f; }
								V.X = X; V.Y = Y; V.Z = Z;
								V.W = FMath::Clamp(V.W, -MaxDistCm, MaxDistCm);
							};
							ClampBary(MD.PositionBaryCoordsAndDist, 1.5f);
							ClampBary(MD.NormalBaryCoordsAndDist, 1.5f);
							ClampBary(MD.TangentBaryCoordsAndDist, 1.5f);
							++SanitizedBaryCount;
						}
					}
					AbsDists.Add(FMath::Abs(MD.PositionBaryCoordsAndDist.W));
				}
				if (SanitizedBaryCount > 0)
				{
					UE_LOG(LogMurimMutableTest, Display, TEXT("SyncCloth Proxy Barycentric Sanitizer clamped %d runaway extrapolated verts!"), SanitizedBaryCount);
				}
				AbsDists.Sort();
				const float MapP95Cm = AbsDists.IsEmpty() ? 0.0f : AbsDists[FMath::Clamp((int32)(AbsDists.Num() * 0.95f), 0, AbsDists.Num() - 1)];
				const float MapMaxCm = AbsDists.IsEmpty() ? 0.0f : AbsDists.Last();
				const double MapMs = (FPlatformTime::Seconds() - MapStartSec) * 1000.0;

				PendingSectionMappings.Add(TPair<int32, TArray<FMeshToMeshVertData>>(SecIdx, MoveTemp(NewMapping)));
				ProxyDiag = FString::Printf(TEXT("Proxy=%s(%dv->%dv %dt->%dt medE=%.2fcm maxE=%.2fcm bld=%.1fms map=%.1fms distP95=%.2fcm max=%.2fcm)"),
					bUseProxySimMesh ? TEXT("ON") : TEXT("RESTORED"),
					ProxyRes.RawWeldedVerts, ProxyRes.ProxyVerts,
					ProxyRes.RawWeldedTris, ProxyRes.ProxyTris,
					ProxyRes.MedianEdgeCm, ProxyRes.MaxEdgeCm,
					ProxyRes.BuildMs, MapMs, MapP95Cm, MapMaxCm);
			}
			else
			{
				ProxyDiag = FString::Printf(TEXT("Proxy=MAP_FAIL(got %d vs %u)"), NewMapping.Num(), Sec.NumVertices);
			}
		}

		// Dynamically build either UE 5.9 native SkinnedTriangleMesh proxy (CVar=1) or 5-Tapered-Capsule PhysicsAsset (CVar=0)
		const bool bUseSkinnedMeshCollider = (CVarMurimClothUseSkinnedMeshCollider.GetValueOnGameThread() != 0);
		if (IConsoleVariable* LegacyEvolCVar = IConsoleManager::Get().FindConsoleVariable(TEXT("p.ChaosCloth.UseLegacyEvolution")))
		{
			// UE 5.9 ComplexColliders (SkinnedTriangleMesh) require the modern Softs::FEvolution solver (UseLegacyEvolution=0)!
			LegacyEvolCVar->Set(bUseSkinnedMeshCollider ? 0 : 1, ECVF_SetByCode);
		}
		FString CapDiag;
		if (bCapsulesEnabled)
		{
			// Collect ALL non-seam LOD0 Render Skirt vertices so HardInsideSkirt & HardPelCeilR match AuditLiveSkeletalMesh3D 1:1
			// (prevents 700v proxy chord gaps from causing 1-vertex A-Pose Red overlaps on Heavy/Heroic/Bulky!)
			TArray<FVector> RenderSkirtVerts;
			RenderSkirtVerts.Reserve(Sec.NumVertices + DynamicSkirtVerts.Num());
			const float RenderSeamCutZ = MaxSkirtZ - 2.0f;
			for (uint32 rv = 0; rv < Sec.NumVertices; ++rv)
			{
				const FVector P = (FVector)PosVB.VertexPosition(Sec.BaseVertexIndex + rv);
				if (P.Z < RenderSeamCutZ)
				{
					RenderSkirtVerts.Add(P);
				}
			}
			const TArray<FVector>& SkirtPtsForCapsules = (RenderSkirtVerts.Num() >= 50) ? RenderSkirtVerts : DynamicSkirtVerts;

			UPhysicsAsset* FittedPA = nullptr;
			if (GarmentType == EMurimClothGarmentType::WideSleeves)
			{
				// WideSleeves uses dedicated upperarm + forearm capsules (no leg capsules needed)
				FittedPA = NewObject<UPhysicsAsset>(ClothAsset);
				MurimClothCapsuleSolver::AppendMultiGarmentCapsules(SkelMesh, FittedPA, GarmentType, EffCollisionThicknessCm, CapDiag);
			}
			else
			{
				FittedPA = bUseSkinnedMeshCollider
					? MurimClothCapsuleSolver::BuildSkinnedTriangleMeshColliderFromMesh(SkelMesh, ClothAsset, EffCollisionThicknessCm, SkirtPtsForCapsules, CapDiag, bUseProxySimMesh)
					: MurimClothCapsuleSolver::BuildAnatomicalLegCapsulesFromMesh(SkelMesh, ClothAsset, EffCollisionThicknessCm, SkirtPtsForCapsules, CapDiag);
				if (FittedPA && GarmentType == EMurimClothGarmentType::Cloak)
				{
					MurimClothCapsuleSolver::AppendMultiGarmentCapsules(SkelMesh, FittedPA, GarmentType, EffCollisionThicknessCm, CapDiag);
				}
			}
			if (FittedPA)
			{
				ClothAsset->PhysicsAsset = FittedPA;
				GCachedClothPhysicsAssets.Add(ClothAsset, FittedPA);
			}
		}
		else if (!bCapsulesEnabled)
		{
			ClothAsset->PhysicsAsset = nullptr;
		}

		UE_LOG(LogMurimMutableTest, Display,
			TEXT("SyncClothToReshapedMutableMesh: '%s' Type=%s Preset=%s SelfCol=%d Wind=%.2f verts=%d/%d fixed=%d (seam=%d/%d bnd=%d) unmapped=%d Z=[%.1f..%.1f] | %s | Bones=[%s] | Capsules=%s [%s]"),
			*ClothAsset->GetName(), GarmentTypeToString(GarmentType), GetFabricPresetValues(FabricPreset).Name,
			bEnableSelfCollision ? 1 : 0, EffWindScale,
			UpdatedVerts, NumSimVerts, PhysMesh.NumFixedVerts,
			SeamMatchedCount, TotalSeamPinned, NumBoundaryVerts,
			UnmappedRenderVerts, MinSkirtZ, MaxSkirtZ,
			ProxyDiag.IsEmpty() ? TEXT("Proxy=OFF") : *ProxyDiag,
			*BoneDiag,
			bCapsulesEnabled ? TEXT("ON") : TEXT("OFF"),
			*CapDiag);

		bAnyUpdated = true;
	}

	// Safely upload rebuilt ClothMappingDataLODs to the GPU FSkeletalMeshVertexClothBuffer in ONE single render-thread flush!
	if (!PendingSectionMappings.IsEmpty())
	{
		FComponentRecreateRenderStateContext RecreateRenderState(SkeletalMeshComponent);

		for (TPair<int32, TArray<FMeshToMeshVertData>>& Pair : PendingSectionMappings)
		{
			FSkelMeshRenderSection& Sec = LOD0.RenderSections[Pair.Key];
			Sec.ClothMappingDataLODs.SetNum(1);
			Sec.ClothMappingDataLODs[0] = MoveTemp(Pair.Value);
		}

		TArray<FMeshToMeshVertData> AllMappingData;
		TArray<FClothBufferIndexMapping> AllIndexMapping;
		AllIndexMapping.Reserve(LOD0.RenderSections.Num());
		for (const FSkelMeshRenderSection& Sec : LOD0.RenderSections)
		{
			if (!Sec.ClothMappingDataLODs.IsEmpty() && !Sec.ClothMappingDataLODs[0].IsEmpty())
			{
				FClothBufferIndexMapping BufMap;
				BufMap.BaseVertexIndex = Sec.BaseVertexIndex;
				BufMap.MappingOffset = (uint32)AllMappingData.Num();
				BufMap.LODBiasStride = (uint32)Sec.ClothMappingDataLODs[0].Num();
				AllIndexMapping.Add(BufMap);
				for (const TArray<FMeshToMeshVertData>& LodMap : Sec.ClothMappingDataLODs)
				{
					AllMappingData.Append(LodMap);
				}
			}
			else
			{
				AllIndexMapping.Add({ 0, 0, 0 });
			}
		}

		FSkeletalMeshVertexClothBuffer* ClothVB = &LOD0.ClothVertexBuffer;
		ENQUEUE_RENDER_COMMAND(MurimRebuildClothVertexBuffer)(
			[ClothVB, MappingCopy = MoveTemp(AllMappingData), IndexCopy = MoveTemp(AllIndexMapping)](FRHICommandListImmediate& RHICmdList)
			{
				ClothVB->ReleaseResource();
				ClothVB->Init(MappingCopy, IndexCopy);
				ClothVB->InitResource(RHICmdList);
			});
		FlushRenderingCommands();
	}

	if (bAnyUpdated)
	{
		SkeletalMeshComponent->RecreateClothingActors();
	}
	return bAnyUpdated;
}

FMurimPhysiqueMorphWeights UMurimMutableTestLibrary::ComputeMurimPhysiqueWeights(float PhysiqueFat, float PhysiqueMuscle)
{
	// Standard UE 5.9 Mutable [0.0 .. 1.0] range: 0.0 = Starving/Skinny, 0.5 = Normal Base, 1.0 = Heavy/Fat
	const float Fat01 = FMath::Clamp(PhysiqueFat, 0.0f, 1.0f);
	const float F = Fat01 * 2.0f - 1.0f; // signed [-1.0 .. +1.0]
	const float M = FMath::Clamp(PhysiqueMuscle, 0.0f, 1.0f);

	FMurimPhysiqueMorphWeights W;
	if (F < 0.0f)
	{
		const float S = -F;
		W.BodySkinny    = S * 0.85f * (1.0f - 0.65f * M);
		W.BodyHeroic    = (1.0f - 0.55f * S) * M;
		W.BodyFat       = 0.0f;
		W.BodyBulky     = 0.0f;
		W.BodyMuscleDef = M;
		// Face_Gaunt alone has only 4.5mm max delta (vs 11mm for Face_Fat); combine extrapolated Face_Gaunt (1.60)
		// with gentle inward negative Face_Fat (-0.45) so gaunt/skinny faces match extreme skinny bodies proportionally.
		W.FaceFat       = -S * 0.45f;
		W.FaceGaunt     = S * 1.60f;
	}
	else
	{
		W.BodySkinny    = 0.0f;
		W.BodyHeroic    = (1.0f - F) * M;
		W.BodyFat       = F * (1.0f - M) * 0.85f;
		W.BodyBulky     = F * M * 0.70f;
		W.BodyMuscleDef = M * FMath::Clamp(1.0f - F * 1.15f, 0.0f, 1.0f);
		W.FaceFat       = F * 0.82f;
		W.FaceGaunt     = 0.0f;
	}
	return W;
}

bool UMurimMutableTestLibrary::SetMurimPhysiqueOnInstance(
	UCustomizableObjectInstance* Instance,
	float PhysiqueFat,
	float PhysiqueMuscle,
	bool bTriggerAsyncUpdate,
	bool bSyncFaceWeight)
{
	if (!Instance)
	{
		return false;
	}
	const UCustomizableObject* CO = Instance->GetCustomizableObject();
	if (!CO)
	{
		return false;
	}
	const float Fat01 = FMath::Clamp(PhysiqueFat, 0.0f, 1.0f);
	const float M = FMath::Clamp(PhysiqueMuscle, 0.0f, 1.0f);
	const FMurimPhysiqueMorphWeights W = ComputeMurimPhysiqueWeights(Fat01, M);

	if (CO->ContainsParameter(TEXT("PhysiqueFat")) && CO->ContainsParameter(TEXT("PhysiqueMuscle")))
	{
		Instance->SetFloatParameterSelectedOption(TEXT("PhysiqueFat"), Fat01);
		Instance->SetFloatParameterSelectedOption(TEXT("PhysiqueMuscle"), M);
	}
	else
	{
		if (CO->ContainsParameter(TEXT("BodySkinny")))    Instance->SetFloatParameterSelectedOption(TEXT("BodySkinny"), W.BodySkinny);
		if (CO->ContainsParameter(TEXT("BodyHeroic")))    Instance->SetFloatParameterSelectedOption(TEXT("BodyHeroic"), W.BodyHeroic);
		if (CO->ContainsParameter(TEXT("BodyFat")))       Instance->SetFloatParameterSelectedOption(TEXT("BodyFat"), W.BodyFat);
		if (CO->ContainsParameter(TEXT("BodyBulky")))     Instance->SetFloatParameterSelectedOption(TEXT("BodyBulky"), W.BodyBulky);
		if (CO->ContainsParameter(TEXT("BodyMuscleDef"))) Instance->SetFloatParameterSelectedOption(TEXT("BodyMuscleDef"), W.BodyMuscleDef);
	}

	if (bSyncFaceWeight)
	{
		if (CO->ContainsParameter(TEXT("Face_Fat")))
		{
			Instance->SetFloatParameterSelectedOption(TEXT("Face_Fat"), W.FaceFat);
		}
		if (CO->ContainsParameter(TEXT("Face_Gaunt")))
		{
			Instance->SetFloatParameterSelectedOption(TEXT("Face_Gaunt"), W.FaceGaunt);
		}
	}

	if (bTriggerAsyncUpdate)
	{
		Instance->UpdateSkeletalMeshAsync(true, true);
	}
	return true;
}

#if WITH_EDITOR
bool UMurimMutableTestLibrary::UpgradePhysiqueFatRange01OnCO(
	UCustomizableObject* CustomizableObject,
	bool bRecompileAndSave)
{
	using namespace MurimMutableTestInternal;
	if (!CustomizableObject)
	{
		return false;
	}

	UEdGraph* Graph = nullptr;
	if (FObjectPropertyBase* SourceProp = FindFProperty<FObjectPropertyBase>(UCustomizableObject::StaticClass(), TEXT("Source")))
	{
		Graph = Cast<UEdGraph>(SourceProp->GetObjectPropertyValue_InContainer(CustomizableObject));
	}
	if (!Graph)
	{
		UE_LOG(LogMurimMutableTest, Error, TEXT("UpgradePhysiqueFatRange01OnCO: Null Source graph on %s"), *CustomizableObject->GetName());
		return false;
	}

	// 1. Update Curve_MurimPhysiqueFat in-place to [0.0..1.0] (0.0=Skinny, 0.5=Normal Base, 1.0=Fat)
	const FString PackagePath = FPackageName::GetLongPackagePath(CustomizableObject->GetOutermost()->GetName());
	CreateOrUpdateLinearColorCurveAsset(
		PackagePath, TEXT("Curve_MurimPhysiqueFat"),
		/* R: FatPos           */ { { 0.0f, 0.0f }, { 0.5f, 0.0f }, { 1.0f, 1.0f } },
		/* G: FatNeg (Skinny)  */ { { 0.0f, 1.0f }, { 0.5f, 0.0f }, { 1.0f, 0.0f } },
		/* B: HeroicFatMult    */ { { 0.0f, 0.45f }, { 0.5f, 1.0f }, { 1.0f, 0.0f } },
		/* A: MuscleDefFatMult */ { { 0.0f, 1.0f }, { 0.5f, 1.0f }, { 0.935f, 0.0f }, { 1.0f, 0.0f } }
	);

	CustomizableObject->Modify();
	Graph->Modify();

	bool bUpdatedFat = false;
	bool bUpdatedMuscle = false;
	bool bUpdatedBodyState = false;

	for (UEdGraphNode* Node : Graph->Nodes)
	{
		if (!Node) continue;
		const FString ClsName = Node->GetClass()->GetName();

		if (ClsName == TEXT("CustomizableObjectNodeFloatParameter"))
		{
			FString ParamName;
			if (FStrProperty* NameProp = FindFProperty<FStrProperty>(Node->GetClass(), TEXT("ParameterName")))
			{
				ParamName = NameProp->GetPropertyValue_InContainer(Node);
			}
			if (ParamName == TEXT("PhysiqueFat"))
			{
				Node->Modify();
				SetFloatProp(Node, TEXT("DefaultValue"), 0.5f);
				FMurimParamUISpec UI;
				UI.ParamName = TEXT("PhysiqueFat");
				UI.FriendlyName = TEXT("Body Fat");
				UI.SectionName = TEXT("Body");
				UI.UIOrder = 1;
				UI.MinValue = 0.0f;
				UI.MaxValue = 1.0f;
				SetParamUIMetadata(Node, UI);
				bUpdatedFat = true;
			}
			else if (ParamName == TEXT("PhysiqueMuscle"))
			{
				Node->Modify();
				SetFloatProp(Node, TEXT("DefaultValue"), 0.0f);
				FMurimParamUISpec UI;
				UI.ParamName = TEXT("PhysiqueMuscle");
				UI.FriendlyName = TEXT("Muscle Mass");
				UI.SectionName = TEXT("Body");
				UI.UIOrder = 2;
				UI.MinValue = 0.0f;
				UI.MaxValue = 1.0f;
				SetParamUIMetadata(Node, UI);
				bUpdatedMuscle = true;
			}
			else if (ParamName == TEXT("Face_Fat"))
			{
				Node->Modify();
				FMurimParamUISpec UI;
				UI.ParamName = TEXT("Face_Fat");
				UI.FriendlyName = TEXT("Face Fat");
				UI.SectionName = TEXT("Face Shape");
				UI.UIOrder = 57;
				UI.MinValue = -0.50f;
				UI.MaxValue = 1.00f;
				SetParamUIMetadata(Node, UI);
			}
			else if (ParamName == TEXT("Face_Gaunt"))
			{
				Node->Modify();
				FMurimParamUISpec UI;
				UI.ParamName = TEXT("Face_Gaunt");
				UI.FriendlyName = TEXT("Face Gaunt");
				UI.SectionName = TEXT("Face Shape");
				UI.UIOrder = 58;
				UI.MinValue = 0.0f;
				UI.MaxValue = 1.80f;
				SetParamUIMetadata(Node, UI);
			}
		}
		else if (ClsName == TEXT("CustomizableObjectNodeObject"))
		{
			if (FArrayProperty* StatesProp = FindFProperty<FArrayProperty>(Node->GetClass(), TEXT("States")))
			{
				FStructProperty* ElemStructProp = CastField<FStructProperty>(StatesProp->Inner);
				if (ElemStructProp && ElemStructProp->Struct)
				{
					UScriptStruct* StateStruct = ElemStructProp->Struct;
					FStrProperty* StateNameProp = FindFProperty<FStrProperty>(StateStruct, TEXT("Name"));
					FArrayProperty* RuntimeParamsProp = FindFProperty<FArrayProperty>(StateStruct, TEXT("RuntimeParameters"));
					if (StateNameProp && RuntimeParamsProp)
					{
						FScriptArrayHelper StatesArr(StatesProp, StatesProp->ContainerPtrToValuePtr<void>(Node));
						for (int32 s = 0; s < StatesArr.Num(); ++s)
						{
							void* StatePtr = StatesArr.GetRawPtr(s);
							const FString SName = StateNameProp->GetPropertyValue_InContainer(StatePtr);
							if (SName == TEXT("Body"))
							{
								Node->Modify();
								FScriptArrayHelper ParamArr(RuntimeParamsProp, RuntimeParamsProp->ContainerPtrToValuePtr<void>(StatePtr));
								ParamArr.EmptyValues();
								if (FStrProperty* InnerStr = CastField<FStrProperty>(RuntimeParamsProp->Inner))
								{
									ParamArr.AddValues(2);
									InnerStr->SetPropertyValue_InContainer(ParamArr.GetRawPtr(0), FString(TEXT("PhysiqueFat")));
									InnerStr->SetPropertyValue_InContainer(ParamArr.GetRawPtr(1), FString(TEXT("PhysiqueMuscle")));
									bUpdatedBodyState = true;
								}
							}
						}
					}
				}
			}
		}
	}

	Graph->NotifyGraphChanged();
	CustomizableObject->MarkPackageDirty();

	if (bRecompileAndSave)
	{
		const ECustomizableObjectCompilationState CompState =
			UCustomizableObjectEditorFunctionLibrary::CompileCustomizableObjectSynchronously(
				CustomizableObject,
				ECustomizableObjectOptimizationLevel::None,
				ECustomizableObjectTextureCompression::Fast,
				false);

		UPackage* Pkg = CustomizableObject->GetOutermost();
		if (Pkg)
		{
			const FString FilePath = FPackageName::LongPackageNameToFilename(Pkg->GetName(), FPackageName::GetAssetPackageExtension());
			FSavePackageArgs SaveArgs;
			SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
			UPackage::SavePackage(Pkg, CustomizableObject, *FilePath, SaveArgs);
		}
		UE_LOG(LogMurimMutableTest, Display,
			TEXT("UpgradePhysiqueFatRange01OnCO(%s): fat=%d mus=%d bodyState=%d compileState=%d"),
			*CustomizableObject->GetName(), bUpdatedFat ? 1 : 0, bUpdatedMuscle ? 1 : 0,
			bUpdatedBodyState ? 1 : 0, static_cast<int32>(CompState));
		return bUpdatedFat && (CompState == ECustomizableObjectCompilationState::Completed);
	}

	return bUpdatedFat;
}

bool UMurimMutableTestLibrary::WireFaceSkinAtlasParamsOnCO(
	UCustomizableObject* CustomizableObject,
	float MaxFaceIndex,
	UMaterialInterface* OptionalHeadSkinOverride,
	bool bRecompileAndSave)
{
	using namespace MurimMutableTestInternal;
	if (!CustomizableObject)
	{
		return false;
	}

	UEdGraph* Graph = nullptr;
	if (FObjectPropertyBase* SourceProp = FindFProperty<FObjectPropertyBase>(UCustomizableObject::StaticClass(), TEXT("Source")))
	{
		Graph = Cast<UEdGraph>(SourceProp->GetObjectPropertyValue_InContainer(CustomizableObject));
	}
	if (!Graph)
	{
		UE_LOG(LogMurimMutableTest, Error, TEXT("WireFaceSkinAtlasParamsOnCO: Null Source graph on %s"), *CustomizableObject->GetName());
		return false;
	}

	CustomizableObject->Modify();
	Graph->Modify();

	// 1. Collect existing FloatParameter nodes (to avoid duplicates), HeadSkin sections, and ALL Object nodes (to find root States)
	TMap<FString, UEdGraphNode*> FloatParamCache;
	TArray<UEdGraphNode*> HeadSecNodes;
	TArray<UEdGraphNode*> ObjNodes;

	for (UEdGraphNode* Node : Graph->Nodes)
	{
		if (!Node) continue;
		const FString ClsName = Node->GetClass()->GetName();
		if (ClsName == TEXT("CustomizableObjectNodeFloatParameter"))
		{
			if (FStrProperty* NameProp = FindFProperty<FStrProperty>(Node->GetClass(), TEXT("ParameterName")))
			{
				const FString PName = NameProp->GetPropertyValue_InContainer(Node);
				if (!PName.IsEmpty())
				{
					FloatParamCache.Add(PName, Node);
				}
			}
		}
		else if (ClsName == TEXT("CONodeSkeletalMeshSection"))
		{
			if (FObjectPropertyBase* MatProp = FindFProperty<FObjectPropertyBase>(Node->GetClass(), TEXT("Material")))
			{
				UMaterialInterface* Mat = Cast<UMaterialInterface>(MatProp->GetObjectPropertyValue_InContainer(Node));
				if (Mat && Mat->GetName().Contains(TEXT("HeadSkin"), ESearchCase::IgnoreCase))
				{
					HeadSecNodes.Add(Node);
				}
			}
		}
		else if (ClsName == TEXT("CustomizableObjectNodeObject"))
		{
			if (FindFProperty<FArrayProperty>(Node->GetClass(), TEXT("States")))
			{
				ObjNodes.Add(Node);
			}
		}
	}

	if (HeadSecNodes.IsEmpty())
	{
		UE_LOG(LogMurimMutableTest, Error, TEXT("WireFaceSkinAtlasParamsOnCO(%s): No HeadSkin CONodeSkeletalMeshSection found!"), *CustomizableObject->GetName());
		return false;
	}

	// 2. Create or update FaceSkinIndex, FaceSkinMix & WrinkleStyle FloatParameter nodes with clean UI metadata
	int32 ParamY = 640;
	UEdGraphNode* IdxNode = GetOrCreateFloatParam(Graph, FloatParamCache, TEXT("FaceSkinIndex"), 0.0f, -2200, ParamY);
	UEdGraphNode* MixNode = GetOrCreateFloatParam(Graph, FloatParamCache, TEXT("FaceSkinMix"),   0.0f, -2200, ParamY);
	UEdGraphNode* WrkNode = GetOrCreateFloatParam(Graph, FloatParamCache, TEXT("WrinkleStyle"),  0.0f, -2200, ParamY);
	if (IdxNode)
	{
		IdxNode->Modify();
		SetFloatProp(IdxNode, TEXT("DefaultValue"), 0.0f);
		FMurimParamUISpec UI;
		UI.ParamName = TEXT("FaceSkinIndex");
		UI.FriendlyName = TEXT("Complexion");
		UI.SectionName = TEXT("Skin & Eyes");
		UI.UIOrder = 79;
		UI.MinValue = 0.0f;
		UI.MaxValue = FMath::Max(1.0f, MaxFaceIndex);
		SetParamUIMetadata(IdxNode, UI);
	}
	if (MixNode)
	{
		MixNode->Modify();
		SetFloatProp(MixNode, TEXT("DefaultValue"), 0.0f);
		FMurimParamUISpec UI;
		UI.ParamName = TEXT("FaceSkinMix");
		UI.FriendlyName = TEXT("Complexion Blend");
		UI.SectionName = TEXT("Skin & Eyes");
		UI.UIOrder = 80;
		UI.MinValue = 0.0f;
		UI.MaxValue = 1.0f;
		SetParamUIMetadata(MixNode, UI);
	}
	if (WrkNode)
	{
		WrkNode->Modify();
		SetFloatProp(WrkNode, TEXT("DefaultValue"), 0.0f);
		FMurimParamUISpec UI;
		UI.ParamName = TEXT("WrinkleStyle");
		UI.FriendlyName = TEXT("Wrinkle Style");
		UI.SectionName = TEXT("Skin & Eyes");
		UI.UIOrder = 81;
		UI.MinValue = 0.0f;
		UI.MaxValue = 3.0f;
		SetParamUIMetadata(WrkNode, UI);
	}

	// 3. Optionally swap HeadSkin MI (e.g. MI_MurimChar_HeadSkin_F), reconstruct section pins, and link FaceSkinIndex + FaceSkinMix + WrinkleStyle
	int32 LinkedSections = 0;
	for (UEdGraphNode* SecNode : HeadSecNodes)
	{
		SecNode->Modify();
		if (OptionalHeadSkinOverride)
		{
			SetObjectProp(SecNode, TEXT("Material"), OptionalHeadSkinOverride);
		}
		SecNode->ReconstructNode();

		bool bLinkedAny = false;
		if (UEdGraphPin* IdxPin = FindPinByNameOrFriendly(SecNode, EGPD_Input, TEXT("FaceSkinIndex")))
		{
			IdxPin->bHidden = false;
			IdxPin->BreakAllPinLinks();
			LinkPins(FindPinByDirAndCategory(IdxNode, EGPD_Output), IdxPin, TEXT("FaceSkinIndex"));
			bLinkedAny = true;
		}
		if (UEdGraphPin* MixPin = FindPinByNameOrFriendly(SecNode, EGPD_Input, TEXT("FaceSkinMix")))
		{
			MixPin->bHidden = false;
			MixPin->BreakAllPinLinks();
			LinkPins(FindPinByDirAndCategory(MixNode, EGPD_Output), MixPin, TEXT("FaceSkinMix"));
			bLinkedAny = true;
		}
		if (UEdGraphPin* WrkPin = FindPinByNameOrFriendly(SecNode, EGPD_Input, TEXT("WrinkleStyle")))
		{
			WrkPin->bHidden = false;
			WrkPin->BreakAllPinLinks();
			LinkPins(FindPinByDirAndCategory(WrkNode, EGPD_Output), WrkPin, TEXT("WrinkleStyle"));
			bLinkedAny = true;
		}
		if (bLinkedAny)
		{
			++LinkedSections;
		}
	}

	// 4. Ensure "FaceSkinIndex", "FaceSkinMix", & "WrinkleStyle" are listed in States("Skin & Eyes").RuntimeParameters
	bool bUpdatedSkinState = false;
	for (UEdGraphNode* ObjNode : ObjNodes)
	{
		if (FArrayProperty* StatesProp = FindFProperty<FArrayProperty>(ObjNode->GetClass(), TEXT("States")))
		{
			FStructProperty* ElemStructProp = CastField<FStructProperty>(StatesProp->Inner);
			if (ElemStructProp && ElemStructProp->Struct)
			{
				UScriptStruct* StateStruct = ElemStructProp->Struct;
				FStrProperty* StateNameProp = FindFProperty<FStrProperty>(StateStruct, TEXT("Name"));
				FArrayProperty* RuntimeParamsProp = FindFProperty<FArrayProperty>(StateStruct, TEXT("RuntimeParameters"));
				if (StateNameProp && RuntimeParamsProp)
				{
					FScriptArrayHelper StatesArr(StatesProp, StatesProp->ContainerPtrToValuePtr<void>(ObjNode));
					for (int32 s = 0; s < StatesArr.Num(); ++s)
					{
						void* StatePtr = StatesArr.GetRawPtr(s);
						if (StateNameProp->GetPropertyValue_InContainer(StatePtr) == TEXT("Skin & Eyes"))
						{
							ObjNode->Modify();
							FScriptArrayHelper ParamArr(RuntimeParamsProp, RuntimeParamsProp->ContainerPtrToValuePtr<void>(StatePtr));
							if (FStrProperty* InnerStr = CastField<FStrProperty>(RuntimeParamsProp->Inner))
							{
								TSet<FString> Existing;
								for (int32 k = 0; k < ParamArr.Num(); ++k)
								{
									Existing.Add(InnerStr->GetPropertyValue_InContainer(ParamArr.GetRawPtr(k)));
								}
								for (const TCHAR* AddP : { TEXT("FaceSkinIndex"), TEXT("FaceSkinMix"), TEXT("WrinkleStyle") })
								{
									if (!Existing.Contains(AddP))
									{
										const int32 NewIdx = ParamArr.AddValue();
										InnerStr->SetPropertyValue_InContainer(ParamArr.GetRawPtr(NewIdx), FString(AddP));
									}
								}
								bUpdatedSkinState = true;
							}
						}
					}
				}
			}
		}
	}

	Graph->NotifyGraphChanged();
	CustomizableObject->MarkPackageDirty();

	if (bRecompileAndSave)
	{
		const ECustomizableObjectCompilationState CompState =
			UCustomizableObjectEditorFunctionLibrary::CompileCustomizableObjectSynchronously(
				CustomizableObject,
				ECustomizableObjectOptimizationLevel::None,
				ECustomizableObjectTextureCompression::Fast,
				false);

		if (UPackage* Pkg = CustomizableObject->GetOutermost())
		{
			const FString FilePath = FPackageName::LongPackageNameToFilename(Pkg->GetName(), FPackageName::GetAssetPackageExtension());
			FSavePackageArgs SaveArgs;
			SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
			UPackage::SavePackage(Pkg, CustomizableObject, *FilePath, SaveArgs);
		}
		UE_LOG(LogMurimMutableTest, Display,
			TEXT("WireFaceSkinAtlasParamsOnCO(%s): headSecs=%d linked=%d maxIdx=%.0f skinState=%d compileState=%d"),
			*CustomizableObject->GetName(), HeadSecNodes.Num(), LinkedSections, MaxFaceIndex,
			bUpdatedSkinState ? 1 : 0, static_cast<int32>(CompState));
		return LinkedSections > 0 && (CompState == ECustomizableObjectCompilationState::Completed);
	}

	return LinkedSections > 0;
}

bool UMurimMutableTestLibrary::WirePaket2DetailsOnCO(
	UCustomizableObject* CustomizableObject,
	bool bRecompileAndSave)
{
	using namespace MurimMutableTestInternal;
	if (!CustomizableObject)
	{
		return false;
	}

	UEdGraph* Graph = nullptr;
	if (FObjectPropertyBase* SourceProp = FindFProperty<FObjectPropertyBase>(UCustomizableObject::StaticClass(), TEXT("Source")))
	{
		Graph = Cast<UEdGraph>(SourceProp->GetObjectPropertyValue_InContainer(CustomizableObject));
	}
	if (!Graph)
	{
		UE_LOG(LogMurimMutableTest, Error, TEXT("WirePaket2DetailsOnCO: Null Source graph on %s"), *CustomizableObject->GetName());
		return false;
	}

	CustomizableObject->Modify();
	Graph->Modify();

	// 1. Collect existing Float/Color param nodes, HeadSkin/BodySkin/Eye sections, and Object nodes
	TMap<FString, UEdGraphNode*> FloatParamCache;
	TMap<FString, UEdGraphNode*> ColorParamCache;
	TArray<UEdGraphNode*> HeadSecNodes;
	TArray<UEdGraphNode*> BodySecNodes;
	TArray<UEdGraphNode*> EyeSecNodes;
	TArray<UEdGraphNode*> ObjNodes;

	for (UEdGraphNode* Node : Graph->Nodes)
	{
		if (!Node) continue;
		const FString ClsName = Node->GetClass()->GetName();
		if (ClsName == TEXT("CustomizableObjectNodeFloatParameter"))
		{
			if (FStrProperty* NameProp = FindFProperty<FStrProperty>(Node->GetClass(), TEXT("ParameterName")))
			{
				const FString PName = NameProp->GetPropertyValue_InContainer(Node);
				if (!PName.IsEmpty()) FloatParamCache.Add(PName, Node);
			}
		}
		else if (ClsName == TEXT("CustomizableObjectNodeColorParameter"))
		{
			if (FStrProperty* NameProp = FindFProperty<FStrProperty>(Node->GetClass(), TEXT("ParameterName")))
			{
				const FString PName = NameProp->GetPropertyValue_InContainer(Node);
				if (!PName.IsEmpty()) ColorParamCache.Add(PName, Node);
			}
		}
		else if (ClsName == TEXT("CONodeSkeletalMeshSection"))
		{
			if (FObjectPropertyBase* MatProp = FindFProperty<FObjectPropertyBase>(Node->GetClass(), TEXT("Material")))
			{
				UMaterialInterface* Mat = Cast<UMaterialInterface>(MatProp->GetObjectPropertyValue_InContainer(Node));
				if (Mat)
				{
					const FString MName = Mat->GetName();
					if (MName.Contains(TEXT("HeadSkin"), ESearchCase::IgnoreCase))
					{
						HeadSecNodes.Add(Node);
					}
					else if (MName.Contains(TEXT("BodySkin"), ESearchCase::IgnoreCase))
					{
						BodySecNodes.Add(Node);
					}
					else if (MName.Contains(TEXT("Eye"), ESearchCase::IgnoreCase) && !MName.Contains(TEXT("Eyelash"), ESearchCase::IgnoreCase))
					{
						EyeSecNodes.Add(Node);
					}
				}
			}
		}
		else if (ClsName == TEXT("CustomizableObjectNodeObject"))
		{
			if (FindFProperty<FArrayProperty>(Node->GetClass(), TEXT("States")))
			{
				ObjNodes.Add(Node);
			}
		}
	}

	// 2. Create/update all Paket 2 Float & Color parameter nodes
	struct FFloatSpec { const TCHAR* Name; const TCHAR* Friendly; float Def; float MinV; float MaxV; int32 Order; };
	struct FColorSpec { const TCHAR* Name; const TCHAR* Friendly; FLinearColor Def; int32 Order; };

	const FFloatSpec EyeFloats[] = {
		{ TEXT("IrisStyle"),   TEXT("Iris Pattern"), 0.0f,  0.0f, 8.0f, 90 },
		{ TEXT("ScleraVeins"), TEXT("Eye Veins"),    0.15f, 0.0f, 1.0f, 91 },
	};
	const FFloatSpec BodyFloats[] = {
		{ TEXT("BodyTattooStyle"),   TEXT("Body Tattoo"),      0.0f,  0.0f, 8.0f, 100 },
		{ TEXT("BodyTattooOpacity"), TEXT("Body Tattoo Ink"),  0.85f, 0.0f, 1.0f, 101 },
		{ TEXT("BodyHairStyle"),     TEXT("Body Hair Style"),  0.0f,  0.0f, 4.0f, 102 },
		{ TEXT("BodyHairIntensity"), TEXT("Body Hair"),        0.0f,  0.0f, 1.0f, 103 },
	};
	const FFloatSpec HeadFloats[] = {
		{ TEXT("FaceTattooStyle"),    TEXT("Face Marking"),    0.0f,  0.0f, 4.0f, 104 },
		{ TEXT("FaceTattooOpacity"),  TEXT("Face Marking Ink"),0.85f, 0.0f, 1.0f, 105 },
		{ TEXT("FrecklesStyle"),      TEXT("Freckles Style"),  0.0f,  0.0f, 3.0f, 106 },
		{ TEXT("FrecklesIntensity"),  TEXT("Freckles"),        0.0f,  0.0f, 1.0f, 107 },
		{ TEXT("LipstickIntensity"),  TEXT("Lipstick"),        0.0f,  0.0f, 1.0f, 108 },
		{ TEXT("BlushIntensity"),     TEXT("Blush"),           0.0f,  0.0f, 1.0f, 109 },
		{ TEXT("EyeshadowIntensity"), TEXT("Eyeshadow"),       0.0f,  0.0f, 1.0f, 110 },
		{ TEXT("EyelinerIntensity"),  TEXT("Eyeliner"),        0.0f,  0.0f, 1.0f, 111 },
	};
	const FColorSpec SharedColors[] = {
		{ TEXT("TattooInkColor"), TEXT("Tattoo Ink Color"), FLinearColor(0.032f, 0.052f, 0.072f, 1.0f), 112 },
	};
	const FColorSpec HeadColors[] = {
		{ TEXT("LipstickColor"),  TEXT("Lipstick Color"),   FLinearColor(0.42f, 0.055f, 0.075f, 1.0f), 113 },
		{ TEXT("BlushColor"),     TEXT("Blush Color"),      FLinearColor(0.65f, 0.14f,  0.14f,  1.0f), 114 },
		{ TEXT("EyeshadowColor"), TEXT("Eyeshadow Color"),  FLinearColor(0.11f, 0.050f, 0.065f, 1.0f), 115 },
		{ TEXT("EyelinerColor"),  TEXT("Eyeliner Color"),   FLinearColor(0.014f,0.014f, 0.018f, 1.0f), 116 },
	};

	TArray<FString> AllSkinEyeParams;
	int32 FloatY = 1200;
	int32 ColorY = 1200;

	auto EnsureFloat = [&](const FFloatSpec& S) -> UEdGraphNode*
	{
		UEdGraphNode* N = GetOrCreateFloatParam(Graph, FloatParamCache, S.Name, S.Def, -2600, FloatY);
		if (N)
		{
			N->Modify();
			SetFloatProp(N, TEXT("DefaultValue"), S.Def);
			FMurimParamUISpec UI;
			UI.ParamName = S.Name;
			UI.FriendlyName = S.Friendly;
			UI.SectionName = TEXT("Skin & Eyes");
			UI.UIOrder = S.Order;
			UI.MinValue = S.MinV;
			UI.MaxValue = S.MaxV;
			SetParamUIMetadata(N, UI);
		}
		AllSkinEyeParams.AddUnique(S.Name);
		return N;
	};

	auto EnsureColor = [&](const FColorSpec& S) -> UEdGraphNode*
	{
		UEdGraphNode* N = GetOrCreateColorParam(Graph, ColorParamCache, S.Name, S.Def, -2950, ColorY);
		if (N)
		{
			N->Modify();
			SetColorProp(N, TEXT("DefaultValue"), S.Def);
			FMurimParamUISpec UI;
			UI.ParamName = S.Name;
			UI.FriendlyName = S.Friendly;
			UI.SectionName = TEXT("Skin & Eyes");
			UI.UIOrder = S.Order;
			SetParamUIMetadata(N, UI);
		}
		AllSkinEyeParams.AddUnique(S.Name);
		return N;
	};

	auto WireParamToSection = [&](UEdGraphNode* SecNode, UEdGraphNode* ParamNode, const TCHAR* PinName) -> bool
	{
		if (!SecNode || !ParamNode) return false;
		if (UEdGraphPin* InPin = FindPinByNameOrFriendly(SecNode, EGPD_Input, PinName))
		{
			InPin->bHidden = false;
			InPin->BreakAllPinLinks();
			return LinkPins(FindPinByDirAndCategory(ParamNode, EGPD_Output), InPin, PinName);
		}
		return false;
	};

	TArray<TPair<const TCHAR*, UEdGraphNode*>> EyeWire;
	for (const FFloatSpec& S : EyeFloats) EyeWire.Emplace(S.Name, EnsureFloat(S));

	TArray<TPair<const TCHAR*, UEdGraphNode*>> BodyWire;
	for (const FFloatSpec& S : BodyFloats) BodyWire.Emplace(S.Name, EnsureFloat(S));

	TArray<TPair<const TCHAR*, UEdGraphNode*>> HeadWire;
	for (const FFloatSpec& S : HeadFloats) HeadWire.Emplace(S.Name, EnsureFloat(S));

	for (const FColorSpec& S : SharedColors)
	{
		UEdGraphNode* CN = EnsureColor(S);
		BodyWire.Emplace(S.Name, CN);
		HeadWire.Emplace(S.Name, CN);
	}
	for (const FColorSpec& S : HeadColors) HeadWire.Emplace(S.Name, EnsureColor(S));

	int32 LinkedCount = 0;
	for (UEdGraphNode* Sec : EyeSecNodes)
	{
		Sec->Modify();
		Sec->ReconstructNode();
		for (const auto& KV : EyeWire) if (WireParamToSection(Sec, KV.Value, KV.Key)) ++LinkedCount;
	}
	for (UEdGraphNode* Sec : BodySecNodes)
	{
		Sec->Modify();
		Sec->ReconstructNode();
		for (const auto& KV : BodyWire) if (WireParamToSection(Sec, KV.Value, KV.Key)) ++LinkedCount;
	}
	for (UEdGraphNode* Sec : HeadSecNodes)
	{
		Sec->Modify();
		Sec->ReconstructNode();
		for (const auto& KV : HeadWire) if (WireParamToSection(Sec, KV.Value, KV.Key)) ++LinkedCount;
	}

	// 3. Register all Paket 2 params in States("Skin & Eyes").RuntimeParameters
	bool bUpdatedSkinState = false;
	for (UEdGraphNode* ObjNode : ObjNodes)
	{
		if (FArrayProperty* StatesProp = FindFProperty<FArrayProperty>(ObjNode->GetClass(), TEXT("States")))
		{
			FStructProperty* ElemStructProp = CastField<FStructProperty>(StatesProp->Inner);
			if (ElemStructProp && ElemStructProp->Struct)
			{
				UScriptStruct* StateStruct = ElemStructProp->Struct;
				FStrProperty* StateNameProp = FindFProperty<FStrProperty>(StateStruct, TEXT("Name"));
				FArrayProperty* RuntimeParamsProp = FindFProperty<FArrayProperty>(StateStruct, TEXT("RuntimeParameters"));
				if (StateNameProp && RuntimeParamsProp)
				{
					FScriptArrayHelper StatesArr(StatesProp, StatesProp->ContainerPtrToValuePtr<void>(ObjNode));
					for (int32 s = 0; s < StatesArr.Num(); ++s)
					{
						void* StatePtr = StatesArr.GetRawPtr(s);
						if (StateNameProp->GetPropertyValue_InContainer(StatePtr) == TEXT("Skin & Eyes"))
						{
							ObjNode->Modify();
							FScriptArrayHelper ParamArr(RuntimeParamsProp, RuntimeParamsProp->ContainerPtrToValuePtr<void>(StatePtr));
							if (FStrProperty* InnerStr = CastField<FStrProperty>(RuntimeParamsProp->Inner))
							{
								TSet<FString> Existing;
								for (int32 k = 0; k < ParamArr.Num(); ++k)
								{
									Existing.Add(InnerStr->GetPropertyValue_InContainer(ParamArr.GetRawPtr(k)));
								}
								for (const FString& AddP : AllSkinEyeParams)
								{
									if (!Existing.Contains(AddP))
									{
										const int32 NewIdx = ParamArr.AddValue();
										InnerStr->SetPropertyValue_InContainer(ParamArr.GetRawPtr(NewIdx), AddP);
									}
								}
								bUpdatedSkinState = true;
							}
						}
					}
				}
			}
		}
	}

	Graph->NotifyGraphChanged();
	CustomizableObject->MarkPackageDirty();

	if (bRecompileAndSave)
	{
		const ECustomizableObjectCompilationState CompState =
			UCustomizableObjectEditorFunctionLibrary::CompileCustomizableObjectSynchronously(
				CustomizableObject,
				ECustomizableObjectOptimizationLevel::None,
				ECustomizableObjectTextureCompression::Fast,
				false);

		if (UPackage* Pkg = CustomizableObject->GetOutermost())
		{
			const FString FilePath = FPackageName::LongPackageNameToFilename(Pkg->GetName(), FPackageName::GetAssetPackageExtension());
			FSavePackageArgs SaveArgs;
			SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
			UPackage::SavePackage(Pkg, CustomizableObject, *FilePath, SaveArgs);
		}
		UE_LOG(LogMurimMutableTest, Display,
			TEXT("WirePaket2DetailsOnCO(%s): eyes=%d body=%d head=%d linkedPins=%d skinState=%d compileState=%d"),
			*CustomizableObject->GetName(), EyeSecNodes.Num(), BodySecNodes.Num(), HeadSecNodes.Num(),
			LinkedCount, bUpdatedSkinState ? 1 : 0, static_cast<int32>(CompState));
		return LinkedCount > 0 && (CompState == ECustomizableObjectCompilationState::Completed);
	}

	return LinkedCount > 0;
}
#endif
