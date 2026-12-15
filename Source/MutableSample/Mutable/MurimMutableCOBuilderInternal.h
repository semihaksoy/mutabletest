// Internal builder context & modular stage helper declarations for CustomizableObject construction.
#pragma once

#include "Mutable/MurimMutableGraphHelpers.h"

#if WITH_EDITOR
namespace MurimMutableCOBuild
{
	struct FMurimCOBuildContext
	{
		UEdGraph* Graph = nullptr;
		UEdGraphNode* RootNode = nullptr;
		USkeletalMesh* BaseMesh = nullptr;
		FString PackagePath;

		TMap<FString, UEdGraphNode*> FloatParamCache;
		TMap<FString, UEdGraphNode*> ColorParamCache;
		TMap<FString, UEdGraphNode*> EnumParamCache;
		TMap<FString, UEdGraphPin*> DerivedFloatPinCache;

		int32 FloatParamY = -1200;
		int32 ColorParamY = -400;
		int32 MorphParamY = 1200;

		FName MeshSectionCategory = NAME_None;
		FName SkeletalMeshCategory = NAME_None;

		UEdGraphPin* UnmorphedBodyPin = nullptr;
		UEdGraphPin* MorphedBodyPin = nullptr;
		UEdGraphPin* FinalMergedPin = nullptr;
		int32 MergeX = 0;

		void MergeIntoFinal(UEdGraphPin* AddedPin, int32 RowY, const FString& Label);
	};

	void WirePhysiqueController(FMurimCOBuildContext& Ctx, const TArray<FString>& BodyMorphNames);
	void WireSectionMaterialParams(FMurimCOBuildContext& Ctx, UEdGraphNode* SecNode, UMaterialInterface* Mat);
	UEdGraphPin* ApplyMorphChain(FMurimCOBuildContext& Ctx, UEdGraphPin* InputMeshPin, const TArray<FString>& MorphList, int32 StartX, int32 RowY);

	void BuildGroomCategories(FMurimCOBuildContext& Ctx, const TArray<FMurimGroomCategorySpec>& GroomCategories);

	void BuildClothingSlots(
		FMurimCOBuildContext& Ctx,
		const TArray<FMurimClothingSlotSpec>& ClothingSlots,
		const TArray<FMurimRemoveMeshRule>& RemoveMeshRules,
		const TArray<FMurimRemoveMeshRule>& EnumRemoveMeshRules,
		const TArray<FMurimClipMorphRule>& ClipMorphRules,
		UEdGraphPin* ReshapeModeOutPin,
		bool bRecomputeReshapedNormals,
		bool bApplyLaplacianSmoothing);
}
#endif
