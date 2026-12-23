// Modular Mutable CO graph builders: 2-Stat Physique Controller, Material Params, Grooms & Clothing Slots.
#include "Mutable/MurimMutableCOBuilderInternal.h"

#if WITH_EDITOR
namespace MurimMutableCOBuild
{
	using namespace MurimMutableTestInternal;

	void FMurimCOBuildContext::MergeIntoFinal(UEdGraphPin* AddedPin, int32 RowY, const FString& Label)
	{
		if (!AddedPin) { return; }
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
	}

	void WirePhysiqueController(FMurimCOBuildContext& Ctx, const TArray<FString>& BodyMorphNames)
	{
		const bool bHas5Core =
			BodyMorphNames.Contains(TEXT("BodySkinny")) && BodyMorphNames.Contains(TEXT("BodyHeroic")) &&
			BodyMorphNames.Contains(TEXT("BodyFat")) && BodyMorphNames.Contains(TEXT("BodyBulky")) &&
			BodyMorphNames.Contains(TEXT("BodyMuscleDef"));
		if (!bHas5Core) { return; }

		UCurveLinearColor* FatCurve = CreateOrUpdateLinearColorCurveAsset(
			Ctx.PackagePath, TEXT("Curve_MurimPhysiqueFat"),
			{ { 0.0f, 0.0f }, { 0.5f, 0.0f }, { 1.0f, 1.0f } },
			{ { 0.0f, 1.0f }, { 0.5f, 0.0f }, { 1.0f, 0.0f } },
			{ { 0.0f, 0.45f }, { 0.5f, 1.0f }, { 1.0f, 0.0f } },
			{ { 0.0f, 1.0f }, { 0.5f, 1.0f }, { 0.935f, 0.0f }, { 1.0f, 0.0f } });
		UCurveLinearColor* MuscleCurve = CreateOrUpdateLinearColorCurveAsset(
			Ctx.PackagePath, TEXT("Curve_MurimPhysiqueMuscle"),
			{ { 0.0f, 0.0f }, { 1.0f, 1.0f } },
			{ { 0.0f, 0.85f }, { 1.0f, 0.0f } },
			{ { 0.0f, 0.85f }, { 1.0f, 0.2975f } },
			{ { 0.0f, 0.0f }, { 1.0f, 0.70f } });

		UEdGraphNode* FatParamNode = GetOrCreateFloatParam(Ctx.Graph, Ctx.FloatParamCache, TEXT("PhysiqueFat"), 0.5f, -2600, Ctx.FloatParamY);
		UEdGraphNode* MusParamNode = GetOrCreateFloatParam(Ctx.Graph, Ctx.FloatParamCache, TEXT("PhysiqueMuscle"), 0.0f, -2600, Ctx.FloatParamY);
		{
			FMurimParamUISpec FatUI;
			FatUI.ParamName = TEXT("PhysiqueFat"); FatUI.FriendlyName = TEXT("Body Fat"); FatUI.SectionName = TEXT("Body");
			FatUI.UIOrder = 1; FatUI.MinValue = 0.0f; FatUI.MaxValue = 1.0f;
			SetParamUIMetadata(FatParamNode, FatUI);

			FMurimParamUISpec MusUI;
			MusUI.ParamName = TEXT("PhysiqueMuscle"); MusUI.FriendlyName = TEXT("Muscle Mass"); MusUI.SectionName = TEXT("Body");
			MusUI.UIOrder = 2; MusUI.MinValue = 0.0f; MusUI.MaxValue = 1.0f;
			SetParamUIMetadata(MusParamNode, MusUI);
		}

		auto SpawnCurve4 = [&](UCurveLinearColor* CAsset, UEdGraphNode* InParamNode, int32 X, int32 Y, const TCHAR* Tag) -> TArray<UEdGraphPin*>
		{
			UEdGraphNode* CNode = SpawnNode(Ctx.Graph, TEXT("CustomizableObjectNodeCurve"), X, Y);
			SetObjectProp(CNode, TEXT("CurveAsset"), CAsset);
			CNode->ReconstructNode();
			LinkPins(FindPinByDirAndCategory(InParamNode, EGPD_Output), FindPinByDirAndCategory(CNode, EGPD_Input), Tag);
			TArray<UEdGraphPin*> Outs;
			for (UEdGraphPin* P : CNode->Pins) { if (P && P->Direction == EGPD_Output) { Outs.Add(P); } }
			return Outs;
		};

		TArray<UEdGraphPin*> FatOuts = SpawnCurve4(FatCurve, FatParamNode, -2360, -1450, TEXT("PhysFat->Curve"));
		TArray<UEdGraphPin*> MusOuts = SpawnCurve4(MuscleCurve, MusParamNode, -2360, -1180, TEXT("PhysMus->Curve"));
		if (FatOuts.Num() >= 4 && MusOuts.Num() >= 4)
		{
			Ctx.DerivedFloatPinCache.Add(TEXT("BodySkinny"),    SpawnFloatMulPin(Ctx.Graph, FatOuts[1], MusOuts[2], -2060, -1550, TEXT("Derive_BodySkinny")));
			Ctx.DerivedFloatPinCache.Add(TEXT("BodyHeroic"),    SpawnFloatMulPin(Ctx.Graph, FatOuts[2], MusOuts[0], -2060, -1430, TEXT("Derive_BodyHeroic")));
			Ctx.DerivedFloatPinCache.Add(TEXT("BodyFat"),       SpawnFloatMulPin(Ctx.Graph, FatOuts[0], MusOuts[1], -2060, -1310, TEXT("Derive_BodyFat")));
			Ctx.DerivedFloatPinCache.Add(TEXT("BodyBulky"),     SpawnFloatMulPin(Ctx.Graph, FatOuts[0], MusOuts[3], -2060, -1190, TEXT("Derive_BodyBulky")));
			Ctx.DerivedFloatPinCache.Add(TEXT("BodyMuscleDef"), SpawnFloatMulPin(Ctx.Graph, FatOuts[3], MusOuts[0], -2060, -1070, TEXT("Derive_BodyMuscleDef")));
			UE_LOG(LogMurimMutableTest, Display, TEXT("Wired 2-Stat Physique Controller -> 5 capped body morphs & BodySkin shader."));
		}
	}

	void WireSectionMaterialParams(FMurimCOBuildContext& Ctx, UEdGraphNode* SecNode, UMaterialInterface* Mat)
	{
		static const TArray<TPair<FString, FLinearColor>> SkinCommonColors = { { TEXT("SkinTintRGB"), FLinearColor(1, 1, 1, 1) } };
		static const TArray<TPair<FString, float>> SkinCommonFloats = {
			{ TEXT("AgeWeight"), 0.0f }, { TEXT("AgeNormalStrength"), 0.8f }, { TEXT("Melanin"), 0.0f },
			{ TEXT("SkinRoughness"), 0.48f }, { TEXT("ScarIntensity"), 0.0f },
		};
		static const TArray<TPair<FString, FLinearColor>> BodySkinOnlyColors = { { TEXT("ModestyClothColor"), FLinearColor(0.085f, 0.09f, 0.1f, 1.0f) } };
		static const TArray<TPair<FString, float>> BodySkinOnlyFloats = {
			{ TEXT("MuscleDefWeight"), 0.0f }, { TEXT("UseModestyShorts"), 1.0f }, { TEXT("BodyFat"), 0.0f }, { TEXT("BodyBulky"), 0.0f },
		};
		static const TArray<TPair<FString, float>> HeadSkinOnlyFloats = {
			{ TEXT("StubbleIntensity"), 0.0f }, { TEXT("FaceSkinIndex"), 0.0f }, { TEXT("FaceSkinMix"), 0.0f }, { TEXT("WrinkleStyle"), 0.0f },
		};
		static const TArray<TPair<FString, FLinearColor>> EyeColors = {
			{ TEXT("IrisColor"), FLinearColor(0.16f, 0.085f, 0.042f, 1.0f) }, { TEXT("ScleraColor"), FLinearColor(0.94f, 0.91f, 0.88f, 1.0f) },
		};
		static const TArray<TPair<FString, float>> EyeFloats = {
			{ TEXT("IrisRadiusUV"), 0.165f }, { TEXT("PupilScale"), 0.0f }, { TEXT("LimbalRing"), 0.68f }, { TEXT("ScleraWear"), 0.0f },
		};
		static const TArray<TPair<FString, FLinearColor>> HairColors = {
			{ TEXT("Hair_Tint_RGB"), FLinearColor(0.018f, 0.016f, 0.016f, 1.0f) }, { TEXT("SaltPepper_Tint_RGB"), FLinearColor(0.24f, 0.242f, 0.252f, 1.0f) },
		};
		static const TArray<TPair<FString, float>> HairFloats = { { TEXT("SaltPepper_Mix"), 0.0f } };
		static const TArray<TPair<FString, FLinearColor>> OutfitDyeColors = {
			{ TEXT("DyePrimaryRGB"), FLinearColor(1, 1, 1, 1) }, { TEXT("DyeSecondaryRGB"), FLinearColor(1, 1, 1, 1) }, { TEXT("DyeAccentRGB"), FLinearColor(1, 1, 1, 1) },
			{ TEXT("DirtTintRGB"), FLinearColor(0.18f, 0.14f, 0.10f, 1.0f) },
		};
		static const TArray<TPair<FString, float>> OutfitDyeFloats = {
			{ TEXT("DyeStrength"), 0.0f }, { TEXT("PatternStyle"), 0.0f }, { TEXT("PatternStrength"), 0.0f },
			{ TEXT("PatternTiling"), 10.0f }, { TEXT("TrimPatternStrength"), 0.0f }, { TEXT("FabricRoughnessBias"), 0.0f },
			{ TEXT("FabricFade"), 0.0f }, { TEXT("HemDirtAmount"), 0.0f }, { TEXT("GrungeAmount"), 0.0f },
		};
		const FString MatName = Mat ? Mat->GetName() : FString();
		const bool bIsLowerOutfit = MatName.Contains(TEXT("_Legs"), ESearchCase::IgnoreCase) ||
			MatName.Contains(TEXT("_Feet"), ESearchCase::IgnoreCase) ||
			MatName.Contains(TEXT("_Hands"), ESearchCase::IgnoreCase);
		const bool bIsBodySkin = MatName.Contains(TEXT("BodySkin"), ESearchCase::IgnoreCase);
		const bool bIsHeadSkin = MatName.Contains(TEXT("HeadSkin"), ESearchCase::IgnoreCase);
		const bool bIsEye = MatName.Contains(TEXT("Eye"), ESearchCase::IgnoreCase) && !MatName.Contains(TEXT("Eyebrow"), ESearchCase::IgnoreCase) && !MatName.Contains(TEXT("Eyelash"), ESearchCase::IgnoreCase);
		const bool bIsHair = MatName.Contains(TEXT("Hair"), ESearchCase::IgnoreCase) || MatName.Contains(TEXT("Beard"), ESearchCase::IgnoreCase) ||
			MatName.Contains(TEXT("Goatee"), ESearchCase::IgnoreCase) || MatName.Contains(TEXT("Mustache"), ESearchCase::IgnoreCase) ||
			MatName.Contains(TEXT("Eyebrow"), ESearchCase::IgnoreCase) || MatName.Contains(TEXT("Eyelash"), ESearchCase::IgnoreCase) ||
			MatName.Contains(TEXT("ScalpRoot"), ESearchCase::IgnoreCase);

		auto LinkColors = [&](const TArray<TPair<FString, FLinearColor>>& List)
		{
			for (const TPair<FString, FLinearColor>& CKV : List)
			{
				if (UEdGraphPin* Pin = FindPinByNameOrFriendly(SecNode, EGPD_Input, CKV.Key))
				{
					Pin->bHidden = false;
					UEdGraphNode* CNode = GetOrCreateColorParam(Ctx.Graph, Ctx.ColorParamCache, CKV.Key, CKV.Value, -2200, Ctx.ColorParamY);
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
					const FString ParamKey = FKV.Key.Equals(TEXT("MuscleDefWeight"), ESearchCase::IgnoreCase) ? TEXT("BodyMuscleDef") : FKV.Key;
					if (UEdGraphPin** DerivedPin = Ctx.DerivedFloatPinCache.Find(ParamKey))
					{
						LinkPins(*DerivedPin, Pin, *FKV.Key);
					}
					else
					{
						UEdGraphNode* FNode = GetOrCreateFloatParam(Ctx.Graph, Ctx.FloatParamCache, ParamKey, FKV.Value, -2200, Ctx.FloatParamY);
						LinkPins(FindPinByDirAndCategory(FNode, EGPD_Output), Pin, *FKV.Key);
					}
				}
			}
		};

		if (bIsBodySkin || bIsHeadSkin) { LinkColors(SkinCommonColors); LinkFloats(SkinCommonFloats); }
		if (bIsBodySkin) { LinkColors(BodySkinOnlyColors); LinkFloats(BodySkinOnlyFloats); }
		if (bIsHeadSkin) { LinkFloats(HeadSkinOnlyFloats); }
		if (bIsEye)  { LinkColors(EyeColors); LinkFloats(EyeFloats); }
		if (bIsHair) { LinkColors(HairColors); LinkFloats(HairFloats); }
		if (!bIsBodySkin && !bIsHeadSkin && !bIsEye && !bIsHair)
		{
			if (bIsLowerOutfit)
			{
				for (const TPair<FString, FLinearColor>& CKV : OutfitDyeColors)
				{
					if (UEdGraphPin* Pin = FindPinByNameOrFriendly(SecNode, EGPD_Input, CKV.Key))
					{
						Pin->bHidden = false;
						const FString PKey = CKV.Key.StartsWith(TEXT("Dye")) ? (TEXT("Lower") + CKV.Key) : CKV.Key;
						UEdGraphNode* CNode = GetOrCreateColorParam(Ctx.Graph, Ctx.ColorParamCache, PKey, CKV.Value, -2200, Ctx.ColorParamY);
						LinkPins(FindPinByDirAndCategory(CNode, EGPD_Output), Pin, *PKey);
					}
				}
				for (const TPair<FString, float>& FKV : OutfitDyeFloats)
				{
					if (UEdGraphPin* Pin = FindPinByNameOrFriendly(SecNode, EGPD_Input, FKV.Key))
					{
						Pin->bHidden = false;
						const FString PKey = FKV.Key.Equals(TEXT("DyeStrength")) ? TEXT("LowerDyeStrength") : FKV.Key;
						UEdGraphNode* FNode = GetOrCreateFloatParam(Ctx.Graph, Ctx.FloatParamCache, PKey, FKV.Value, -2200, Ctx.FloatParamY);
						LinkPins(FindPinByDirAndCategory(FNode, EGPD_Output), Pin, *PKey);
					}
				}
			}
			else
			{
				LinkColors(OutfitDyeColors);
				LinkFloats(OutfitDyeFloats);
			}
		}
	}

	UEdGraphPin* ApplyMorphChain(FMurimCOBuildContext& Ctx, UEdGraphPin* InputMeshPin, const TArray<FString>& MorphList, int32 StartX, int32 RowY)
	{
		UEdGraphPin* Cur = InputMeshPin;
		int32 X = StartX;
		for (const FString& MorphName : MorphList)
		{
			UEdGraphNode* MorphNode = SpawnNode(Ctx.Graph, TEXT("CONodeSkeletalMeshMorph"), X, RowY);
			SetStringProp(MorphNode, TEXT("MorphTargetName"), MorphName);
			UEdGraphPin* SourceFloatPin = nullptr;
			if (UEdGraphPin** DerivedPin = Ctx.DerivedFloatPinCache.Find(MorphName)) { SourceFloatPin = *DerivedPin; }
			else
			{
				UEdGraphNode* ParamNode = GetOrCreateFloatParam(Ctx.Graph, Ctx.FloatParamCache, MorphName, 0.0f, -2200, Ctx.MorphParamY);
				SourceFloatPin = FindPinByDirAndCategory(ParamNode, EGPD_Output);
			}
			UEdGraphPin* MeshIn = GetPinFromRefProp(MorphNode, TEXT("MeshPinReference"));
			if (!MeshIn) MeshIn = FindPinByDirAndCategory(MorphNode, EGPD_Input, TEXT("skeletal"));
			UEdGraphPin* FactorIn = GetPinFromRefProp(MorphNode, TEXT("MorphFactorPinReference"));
			if (!FactorIn) FactorIn = FindPinByNameOrFriendly(MorphNode, EGPD_Input, TEXT("Factor"));
			LinkPins(Cur, MeshIn, *FString::Printf(TEXT("MorphIn_%s"), *MorphName));
			LinkPins(SourceFloatPin, FactorIn, *FString::Printf(TEXT("MorphParam_%s"), *MorphName));
			Cur = FindPinByDirAndCategory(MorphNode, EGPD_Output);
			X += 200;
		}
		return Cur;
	}

	void BuildGroomCategories(FMurimCOBuildContext& Ctx, const TArray<FMurimGroomCategorySpec>& GroomCategories)
	{
		auto IdentityPin = [](UEdGraphPin* Pin, int32) -> UEdGraphPin* { return Pin; };
		auto WireMat = [&](UEdGraphNode* SecNode, UMaterialInterface* Mat) { WireSectionMaterialParams(Ctx, SecNode, Mat); };

		int32 GroomY = 1600;
		for (const FMurimGroomCategorySpec& Cat : GroomCategories)
		{
			const int32 NumOpts = FMath::Min(Cat.Meshes.Num(), Cat.OptionNames.Num());
			if (NumOpts <= 0 || Ctx.SkeletalMeshCategory.IsNone()) { continue; }

			TArray<FString> EnumOptions;
			EnumOptions.Add(Cat.EmptyOptionName);
			for (int32 i = 0; i < NumOpts; ++i) { EnumOptions.Add(Cat.OptionNames[i]); }

			UEdGraphNode* EnumNode = SpawnNode(Ctx.Graph, TEXT("CustomizableObjectNodeEnumParameter"), -1600, GroomY);
			SetStringProp(EnumNode, TEXT("ParameterName"), Cat.ParamName);
			SetIntProp(EnumNode, TEXT("DefaultIndex"), FMath::Clamp(Cat.DefaultIndex, 0, EnumOptions.Num() - 1));
			SetEnumParamValues(EnumNode, EnumOptions);
			EnumNode->ReconstructNode();
			Ctx.EnumParamCache.Add(Cat.ParamName, EnumNode);

			UEdGraphNode* SwitchNode = SpawnNode(Ctx.Graph, TEXT("CONodeSwitch"), -400, GroomY + 120);
			SetNameProp(SwitchNode, TEXT("PinType"), Ctx.SkeletalMeshCategory);
			SwitchNode->ReconstructNode();
			UEdGraphPin* SwitchParamIn = GetPinFromRefProp(SwitchNode, TEXT("SwitchParameterPinReference"));
			if (!SwitchParamIn) SwitchParamIn = FindPinByNameOrFriendly(SwitchNode, EGPD_Input, TEXT("Switch Parameter"));
			LinkPins(FindPinByDirAndCategory(EnumNode, EGPD_Output), SwitchParamIn, *FString::Printf(TEXT("Enum->Switch_%s"), *Cat.ParamName));
			SwitchNode->PinConnectionListChanged(SwitchParamIn);

			for (int32 i = 0; i < NumOpts; ++i)
			{
				USkeletalMesh* GMesh = Cat.Meshes[i];
				if (!GMesh) { continue; }
				UEdGraphPin* GroomPin = BuildSkeletalMeshFromAsset(
					Ctx.Graph, GMesh, -1800, GroomY + 260 + i * 320, WireMat, IdentityPin, Ctx.MeshSectionCategory, Ctx.SkeletalMeshCategory, Cat.SectionTags);
				if (!GroomPin) { continue; }

				UEdGraphNode* ReshapeNode = SpawnNode(Ctx.Graph, TEXT("CONodeSkeletalMeshReshape"), -740, GroomY + 260 + i * 320);
				SetBoolProp(ReshapeNode, TEXT("bReshapeVertices"), true);
				SetBoolProp(ReshapeNode, TEXT("bRecomputeNormals"), false);
				SetBoolProp(ReshapeNode, TEXT("bApplyLaplacianSmoothing"), false);
				LinkPins(GroomPin, GetPinFromRefProp(ReshapeNode, TEXT("BasePinReference")), *FString::Printf(TEXT("GroomReshapeBase_%s"), *Cat.OptionNames[i]));
				LinkPins(Ctx.UnmorphedBodyPin, GetPinFromRefProp(ReshapeNode, TEXT("BaseShapePinReference")), *FString::Printf(TEXT("GroomReshapeBaseShape_%s"), *Cat.OptionNames[i]));
				LinkPins(Ctx.MorphedBodyPin, GetPinFromRefProp(ReshapeNode, TEXT("TargetShapePinReference")), *FString::Printf(TEXT("GroomReshapeTargetShape_%s"), *Cat.OptionNames[i]));
				LinkPins(FindPinByDirAndCategory(ReshapeNode, EGPD_Output), FindPinByNameOrFriendly(SwitchNode, EGPD_Input, Cat.OptionNames[i]), *FString::Printf(TEXT("GroomSwitch_%s_%s"), *Cat.ParamName, *Cat.OptionNames[i]));
			}

			UEdGraphPin* GroomFinalPin = FindPinByDirAndCategory(SwitchNode, EGPD_Output);
			if (!Cat.HideTriggerParamName.IsEmpty())
			{
				if (UEdGraphNode* HideEnum = Ctx.EnumParamCache.FindRef(Cat.HideTriggerParamName))
				{
					UEdGraphNode* HideSwitch = SpawnNode(Ctx.Graph, TEXT("CONodeSwitch"), -100, GroomY + 120);
					SetNameProp(HideSwitch, TEXT("PinType"), Ctx.SkeletalMeshCategory);
					HideSwitch->ReconstructNode();
					UEdGraphPin* HideParamIn = GetPinFromRefProp(HideSwitch, TEXT("SwitchParameterPinReference"));
					if (!HideParamIn) HideParamIn = FindPinByNameOrFriendly(HideSwitch, EGPD_Input, TEXT("Switch Parameter"));
					LinkPins(FindPinByDirAndCategory(HideEnum, EGPD_Output), HideParamIn, *FString::Printf(TEXT("GroomHideParam_%s"), *Cat.ParamName));
					HideSwitch->PinConnectionListChanged(HideParamIn);
					UEdGraphPin* ActiveHideIn = GetPinFromRefProp(HideSwitch, TEXT("SwitchParameterPinReference"));
					if (!ActiveHideIn) ActiveHideIn = FindPinByNameOrFriendly(HideSwitch, EGPD_Input, TEXT("Switch Parameter"));

					for (UEdGraphPin* P : HideSwitch->Pins)
					{
						if (!P || P->Direction != EGPD_Input || P == ActiveHideIn || P->PinType.PinCategory != Ctx.SkeletalMeshCategory) { continue; }
						const FString Label = P->PinFriendlyName.IsEmpty() ? P->PinName.ToString() : P->PinFriendlyName.ToString();
						if (!Label.Equals(Cat.HideTriggerOptionName, ESearchCase::IgnoreCase) && !P->PinName.ToString().Equals(Cat.HideTriggerOptionName, ESearchCase::IgnoreCase))
						{
							LinkPins(GroomFinalPin, P, *FString::Printf(TEXT("GroomShow_%s_%s"), *Cat.ParamName, *Label));
						}
					}
					if (UEdGraphPin* HideOut = FindPinByDirAndCategory(HideSwitch, EGPD_Output)) { GroomFinalPin = HideOut; }
				}
			}
			Ctx.MergeIntoFinal(GroomFinalPin, GroomY, Cat.ParamName);
			GroomY += 400 + NumOpts * 340;
		}
	}

	void BuildClothingSlots(
		FMurimCOBuildContext& Ctx, const TArray<FMurimClothingSlotSpec>& ClothingSlots,
		const TArray<FMurimRemoveMeshRule>& RemoveMeshRules, const TArray<FMurimRemoveMeshRule>& EnumRemoveMeshRules,
		const TArray<FMurimClipMorphRule>& ClipMorphRules, UEdGraphPin* ReshapeModeOutPin,
		bool bRecomputeReshapedNormals, bool bApplyLaplacianSmoothing)
	{
		auto WireMat = [&](UEdGraphNode* SecNode, UMaterialInterface* Mat) { WireSectionMaterialParams(Ctx, SecNode, Mat); };
		int32 ClothY = -2600;

		for (const FMurimClothingSlotSpec& Slot : ClothingSlots)
		{
			if (!Slot.Mesh || Ctx.SkeletalMeshCategory.IsNone()) { continue; }
			auto SlotRemoveFn = [&](UEdGraphPin* RawPin, int32 SecIdx) -> UEdGraphPin*
			{
				return ApplyRemoveMeshRules(Ctx.Graph, RawPin, Slot.ParamName, SecIdx, EnumRemoveMeshRules, Ctx.EnumParamCache, -1800, ClothY);
			};
			UEdGraphPin* PreReshapePin = BuildSkeletalMeshFromAsset(
				Ctx.Graph, Slot.Mesh, -1800, ClothY, WireMat, SlotRemoveFn, Ctx.MeshSectionCategory, Ctx.SkeletalMeshCategory, Slot.SectionTags);
			if (!PreReshapePin) { continue; }

			if (!Slot.FitMorphName.IsEmpty())
			{
				UEdGraphNode* FitMorphNode = SpawnNode(Ctx.Graph, TEXT("CONodeSkeletalMeshMorph"), -640, ClothY);
				SetStringProp(FitMorphNode, TEXT("MorphTargetName"), Slot.FitMorphName);
				UEdGraphPin* FMeshIn = GetPinFromRefProp(FitMorphNode, TEXT("MeshPinReference"));
				if (!FMeshIn) FMeshIn = FindPinByDirAndCategory(FitMorphNode, EGPD_Input, TEXT("skeletal"));
				UEdGraphPin* FFactorIn = GetPinFromRefProp(FitMorphNode, TEXT("MorphFactorPinReference"));
				if (!FFactorIn) FFactorIn = FindPinByNameOrFriendly(FitMorphNode, EGPD_Input, TEXT("Factor"));
				LinkPins(PreReshapePin, FMeshIn, *FString::Printf(TEXT("FitMorphIn_%s"), *Slot.ParamName));

				UEdGraphNode* AutoTrigger = !Slot.AutoFitTriggerParamName.IsEmpty() ? Ctx.EnumParamCache.FindRef(Slot.AutoFitTriggerParamName) : nullptr;
				if (AutoTrigger)
				{
					UEdGraphNode* ConstOne = SpawnNode(Ctx.Graph, TEXT("CustomizableObjectNodeFloatConstant"), -860, ClothY + 90);
					SetFloatProp(ConstOne, TEXT("Value"), Slot.FitParamDefault);
					LinkPins(FindPinByDirAndCategory(ConstOne, EGPD_Output), FFactorIn, *FString::Printf(TEXT("FitAutoConst_%s"), *Slot.ParamName));
					UEdGraphPin* FittedOut = FindPinByDirAndCategory(FitMorphNode, EGPD_Output);

					UEdGraphNode* FitSwitch = SpawnNode(Ctx.Graph, TEXT("CONodeSwitch"), -460, ClothY);
					SetNameProp(FitSwitch, TEXT("PinType"), Ctx.SkeletalMeshCategory);
					FitSwitch->ReconstructNode();
					UEdGraphPin* FitSwParamIn = GetPinFromRefProp(FitSwitch, TEXT("SwitchParameterPinReference"));
					if (!FitSwParamIn) FitSwParamIn = FindPinByNameOrFriendly(FitSwitch, EGPD_Input, TEXT("Switch Parameter"));
					LinkPins(FindPinByDirAndCategory(AutoTrigger, EGPD_Output), FitSwParamIn, *FString::Printf(TEXT("FitAutoSwParam_%s"), *Slot.ParamName));
					FitSwitch->PinConnectionListChanged(FitSwParamIn);
					UEdGraphPin* ActiveFitIn = GetPinFromRefProp(FitSwitch, TEXT("SwitchParameterPinReference"));
					if (!ActiveFitIn) ActiveFitIn = FindPinByNameOrFriendly(FitSwitch, EGPD_Input, TEXT("Switch Parameter"));

					for (UEdGraphPin* P : FitSwitch->Pins)
					{
						if (!P || P->Direction != EGPD_Input || P == ActiveFitIn || P->PinType.PinCategory != Ctx.SkeletalMeshCategory) { continue; }
						const FString Label = P->PinFriendlyName.IsEmpty() ? P->PinName.ToString() : P->PinFriendlyName.ToString();
						const bool bActiveFit = Label.Equals(Slot.AutoFitTriggerOptionName, ESearchCase::IgnoreCase) || P->PinName.ToString().Equals(Slot.AutoFitTriggerOptionName, ESearchCase::IgnoreCase);
						LinkPins(bActiveFit ? FittedOut : PreReshapePin, P, *FString::Printf(TEXT("FitAutoOpt_%s_%s"), *Slot.ParamName, *Label));
					}
					PreReshapePin = FindPinByDirAndCategory(FitSwitch, EGPD_Output);
				}
				else
				{
					const FString PName = Slot.FitParamName.IsEmpty() ? Slot.FitMorphName : Slot.FitParamName;
					UEdGraphNode* FitParamNode = GetOrCreateFloatParam(Ctx.Graph, Ctx.FloatParamCache, PName, Slot.FitParamDefault, -2200, Ctx.FloatParamY);
					LinkPins(FindPinByDirAndCategory(FitParamNode, EGPD_Output), FFactorIn, *FString::Printf(TEXT("FitMorphParam_%s"), *Slot.ParamName));
					PreReshapePin = FindPinByDirAndCategory(FitMorphNode, EGPD_Output);
				}
			}

			UEdGraphNode* ReshapeNode = SpawnNode(Ctx.Graph, TEXT("CONodeSkeletalMeshReshape"), -260, ClothY);
			SetBoolProp(ReshapeNode, TEXT("bReshapeVertices"), true);
			SetBoolProp(ReshapeNode, TEXT("bRecomputeNormals"), bRecomputeReshapedNormals);
			SetBoolProp(ReshapeNode, TEXT("bApplyLaplacianSmoothing"), bApplyLaplacianSmoothing);
			if (FStructProperty* VCUProp = FindFProperty<FStructProperty>(ReshapeNode->GetClass(), TEXT("VertexColorUsage")))
			{
				VCUProp->ImportText_Direct(TEXT("(R=MaskWeight,G=None,B=None,A=None)"), VCUProp->ContainerPtrToValuePtr<void>(ReshapeNode), ReshapeNode, PPF_None);
			}
			LinkPins(PreReshapePin, GetPinFromRefProp(ReshapeNode, TEXT("BasePinReference")), *FString::Printf(TEXT("ClothReshapeBase_%s"), *Slot.ParamName));
			LinkPins(Ctx.UnmorphedBodyPin, GetPinFromRefProp(ReshapeNode, TEXT("BaseShapePinReference")), *FString::Printf(TEXT("ClothReshapeBaseShape_%s"), *Slot.ParamName));
			LinkPins(Ctx.MorphedBodyPin, GetPinFromRefProp(ReshapeNode, TEXT("TargetShapePinReference")), *FString::Printf(TEXT("ClothReshapeTargetShape_%s"), *Slot.ParamName));

			UEdGraphNode* ModeSwitch = SpawnNode(Ctx.Graph, TEXT("CONodeSwitch"), 40, ClothY);
			SetNameProp(ModeSwitch, TEXT("PinType"), Ctx.SkeletalMeshCategory);
			ModeSwitch->ReconstructNode();
			UEdGraphPin* ModeParamIn = GetPinFromRefProp(ModeSwitch, TEXT("SwitchParameterPinReference"));
			if (!ModeParamIn) ModeParamIn = FindPinByNameOrFriendly(ModeSwitch, EGPD_Input, TEXT("Switch Parameter"));
			LinkPins(ReshapeModeOutPin, ModeParamIn, *FString::Printf(TEXT("ReshapeMode->Switch_%s"), *Slot.ParamName));
			ModeSwitch->PinConnectionListChanged(ModeParamIn);
			LinkPins(FindPinByDirAndCategory(ReshapeNode, EGPD_Output), FindPinByNameOrFriendly(ModeSwitch, EGPD_Input, TEXT("On")), *FString::Printf(TEXT("ReshapedOn_%s"), *Slot.ParamName));
			LinkPins(PreReshapePin, FindPinByNameOrFriendly(ModeSwitch, EGPD_Input, TEXT("Off")), *FString::Printf(TEXT("ReshapedOff_%s"), *Slot.ParamName));
			UEdGraphPin* ModeSelectedPin = FindPinByDirAndCategory(ModeSwitch, EGPD_Output);

			if (Slot.bBuildAsChildObjectGroup)
			{
				UEdGraphNode* GroupNode = SpawnNode(Ctx.Graph, TEXT("CustomizableObjectNodeObjectGroup"), Ctx.MergeX + 360, ClothY);
				SetStringProp(GroupNode, TEXT("GroupName"), Slot.ParamName);
				SetEnumByNameProp(GroupNode, TEXT("GroupType"), TEXT("COGT_ONE_OR_NONE"));
				SetStringProp(GroupNode, TEXT("DefaultValue"), Slot.DefaultIndex > 0 ? Slot.OptionName : TEXT(""));
				GroupNode->ReconstructNode();
				Ctx.EnumParamCache.Add(Slot.ParamName, GroupNode);

				UEdGraphNode* ChildObj = SpawnNode(Ctx.Graph, TEXT("CustomizableObjectNodeObject"), Ctx.MergeX + 60, ClothY);
				SetStringProp(ChildObj, TEXT("ObjectName"), Slot.OptionName);
				SetBoolProp(ChildObj, TEXT("bIsBase"), false);

				UEdGraphPin* ChildOut = FindPinByNameOrFriendly(ChildObj, EGPD_Output, TEXT("Object"));
				if (!ChildOut) ChildOut = FindPinByDirAndCategory(ChildObj, EGPD_Output);
				UEdGraphPin* GroupOut = FindPinByNameOrFriendly(GroupNode, EGPD_Output, TEXT("Group"));
				if (!GroupOut) GroupOut = FindPinByDirAndCategory(GroupNode, EGPD_Output);
				LinkPins(ChildOut, FindPinByNameOrFriendly(GroupNode, EGPD_Input, TEXT("Objects")), *FString::Printf(TEXT("ChildObj->Group_%s"), *Slot.ParamName));
				LinkPins(GroupOut, FindPinByNameOrFriendly(Ctx.RootNode, EGPD_Input, TEXT("Children")), *FString::Printf(TEXT("Group->RootChildren_%s"), *Slot.ParamName));

				UEdGraphPin* ChildModsIn = FindPinByNameOrFriendly(ChildObj, EGPD_Input, TEXT("Modifiers"));
				UEdGraphNode* ModMerge = SpawnNode(Ctx.Graph, TEXT("CONodeModifierMutableSkeletalMeshMerge"), Ctx.MergeX - 280, ClothY);
				SetNameProp(ModMerge, TEXT("ParentSkeletalMeshName"), FName(TEXT("Body")));
				UEdGraphPin* MMIn = GetPinFromRefProp(ModMerge, TEXT("SkeletalMeshPin"));
				if (!MMIn) MMIn = FindPinByDirAndCategory(ModMerge, EGPD_Input, TEXT("skeletal"));
				UEdGraphPin* MMOut = GetPinFromRefProp(ModMerge, TEXT("OutputPin"));
				if (!MMOut) MMOut = FindPinByDirAndCategory(ModMerge, EGPD_Output);
				LinkPins(ModeSelectedPin, MMIn, *FString::Printf(TEXT("SlotMesh->ModMerge_%s"), *Slot.ParamName));
				LinkPins(MMOut, ChildModsIn, *FString::Printf(TEXT("ModMerge->ChildMods_%s"), *Slot.ParamName));

				int32 ModY = ClothY + 130, ClipIdx = 0, RemIdx = 0;
				for (const FMurimClipMorphRule& CR : ClipMorphRules)
				{
					if (!CR.OwnerSlotParamName.Equals(Slot.ParamName, ESearchCase::IgnoreCase) || !CR.OwnerOptionName.Equals(Slot.OptionName, ESearchCase::IgnoreCase)) { continue; }
					UEdGraphNode* ClipNode = SpawnNode(Ctx.Graph, TEXT("CustomizableObjectNodeModifierClipMorph"), Ctx.MergeX - 280, ModY);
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
					FVector BoneOrigin = FVector::ZeroVector, BoneNormal = CR.ExplicitNormal.GetSafeNormal();
					if (ComputeBoneWorldPos(Ctx.BaseMesh, CR.BoneName, BoneOrigin))
					{
						FVector ChildPos = FVector::ZeroVector;
						if (!CR.TargetChildBoneName.IsNone() && ComputeBoneWorldPos(Ctx.BaseMesh, CR.TargetChildBoneName, ChildPos))
						{
							BoneNormal = (ChildPos - BoneOrigin).GetSafeNormal();
						}
						SetVectorProp(ClipNode, TEXT("Origin"), BoneOrigin);
						SetVectorProp(ClipNode, TEXT("Normal"), BoneNormal);
					}
					LinkPins(FindPinByDirAndCategory(ClipNode, EGPD_Output), ChildModsIn, *FString::Printf(TEXT("ClipMorph->ChildMods_%s_%d"), *Slot.ParamName, ClipIdx++));
					ModY += 120;
				}
				for (const FMurimRemoveMeshRule& RR : RemoveMeshRules)
				{
					if (!RR.RemoveMaskMesh || !RR.TriggerParamName.Equals(Slot.ParamName, ESearchCase::IgnoreCase) || !RR.TriggerOptionName.Equals(Slot.OptionName, ESearchCase::IgnoreCase)) { continue; }
					UEdGraphNode* MaskNode = SpawnNode(Ctx.Graph, TEXT("CustomizableObjectNodeSkeletalMesh"), Ctx.MergeX - 620, ModY);
					SetSoftObjectProp(MaskNode, TEXT("SkeletalMesh"), RR.RemoveMaskMesh);
					MaskNode->ReconstructNode();
					UEdGraphPin* MaskOut = FindPinByNameOrFriendly(MaskNode, EGPD_Output, TEXT("LOD 0 - Section 0 - Mesh"));
					if (!MaskOut) MaskOut = FindPinByDirAndCategory(MaskNode, EGPD_Output, TEXT("mesh"));
					UEdGraphNode* ModRem = SpawnNode(Ctx.Graph, TEXT("CustomizableObjectNodeModifierRemoveMesh"), Ctx.MergeX - 280, ModY);
					SetStringArrayProp(ModRem, TEXT("RequiredTags"), { RR.TargetSlot });
					LinkPins(MaskOut, FindPinByNameOrFriendly(ModRem, EGPD_Input, TEXT("Remove Mesh")), *FString::Printf(TEXT("ModRemMask_%s_%d"), *Slot.ParamName, RemIdx));
					LinkPins(FindPinByDirAndCategory(ModRem, EGPD_Output), ChildModsIn, *FString::Printf(TEXT("ModRem->ChildMods_%s_%d"), *Slot.ParamName, RemIdx++));
					ModY += 140;
				}
			}
			else
			{
				UEdGraphNode* SlotEnum = Ctx.EnumParamCache.FindRef(Slot.ParamName);
				if (!SlotEnum)
				{
					SlotEnum = SpawnNode(Ctx.Graph, TEXT("CustomizableObjectNodeEnumParameter"), 40, ClothY - 140);
					SetStringProp(SlotEnum, TEXT("ParameterName"), Slot.ParamName);
					SetIntProp(SlotEnum, TEXT("DefaultIndex"), FMath::Clamp(Slot.DefaultIndex, 0, 1));
					SetEnumParamValues(SlotEnum, { TEXT("None"), Slot.OptionName });
					SlotEnum->ReconstructNode();
					Ctx.EnumParamCache.Add(Slot.ParamName, SlotEnum);
				}
				UEdGraphNode* SlotSwitch = SpawnNode(Ctx.Graph, TEXT("CONodeSwitch"), 300, ClothY);
				SetNameProp(SlotSwitch, TEXT("PinType"), Ctx.SkeletalMeshCategory);
				SlotSwitch->ReconstructNode();
				UEdGraphPin* SlotParamIn = GetPinFromRefProp(SlotSwitch, TEXT("SwitchParameterPinReference"));
				if (!SlotParamIn) SlotParamIn = FindPinByNameOrFriendly(SlotSwitch, EGPD_Input, TEXT("Switch Parameter"));
				LinkPins(FindPinByDirAndCategory(SlotEnum, EGPD_Output), SlotParamIn, *FString::Printf(TEXT("SlotEnum->Switch_%s"), *Slot.ParamName));
				SlotSwitch->PinConnectionListChanged(SlotParamIn);
				LinkPins(ModeSelectedPin, FindPinByNameOrFriendly(SlotSwitch, EGPD_Input, Slot.OptionName), *FString::Printf(TEXT("SlotOpt_%s"), *Slot.ParamName));
				Ctx.MergeIntoFinal(FindPinByDirAndCategory(SlotSwitch, EGPD_Output), ClothY, Slot.ParamName);
			}
			ClothY -= 560;
		}
	}
}
#endif
