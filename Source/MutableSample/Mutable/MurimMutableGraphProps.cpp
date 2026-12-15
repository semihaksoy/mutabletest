// Editor-only Mutable CO graph node, reflection property & pin helper implementations.
#include "Mutable/MurimMutableGraphHelpers.h"

#if WITH_EDITOR
namespace MurimMutableTestInternal
{
	UClass* FindNodeClass(const TCHAR* ShortClassName)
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

	UEdGraphNode* SpawnNode(UEdGraph* Graph, const TCHAR* ShortClassName, int32 PosX, int32 PosY)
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

	bool SetBoolProp(UObject* Obj, const TCHAR* PropName, bool Value)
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

	bool SetStringProp(UObject* Obj, const TCHAR* PropName, const FString& Value)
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

	bool SetNameProp(UObject* Obj, const TCHAR* PropName, const FName& Value)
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

	bool SetIntProp(UObject* Obj, const TCHAR* PropName, int32 Value)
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

	bool SetFloatProp(UObject* Obj, const TCHAR* PropName, float Value)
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

	bool SetColorProp(UObject* Obj, const TCHAR* PropName, const FLinearColor& Value)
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

	bool SetVectorProp(UObject* Obj, const TCHAR* PropName, const FVector& Value)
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

	bool SetStringArrayProp(UObject* Obj, const TCHAR* PropName, const TArray<FString>& Values)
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

	bool SetEnumByNameProp(UObject* Obj, const TCHAR* PropName, const TCHAR* EnumValueName)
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

	bool ComputeBoneWorldPos(USkeletalMesh* SkelMesh, const FName& BoneName, FVector& OutPos)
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

	bool SetObjectProp(UObject* Obj, const TCHAR* PropName, UObject* Value)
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

	bool SetSoftObjectProp(UObject* Obj, const TCHAR* PropName, UObject* Value)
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

	bool SetEnumParamValues(UObject* EnumNode, const TArray<FString>& OptionNames)
	{
		FArrayProperty* ArrProp = FindFProperty<FArrayProperty>(EnumNode->GetClass(), TEXT("Values"));
		if (!ArrProp) return false;
		FStructProperty* InnerStructProp = CastField<FStructProperty>(ArrProp->Inner);
		if (!InnerStructProp || !InnerStructProp->Struct) return false;
		FStrProperty* NameField = FindFProperty<FStrProperty>(InnerStructProp->Struct, TEXT("Name"));
		if (!NameField) return false;

		FScriptArrayHelper ArrHelper(ArrProp, ArrProp->ContainerPtrToValuePtr<void>(EnumNode));
		ArrHelper.EmptyValues();
		ArrHelper.AddValues(OptionNames.Num());
		for (int32 i = 0; i < OptionNames.Num(); ++i)
		{
			NameField->SetPropertyValue_InContainer(ArrHelper.GetRawPtr(i), OptionNames[i]);
		}
		FPropertyChangedEvent Evt(ArrProp);
		EnumNode->PostEditChangeProperty(Evt);
		return true;
	}

	bool SetParamUIMetadata(UObject* ParamNode, const FMurimParamUISpec& Spec)
	{
		if (!ParamNode) return false;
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

	bool SetObjectStates(UObject* RootNode, const TArray<FMurimStateSpec>& StateSpecs)
	{
		if (!RootNode || StateSpecs.IsEmpty()) return false;
		FArrayProperty* StatesProp = FindFProperty<FArrayProperty>(RootNode->GetClass(), TEXT("States"));
		if (!StatesProp)
		{
			UE_LOG(LogMurimMutableTest, Warning, TEXT("States array property not found on %s"), *RootNode->GetClass()->GetName());
			return false;
		}
		FStructProperty* ElemStructProp = CastField<FStructProperty>(StatesProp->Inner);
		if (!ElemStructProp || !ElemStructProp->Struct) return false;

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
			if (NameProp) NameProp->SetPropertyValue_InContainer(ElemPtr, Spec.StateName);
			if (LiveUpdateProp) LiveUpdateProp->SetPropertyValue_InContainer(ElemPtr, Spec.bLiveUpdateMode);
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

	UEdGraphPin* GetPinFromRefProp(UObject* Obj, const TCHAR* PropName)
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

	UEdGraphPin* FindPinByDirAndCategory(UEdGraphNode* Node, EEdGraphPinDirection Dir, const TCHAR* CategorySubstr)
	{
		if (!Node) return nullptr;
		for (UEdGraphPin* Pin : Node->Pins)
		{
			if (!Pin || Pin->Direction != Dir) continue;
			if (!CategorySubstr || Pin->PinType.PinCategory.ToString().Contains(CategorySubstr, ESearchCase::IgnoreCase))
			{
				return Pin;
			}
		}
		return nullptr;
	}

	UEdGraphPin* FindPinByNameOrFriendly(UEdGraphNode* Node, EEdGraphPinDirection Dir, const FString& TargetName)
	{
		if (!Node) return nullptr;
		for (UEdGraphPin* Pin : Node->Pins)
		{
			if (!Pin || Pin->Direction != Dir) continue;
			if (Pin->PinName.ToString().Equals(TargetName, ESearchCase::IgnoreCase)
				|| Pin->PinFriendlyName.ToString().Equals(TargetName, ESearchCase::IgnoreCase))
			{
				return Pin;
			}
		}
		return nullptr;
	}

	bool LinkPins(UEdGraphPin* OutPin, UEdGraphPin* InPin, const TCHAR* DebugLabel)
	{
		if (!OutPin || !InPin)
		{
			UE_LOG(LogMurimMutableTest, Error, TEXT("LinkPins failed (%s): OutPin=%p InPin=%p"), DebugLabel, OutPin, InPin);
			return false;
		}
		OutPin->MakeLinkTo(InPin);
		return true;
	}
}
#endif
