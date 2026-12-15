// Editor-only Mutable CO curve assets, parameter factories, RemoveMesh & SkeletalMesh section builders.
#include "Mutable/MurimMutableGraphHelpers.h"

#if WITH_EDITOR
namespace MurimMutableTestInternal
{
	UCurveLinearColor* CreateOrUpdateLinearColorCurveAsset(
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
			if (Curve) Pkg = Curve->GetOutermost();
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

	UEdGraphPin* SpawnFloatMulPin(UEdGraph* Graph, UEdGraphPin* PinA, UEdGraphPin* PinB, int32 PosX, int32 PosY, const TCHAR* Label)
	{
		UEdGraphNode* OpNode = SpawnNode(Graph, TEXT("CustomizableObjectNodeFloatArithmeticOp"), PosX, PosY);
		SetEnumByNameProp(OpNode, TEXT("Operation"), TEXT("E_Mul"));
		TArray<UEdGraphPin*> InPins;
		UEdGraphPin* OutPin = nullptr;
		for (UEdGraphPin* P : OpNode->Pins)
		{
			if (!P) continue;
			if (P->Direction == EGPD_Input) InPins.Add(P);
			else if (P->Direction == EGPD_Output) OutPin = P;
		}
		if (InPins.Num() >= 2 && PinA && PinB)
		{
			LinkPins(PinA, InPins[0], *FString::Printf(TEXT("%s_A"), Label));
			LinkPins(PinB, InPins[1], *FString::Printf(TEXT("%s_B"), Label));
		}
		return OutPin;
	}

	UEdGraphNode* GetOrCreateFloatParam(
		UEdGraph* Graph,
		TMap<FString, UEdGraphNode*>& Cache,
		const FString& Name,
		float DefaultVal,
		int32 PosX,
		int32& PosY)
	{
		if (UEdGraphNode** Found = Cache.Find(Name)) return *Found;
		UEdGraphNode* Node = SpawnNode(Graph, TEXT("CustomizableObjectNodeFloatParameter"), PosX, PosY);
		SetStringProp(Node, TEXT("ParameterName"), Name);
		SetFloatProp(Node, TEXT("DefaultValue"), DefaultVal);
		PosY += 100;
		Cache.Add(Name, Node);
		return Node;
	}

	UEdGraphNode* GetOrCreateColorParam(
		UEdGraph* Graph,
		TMap<FString, UEdGraphNode*>& Cache,
		const FString& Name,
		const FLinearColor& DefaultVal,
		int32 PosX,
		int32& PosY)
	{
		if (UEdGraphNode** Found = Cache.Find(Name)) return *Found;
		UEdGraphNode* Node = SpawnNode(Graph, TEXT("CustomizableObjectNodeColorParameter"), PosX, PosY);
		SetStringProp(Node, TEXT("ParameterName"), Name);
		SetColorProp(Node, TEXT("DefaultValue"), DefaultVal);
		PosY += 130;
		Cache.Add(Name, Node);
		return Node;
	}

	UEdGraphPin* ApplyRemoveMeshRules(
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

			UEdGraphNode* MaskSkelNode = SpawnNode(Graph, TEXT("CustomizableObjectNodeSkeletalMesh"), XOff - 120, YOff + 90);
			SetSoftObjectProp(MaskSkelNode, TEXT("SkeletalMesh"), Rule.RemoveMaskMesh);
			MaskSkelNode->ReconstructNode();

			UEdGraphPin* MaskMeshOut = FindPinByNameOrFriendly(MaskSkelNode, EGPD_Output, TEXT("LOD 0 - Section 0 - Mesh"));
			if (!MaskMeshOut) MaskMeshOut = FindPinByDirAndCategory(MaskSkelNode, EGPD_Output, TEXT("mesh"));
			if (!MaskMeshOut)
			{
				UE_LOG(LogMurimMutableTest, Warning, TEXT("ApplyRemoveMeshRules: Mask mesh '%s' has no mesh output pin."),
					*Rule.RemoveMaskMesh->GetName());
				continue;
			}

			UEdGraphNode* RemNode = SpawnNode(Graph, TEXT("CONodeRemoveMesh"), XOff + 40, YOff + 30);
			UEdGraphPin* RemBaseIn = GetPinFromRefProp(RemNode, TEXT("BaseMeshPin"));
			if (!RemBaseIn) RemBaseIn = FindPinByNameOrFriendly(RemNode, EGPD_Input, TEXT("Base Mesh"));
			UEdGraphPin* RemMaskIn = GetPinFromRefProp(RemNode, TEXT("RemoveMeshPin"));
			if (!RemMaskIn) RemMaskIn = FindPinByNameOrFriendly(RemNode, EGPD_Input, TEXT("Remove Mesh"));
			UEdGraphPin* RemOut = GetPinFromRefProp(RemNode, TEXT("OutputMeshPin"));
			if (!RemOut) RemOut = FindPinByDirAndCategory(RemNode, EGPD_Output, TEXT("mesh"));

			LinkPins(CurPin, RemBaseIn, *FString::Printf(TEXT("RemBase_%s_S%d_R%d"), *TargetSlot, SectionIdx, RuleIdx));
			LinkPins(MaskMeshOut, RemMaskIn, *FString::Printf(TEXT("RemMask_%s_S%d_R%d"), *TargetSlot, SectionIdx, RuleIdx));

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
				if (!P || P->Direction != EGPD_Input || P == ActiveSwParamIn || P->PinType.PinCategory != TEXT("mesh")) continue;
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

	UEdGraphPin* BuildSkeletalMeshFromAsset(
		UEdGraph* Graph,
		USkeletalMesh* Mesh,
		int32 BaseX,
		int32 BaseY,
		TFunctionRef<void(UEdGraphNode*, UMaterialInterface*)> WireParamsFn,
		TFunctionRef<UEdGraphPin*(UEdGraphPin*, int32)> TransformMeshPinFn,
		FName& OutSectionCategory,
		FName& OutSkeletalMeshCategory,
		const TArray<FString>& SectionTags,
		int32 TargetNumLODs)
	{
		if (!Mesh) return nullptr;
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
			if (FArrayProperty* LodPinsProp = FindFProperty<FArrayProperty>(MakeNode->GetClass(), TEXT("LODPins")))
			{
				FScriptArrayHelper LodPinsHelper(LodPinsProp, LodPinsProp->ContainerPtrToValuePtr<void>(MakeNode));
				LodPinsHelper.Resize(EffTargetLODs);
				MakeNode->ReconstructNode();
			}
		}

		UEdGraphPin* Lod0Pin = FindPinByNameOrFriendly(MakeNode, EGPD_Input, TEXT("LOD 0"));
		if (!Lod0Pin) Lod0Pin = FindPinByDirAndCategory(MakeNode, EGPD_Input);

		const int32 NumSec = FMath::Min(Mats.Num(), MeshOuts.Num());
		for (int32 s = 0; s < NumSec; ++s)
		{
			UMaterialInterface* Mat = Mats[s].MaterialInterface;
			if (!Mat) continue;

			const FString SecLabel = FString::Printf(TEXT("LOD 0 - Section %d - Mesh"), s);
			UEdGraphPin* SrcPin = FindPinByNameOrFriendly(SkelNode, EGPD_Output, SecLabel);
			if (!SrcPin) SrcPin = MeshOuts[s];
			SrcPin = TransformMeshPinFn(SrcPin, s);

			UEdGraphNode* SecNode = SpawnNode(Graph, TEXT("CONodeSkeletalMeshSection"), BaseX + 580, BaseY + s * 160);
			SetObjectProp(SecNode, TEXT("Material"), Mat);
			if (!SectionTags.IsEmpty()) SetStringArrayProp(SecNode, TEXT("Tags"), SectionTags);
			SecNode->ReconstructNode();

			UEdGraphPin* SecMeshIn = GetPinFromRefProp(SecNode, TEXT("InputMeshPin"));
			if (!SecMeshIn) SecMeshIn = FindPinByNameOrFriendly(SecNode, EGPD_Input, TEXT("Mesh_Input_Pin"));
			LinkPins(SrcPin, SecMeshIn, *FString::Printf(TEXT("%s_Sec%d->Section"), *Mesh->GetName(), s));
			WireParamsFn(SecNode, Mat);

			UEdGraphPin* SecOut = FindPinByDirAndCategory(SecNode, EGPD_Output);
			if (SecOut && OutSectionCategory.IsNone()) OutSectionCategory = SecOut->PinType.PinCategory;
			LinkPins(SecOut, Lod0Pin, *FString::Printf(TEXT("%s_Sec%d->MakeV2"), *Mesh->GetName(), s));
		}

		UEdGraphPin* OutPin = GetPinFromRefProp(MakeNode, TEXT("SkeletalMeshPin"));
		if (!OutPin) OutPin = FindPinByDirAndCategory(MakeNode, EGPD_Output);
		if (OutPin && OutSkeletalMeshCategory.IsNone()) OutSkeletalMeshCategory = OutPin->PinType.PinCategory;
		return OutPin;
	}
}
#endif
