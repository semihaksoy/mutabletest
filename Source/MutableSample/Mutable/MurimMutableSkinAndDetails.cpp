#include "Mutable/MurimMutableGraphHelpers.h"

#if WITH_EDITOR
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
