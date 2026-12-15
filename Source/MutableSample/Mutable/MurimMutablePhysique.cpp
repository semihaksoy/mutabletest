#include "Mutable/MurimMutableGraphHelpers.h"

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
							if (StateNameProp->GetPropertyValue_InContainer(StatePtr) == TEXT("Body"))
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

		if (UPackage* Pkg = CustomizableObject->GetOutermost())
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
#endif
