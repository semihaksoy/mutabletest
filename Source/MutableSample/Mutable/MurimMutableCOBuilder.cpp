// High-level orchestrator for building, wiring, compiling & saving Mutable CustomizableObjects.
#include "Mutable/MurimMutableCOBuilderInternal.h"

DEFINE_LOG_CATEGORY(LogMurimMutableTest);

#if WITH_EDITOR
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
	using namespace MurimMutableCOBuild;

	if (!BaseMesh)
	{
		UE_LOG(LogMurimMutableTest, Error, TEXT("BuildAndCompileMurimCrimsonCO: BaseMesh is null."));
		return nullptr;
	}

	const FString LongPkgPath = PackagePath / AssetName;
	const FString FullAssetPath = LongPkgPath + TEXT(".") + AssetName;
	UCustomizableObject* CO = FPackageName::DoesPackageExist(LongPkgPath) ? LoadObject<UCustomizableObject>(nullptr, *FullAssetPath) : nullptr;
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

	// Idempotent reset keeping a single root node
	UEdGraphNode* RootNode = nullptr;
	TArray<UEdGraphNode*> NodesToRemove;
	for (UEdGraphNode* N : Graph->Nodes)
	{
		if (N && N->GetClass()->GetName() == TEXT("CustomizableObjectNodeObject") && !RootNode)
		{
			RootNode = N;
			continue;
		}
		if (N) { NodesToRemove.Add(N); }
	}
	for (UEdGraphNode* OldNode : NodesToRemove)
	{
		OldNode->BreakAllNodeLinks();
		Graph->RemoveNode(OldNode);
	}
	if (!RootNode) { RootNode = SpawnNode(Graph, TEXT("CustomizableObjectNodeObject"), 4200, 0); }
	RootNode->BreakAllNodeLinks();
	SetStringProp(RootNode, TEXT("ObjectName"), AssetName);

	FMurimCOBuildContext Ctx;
	Ctx.Graph = Graph;
	Ctx.RootNode = RootNode;
	Ctx.BaseMesh = BaseMesh;
	Ctx.PackagePath = PackagePath;

	// 1. 2-Stat Physique Controller
	WirePhysiqueController(Ctx, BodyMorphNames);

	// 2. Pre-create EnumParameter nodes for non-ChildObjectGroup clothing slots & scan RemoveMesh rules
	TSet<FString> ChildGroupSlotNames;
	for (const FMurimClothingSlotSpec& Slot : ClothingSlots)
	{
		if (Slot.Mesh && Slot.bBuildAsChildObjectGroup) { ChildGroupSlotNames.Add(Slot.ParamName); }
	}
	int32 PreEnumY = -2740;
	for (const FMurimClothingSlotSpec& Slot : ClothingSlots)
	{
		if (!Slot.Mesh || Slot.bBuildAsChildObjectGroup) { continue; }
		UEdGraphNode* SlotEnum = SpawnNode(Graph, TEXT("CustomizableObjectNodeEnumParameter"), -2200, PreEnumY);
		SetStringProp(SlotEnum, TEXT("ParameterName"), Slot.ParamName);
		SetIntProp(SlotEnum, TEXT("DefaultIndex"), FMath::Clamp(Slot.DefaultIndex, 0, 1));
		SetEnumParamValues(SlotEnum, { TEXT("None"), Slot.OptionName });
		SlotEnum->ReconstructNode();
		Ctx.EnumParamCache.Add(Slot.ParamName, SlotEnum);
		PreEnumY -= 160;
	}

	TArray<FMurimRemoveMeshRule> EnumRemoveMeshRules;
	bool bHasAnyBaseBodyRemoveRules = false;
	for (const FMurimRemoveMeshRule& R : RemoveMeshRules)
	{
		if (!R.RemoveMaskMesh) { continue; }
		if (R.TargetSlot.Equals(TEXT("BaseBody"), ESearchCase::IgnoreCase)) { bHasAnyBaseBodyRemoveRules = true; }
		if (!ChildGroupSlotNames.Contains(R.TriggerParamName)) { EnumRemoveMeshRules.Add(R); }
	}

	// 3. Unmorphed & Morphed Base Character (untagged full cage for Reshape + tagged RenderBody when RemoveMesh active)
	auto WireMat = [&](UEdGraphNode* SecNode, UMaterialInterface* Mat) { WireSectionMaterialParams(Ctx, SecNode, Mat); };
	auto IdentityPin = [](UEdGraphPin* Pin, int32) -> UEdGraphPin* { return Pin; };
	const TArray<FString> BaseBodyTags = { TEXT("BaseBody") }, EmptyTags;

	Ctx.UnmorphedBodyPin = BuildSkeletalMeshFromAsset(
		Graph, BaseMesh, -1800, 0, WireMat, IdentityPin, Ctx.MeshSectionCategory, Ctx.SkeletalMeshCategory,
		bHasAnyBaseBodyRemoveRules ? EmptyTags : BaseBodyTags);
	if (!Ctx.UnmorphedBodyPin)
	{
		UE_LOG(LogMurimMutableTest, Error, TEXT("Failed to build UnmorphedBodyPin from BaseMesh."));
		return nullptr;
	}

	TArray<FString> AllMorphNames;
	for (const FString& M : BodyMorphNames) { AllMorphNames.AddUnique(M); }
	for (const FString& M : FaceMorphNames) { AllMorphNames.AddUnique(M); }
	for (const FString& MorphName : AllMorphNames)
	{
		if (!Ctx.DerivedFloatPinCache.Contains(MorphName))
		{
			GetOrCreateFloatParam(Graph, Ctx.FloatParamCache, MorphName, 0.0f, -2200, Ctx.MorphParamY);
		}
	}

	Ctx.MorphedBodyPin = ApplyMorphChain(Ctx, Ctx.UnmorphedBodyPin, AllMorphNames, -400, 0);
	const int32 PostMorphX = -400 + AllMorphNames.Num() * 200 + 240;

	UEdGraphPin* RenderMorphedBodyPin = Ctx.MorphedBodyPin;
	if (bHasAnyBaseBodyRemoveRules)
	{
		auto BaseRemoveFn = [&](UEdGraphPin* RawPin, int32 SecIdx) -> UEdGraphPin*
		{
			return ApplyRemoveMeshRules(Graph, RawPin, TEXT("BaseBody"), SecIdx, EnumRemoveMeshRules, Ctx.EnumParamCache, -1800, -1000);
		};
		if (UEdGraphPin* RenderUnmorphed = BuildSkeletalMeshFromAsset(Graph, BaseMesh, -1800, -1000, WireMat, BaseRemoveFn, Ctx.MeshSectionCategory, Ctx.SkeletalMeshCategory, BaseBodyTags))
		{
			RenderMorphedBodyPin = ApplyMorphChain(Ctx, RenderUnmorphed, AllMorphNames, -400, -1000);
		}
	}
	Ctx.FinalMergedPin = RenderMorphedBodyPin;
	Ctx.MergeX = PostMorphX + 400;

	// 4. Groom Categories & Global ClothingReshape toggle + Modular Clothing Slots
	BuildGroomCategories(Ctx, GroomCategories);

	UEdGraphNode* ReshapeModeEnum = SpawnNode(Graph, TEXT("CustomizableObjectNodeEnumParameter"), -1600, -1900);
	SetStringProp(ReshapeModeEnum, TEXT("ParameterName"), TEXT("ClothingReshape"));
	SetIntProp(ReshapeModeEnum, TEXT("DefaultIndex"), 0);
	SetEnumParamValues(ReshapeModeEnum, { TEXT("On"), TEXT("Off") });
	ReshapeModeEnum->ReconstructNode();
	Ctx.EnumParamCache.Add(TEXT("ClothingReshape"), ReshapeModeEnum);

	BuildClothingSlots(
		Ctx, ClothingSlots, RemoveMeshRules, EnumRemoveMeshRules, ClipMorphRules,
		FindPinByDirAndCategory(ReshapeModeEnum, EGPD_Output), bRecomputeReshapedNormals, bApplyLaplacianSmoothing);

	// 5. SkeletalMesh ObjectMake (4 LODs, LOD0 CPU access) -> ComponentSkeletalMesh -> RootObject
	UEdGraphNode* ObjMake = SpawnNode(Graph, TEXT("CONodeSkeletalMeshObjectMake"), Ctx.MergeX + 120, 0);
	SetStringProp(ObjMake, TEXT("SkeletalMeshName"), TEXT("Body"));
	if (FNumericProperty* NumLodsProp = CastField<FNumericProperty>(FindFProperty<FProperty>(ObjMake->GetClass(), TEXT("NumLODs"))))
	{
		NumLodsProp->SetIntPropertyValue(NumLodsProp->ContainerPtrToValuePtr<void>(ObjMake), (uint64)4);
		FPropertyChangedEvent Evt(NumLodsProp);
		ObjMake->PostEditChangeProperty(Evt);
	}
	if (FArrayProperty* LodInfoProp = FindFProperty<FArrayProperty>(ObjMake->GetClass(), TEXT("LODInfo")))
	{
		if (FStructProperty* InnerStruct = CastField<FStructProperty>(LodInfoProp->Inner))
		{
			FScriptArrayHelper LodHelper(LodInfoProp, LodInfoProp->ContainerPtrToValuePtr<void>(ObjMake));
			if (LodHelper.Num() < 4) { LodHelper.Resize(4); }
			if (FBoolProperty* CpuProp = FindFProperty<FBoolProperty>(InnerStruct->Struct, TEXT("bAllowCPUAccess")))
			{
				CpuProp->SetPropertyValue_InContainer(LodHelper.GetRawPtr(0), true);
				CpuProp->SetPropertyValue_InContainer(LodHelper.GetRawPtr(1), true);
			}
			FPropertyChangedEvent Evt(LodInfoProp);
			ObjMake->PostEditChangeProperty(Evt);
		}
	}
	UEdGraphPin* ObjMakeIn = GetPinFromRefProp(ObjMake, TEXT("SkeletalMeshPin"));
	if (!ObjMakeIn) ObjMakeIn = FindPinByDirAndCategory(ObjMake, EGPD_Input, TEXT("skeletal"));
	UEdGraphPin* ObjMakeOut = GetPinFromRefProp(ObjMake, TEXT("PassthroughSkeletalMeshPin"));
	if (!ObjMakeOut) ObjMakeOut = FindPinByDirAndCategory(ObjMake, EGPD_Output);
	LinkPins(Ctx.FinalMergedPin, ObjMakeIn, TEXT("FinalMerged->ObjMake"));

	UEdGraphNode* CompNode = SpawnNode(Graph, TEXT("CONodeComponentSkeletalMesh"), Ctx.MergeX + 440, 0);
	SetNameProp(CompNode, TEXT("ComponentName"), FName(TEXT("Body")));
	SetObjectProp(CompNode, TEXT("ReferenceSkeletalMesh"), BaseMesh);
	UEdGraphPin* CompIn = GetPinFromRefProp(CompNode, TEXT("SkeletalMeshPin"));
	if (!CompIn) CompIn = FindPinByDirAndCategory(CompNode, EGPD_Input, TEXT("skeletal"));
	UEdGraphPin* CompOut = GetPinFromRefProp(CompNode, TEXT("OutputPin"));
	if (!CompOut) CompOut = FindPinByDirAndCategory(CompNode, EGPD_Output);
	LinkPins(ObjMakeOut, CompIn, TEXT("ObjMake->CompSkeletalMesh"));

	RootNode->NodePosX = Ctx.MergeX + 780;
	RootNode->NodePosY = 0;
	LinkPins(CompOut, FindPinByNameOrFriendly(RootNode, EGPD_Input, TEXT("Components")), TEXT("CompSkeletalMesh->RootObject"));

	// 6. UI Metadata, States, Synchronous Compile & Save
	for (const FMurimParamUISpec& UISpec : ParamUISpecs)
	{
		UEdGraphNode* Target = Ctx.FloatParamCache.FindRef(UISpec.ParamName);
		if (!Target) Target = Ctx.ColorParamCache.FindRef(UISpec.ParamName);
		if (!Target) Target = Ctx.EnumParamCache.FindRef(UISpec.ParamName);
		if (Target) { SetParamUIMetadata(Target, UISpec); }
	}
	if (!StateSpecs.IsEmpty()) { SetObjectStates(RootNode, StateSpecs); }

	Graph->NotifyGraphChanged();
	CO->MarkPackageDirty();

	UE_LOG(LogMurimMutableTest, Display, TEXT("Compiling CustomizableObject '%s' synchronously..."), *CO->GetPathName());
	const ECustomizableObjectCompilationState CompState = UCustomizableObjectEditorFunctionLibrary::CompileCustomizableObjectSynchronously(
		CO, ECustomizableObjectOptimizationLevel::None, ECustomizableObjectTextureCompression::Fast, false);
	UE_LOG(LogMurimMutableTest, Display, TEXT("Compile state=%d | IsCompiled=%d | ParamCount=%d | CompCount=%d"),
		static_cast<int32>(CompState), CO->IsCompiled() ? 1 : 0, CO->GetParameterCount(), CO->GetComponentCount());

	if (UPackage* Pkg = CO->GetOutermost())
	{
		const FString Filename = FPackageName::LongPackageNameToFilename(Pkg->GetName(), FPackageName::GetAssetPackageExtension());
		FSavePackageArgs SaveArgs;
		SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
		UPackage::SavePackage(Pkg, CO, *Filename, SaveArgs);
	}
	return (CompState == ECustomizableObjectCompilationState::Completed && CO->IsCompiled()) ? CO : nullptr;
}
#endif
