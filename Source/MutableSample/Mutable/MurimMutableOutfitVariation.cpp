// In-place surgical wiring of Upper/Lower slot-split outfit dye & Fabric Pattern / Wear / Dirt params on COs.
#include "Mutable/MurimMutableGraphHelpers.h"

#if WITH_EDITOR
namespace
{
	bool IsOutfitMaterialName(const FString& MName)
	{
		if (MName.IsEmpty()) return false;
		if (MName.Contains(TEXT("BodySkin"), ESearchCase::IgnoreCase) ||
			MName.Contains(TEXT("HeadSkin"), ESearchCase::IgnoreCase) ||
			MName.Contains(TEXT("Teeth"), ESearchCase::IgnoreCase) ||
			MName.Contains(TEXT("Saliva"), ESearchCase::IgnoreCase) ||
			MName.Contains(TEXT("Eye"), ESearchCase::IgnoreCase) ||
			MName.Contains(TEXT("Hair"), ESearchCase::IgnoreCase) ||
			MName.Contains(TEXT("Beard"), ESearchCase::IgnoreCase) ||
			MName.Contains(TEXT("Goatee"), ESearchCase::IgnoreCase) ||
			MName.Contains(TEXT("Mustache"), ESearchCase::IgnoreCase) ||
			MName.Contains(TEXT("ScalpRoot"), ESearchCase::IgnoreCase))
		{
			return false;
		}
		return true;
	}

	bool IsLowerOutfitMaterialName(const FString& MName)
	{
		return MName.Contains(TEXT("_Legs"), ESearchCase::IgnoreCase) ||
			MName.Contains(TEXT("_Feet"), ESearchCase::IgnoreCase) ||
			MName.Contains(TEXT("_Hands"), ESearchCase::IgnoreCase) ||
			MName.EndsWith(TEXT("Legs"), ESearchCase::IgnoreCase) ||
			MName.EndsWith(TEXT("Feet"), ESearchCase::IgnoreCase) ||
			MName.EndsWith(TEXT("Hands"), ESearchCase::IgnoreCase);
	}
}

bool UMurimMutableTestLibrary::WireOutfitVariationParamsOnCO(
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
		UE_LOG(LogMurimMutableTest, Error, TEXT("WireOutfitVariationParamsOnCO: Null Source graph on %s"), *CustomizableObject->GetName());
		return false;
	}

	CustomizableObject->Modify();
	Graph->Modify();

	TMap<FString, UEdGraphNode*> FloatParamCache;
	TMap<FString, UEdGraphNode*> ColorParamCache;
	TArray<UEdGraphNode*> UpperSecNodes;
	TArray<UEdGraphNode*> LowerSecNodes;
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
				if (Mat && IsOutfitMaterialName(Mat->GetName()))
				{
					if (IsLowerOutfitMaterialName(Mat->GetName()))
					{
						LowerSecNodes.Add(Node);
					}
					else
					{
						UpperSecNodes.Add(Node);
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

	if (UpperSecNodes.IsEmpty() && LowerSecNodes.IsEmpty())
	{
		UE_LOG(LogMurimMutableTest, Error, TEXT("WireOutfitVariationParamsOnCO(%s): No outfit sections found!"), *CustomizableObject->GetName());
		return false;
	}

	struct FFloatSpec { const TCHAR* ParamName; const TCHAR* MatPin; const TCHAR* Friendly; float Def; float MinV; float MaxV; int32 Order; };
	struct FColorSpec { const TCHAR* ParamName; const TCHAR* MatPin; const TCHAR* Friendly; FLinearColor Def; int32 Order; };

	const FFloatSpec SharedFloats[] = {
		{ TEXT("PatternStyle"),        TEXT("PatternStyle"),        TEXT("Fabric Pattern"),      0.0f,  0.0f,  4.0f, 140 },
		{ TEXT("PatternStrength"),     TEXT("PatternStrength"),     TEXT("Pattern Contrast"),    0.0f,  0.0f,  1.0f, 141 },
		{ TEXT("PatternTiling"),       TEXT("PatternTiling"),       TEXT("Pattern Scale"),      10.0f,  2.0f, 24.0f, 142 },
		{ TEXT("TrimPatternStrength"), TEXT("TrimPatternStrength"), TEXT("Trim Brocade"),        0.0f,  0.0f,  1.0f, 143 },
		{ TEXT("FabricRoughnessBias"), TEXT("FabricRoughnessBias"), TEXT("Fabric Sheen/Matte"),  0.0f, -0.35f, 0.25f, 144 },
		{ TEXT("FabricFade"),          TEXT("FabricFade"),          TEXT("Sun Fade & Wear"),     0.0f,  0.0f,  1.0f, 145 },
		{ TEXT("HemDirtAmount"),       TEXT("HemDirtAmount"),       TEXT("Hem Mud / Dirt"),      0.0f,  0.0f,  1.0f, 146 },
		{ TEXT("GrungeAmount"),        TEXT("GrungeAmount"),        TEXT("Travel Grime"),        0.0f,  0.0f,  1.0f, 147 },
	};
	const FColorSpec SharedColors[] = {
		{ TEXT("DirtTintRGB"), TEXT("DirtTintRGB"), TEXT("Dirt / Dust Color"), FLinearColor(0.18f, 0.14f, 0.10f, 1.0f), 148 },
	};
	const FFloatSpec UpperDyeFloats[] = {
		{ TEXT("DyeStrength"), TEXT("DyeStrength"), TEXT("Upper Dye Strength"), 0.0f, 0.0f, 1.0f, 130 },
	};
	const FColorSpec UpperDyeColors[] = {
		{ TEXT("DyePrimaryRGB"),   TEXT("DyePrimaryRGB"),   TEXT("Upper Primary Color"),   FLinearColor(1, 1, 1, 1), 131 },
		{ TEXT("DyeSecondaryRGB"), TEXT("DyeSecondaryRGB"), TEXT("Upper Secondary Color"), FLinearColor(1, 1, 1, 1), 132 },
		{ TEXT("DyeAccentRGB"),    TEXT("DyeAccentRGB"),    TEXT("Upper Accent Color"),    FLinearColor(1, 1, 1, 1), 133 },
	};
	const FFloatSpec LowerDyeFloats[] = {
		{ TEXT("LowerDyeStrength"), TEXT("DyeStrength"), TEXT("Lower Dye Strength"), 0.0f, 0.0f, 1.0f, 134 },
	};
	const FColorSpec LowerDyeColors[] = {
		{ TEXT("LowerDyePrimaryRGB"),   TEXT("DyePrimaryRGB"),   TEXT("Lower Primary Color"),   FLinearColor(1, 1, 1, 1), 135 },
		{ TEXT("LowerDyeSecondaryRGB"), TEXT("DyeSecondaryRGB"), TEXT("Lower Secondary Color"), FLinearColor(1, 1, 1, 1), 136 },
		{ TEXT("LowerDyeAccentRGB"),    TEXT("DyeAccentRGB"),    TEXT("Lower Accent Color"),    FLinearColor(1, 1, 1, 1), 137 },
	};

	int32 FloatY = -1200;
	int32 ColorY = -1200;
	TArray<FString> AllOutfitParams;

	auto EnsureFloat = [&](const FFloatSpec& S) -> UEdGraphNode*
	{
		UEdGraphNode* N = GetOrCreateFloatParam(Graph, FloatParamCache, S.ParamName, S.Def, -2600, FloatY);
		if (N)
		{
			N->Modify();
			SetFloatProp(N, TEXT("DefaultValue"), S.Def);
			FMurimParamUISpec UI;
			UI.ParamName = S.ParamName; UI.FriendlyName = S.Friendly; UI.SectionName = TEXT("Outfit");
			UI.UIOrder = S.Order; UI.MinValue = S.MinV; UI.MaxValue = S.MaxV;
			SetParamUIMetadata(N, UI);
		}
		AllOutfitParams.AddUnique(S.ParamName);
		return N;
	};
	auto EnsureColor = [&](const FColorSpec& S) -> UEdGraphNode*
	{
		UEdGraphNode* N = GetOrCreateColorParam(Graph, ColorParamCache, S.ParamName, S.Def, -2920, ColorY);
		if (N)
		{
			N->Modify();
			FMurimParamUISpec UI;
			UI.ParamName = S.ParamName; UI.FriendlyName = S.Friendly; UI.SectionName = TEXT("Outfit");
			UI.UIOrder = S.Order;
			SetParamUIMetadata(N, UI);
		}
		AllOutfitParams.AddUnique(S.ParamName);
		return N;
	};
	auto WirePin = [&](UEdGraphNode* Sec, UEdGraphNode* ParamNode, const TCHAR* MatPinName) -> bool
	{
		if (!Sec || !ParamNode) return false;
		UEdGraphPin* InPin = FindPinByNameOrFriendly(Sec, EGPD_Input, MatPinName);
		UEdGraphPin* OutPin = FindPinByDirAndCategory(ParamNode, EGPD_Output);
		if (!InPin || !OutPin) return false;
		InPin->bHidden = false;
		InPin->BreakAllPinLinks(true);
		LinkPins(OutPin, InPin, MatPinName);
		return true;
	};

	TArray<TPair<const TCHAR*, UEdGraphNode*>> UpperWire;
	TArray<TPair<const TCHAR*, UEdGraphNode*>> LowerWire;

	for (const FFloatSpec& S : UpperDyeFloats) UpperWire.Emplace(S.MatPin, EnsureFloat(S));
	for (const FColorSpec& S : UpperDyeColors) UpperWire.Emplace(S.MatPin, EnsureColor(S));
	for (const FFloatSpec& S : LowerDyeFloats) LowerWire.Emplace(S.MatPin, EnsureFloat(S));
	for (const FColorSpec& S : LowerDyeColors) LowerWire.Emplace(S.MatPin, EnsureColor(S));
	for (const FFloatSpec& S : SharedFloats)
	{
		UEdGraphNode* N = EnsureFloat(S);
		UpperWire.Emplace(S.MatPin, N);
		LowerWire.Emplace(S.MatPin, N);
	}
	for (const FColorSpec& S : SharedColors)
	{
		UEdGraphNode* N = EnsureColor(S);
		UpperWire.Emplace(S.MatPin, N);
		LowerWire.Emplace(S.MatPin, N);
	}

	int32 LinkedCount = 0;
	for (UEdGraphNode* Sec : UpperSecNodes)
	{
		Sec->Modify();
		Sec->ReconstructNode();
		for (const auto& KV : UpperWire) if (WirePin(Sec, KV.Value, KV.Key)) ++LinkedCount;
	}
	for (UEdGraphNode* Sec : LowerSecNodes)
	{
		Sec->Modify();
		Sec->ReconstructNode();
		for (const auto& KV : LowerWire) if (WirePin(Sec, KV.Value, KV.Key)) ++LinkedCount;
	}

	// Register new params in any existing State that already manages Dye/Outfit (or first State)
	for (UEdGraphNode* ObjNode : ObjNodes)
	{
		FArrayProperty* StatesProp = FindFProperty<FArrayProperty>(ObjNode->GetClass(), TEXT("States"));
		FStructProperty* ElemStructProp = StatesProp ? CastField<FStructProperty>(StatesProp->Inner) : nullptr;
		UScriptStruct* StateStruct = ElemStructProp ? ElemStructProp->Struct : nullptr;
		FStrProperty* StateNameProp = StateStruct ? FindFProperty<FStrProperty>(StateStruct, TEXT("Name")) : nullptr;
		FArrayProperty* RuntimeParamsProp = StateStruct ? FindFProperty<FArrayProperty>(StateStruct, TEXT("RuntimeParameters")) : nullptr;
		FStrProperty* InnerStr = RuntimeParamsProp ? CastField<FStrProperty>(RuntimeParamsProp->Inner) : nullptr;
		if (!StatesProp || !StateNameProp || !RuntimeParamsProp || !InnerStr) continue;

		FScriptArrayHelper StatesArr(StatesProp, StatesProp->ContainerPtrToValuePtr<void>(ObjNode));
		for (int32 s = 0; s < StatesArr.Num(); ++s)
		{
			void* StatePtr = StatesArr.GetRawPtr(s);
			const FString SName = StateNameProp->GetPropertyValue_InContainer(StatePtr);
			if (!SName.Contains(TEXT("Outfit"), ESearchCase::IgnoreCase) &&
				!SName.Contains(TEXT("Dye"), ESearchCase::IgnoreCase) &&
				!SName.Contains(TEXT("Default"), ESearchCase::IgnoreCase))
			{
				continue;
			}
			ObjNode->Modify();
			FScriptArrayHelper ParamArr(RuntimeParamsProp, RuntimeParamsProp->ContainerPtrToValuePtr<void>(StatePtr));
			TSet<FString> Existing;
			for (int32 k = 0; k < ParamArr.Num(); ++k)
			{
				Existing.Add(InnerStr->GetPropertyValue_InContainer(ParamArr.GetRawPtr(k)));
			}
			for (const FString& AddP : AllOutfitParams)
			{
				if (!Existing.Contains(AddP))
				{
					const int32 NewIdx = ParamArr.AddValue();
					InnerStr->SetPropertyValue_InContainer(ParamArr.GetRawPtr(NewIdx), AddP);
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
			TEXT("WireOutfitVariationParamsOnCO(%s): upper=%d lower=%d linked=%d compileState=%d"),
			*CustomizableObject->GetName(), UpperSecNodes.Num(), LowerSecNodes.Num(), LinkedCount, static_cast<int32>(CompState));
		return LinkedCount > 0 && (CompState == ECustomizableObjectCompilationState::Completed);
	}
	return LinkedCount > 0;
}
#endif
