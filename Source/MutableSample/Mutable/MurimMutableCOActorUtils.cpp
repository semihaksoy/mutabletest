// Editor/World Mutable actor configuration, refresh, readiness check & viewport PNG capture.
#include "Mutable/MurimMutableGraphHelpers.h"

#if WITH_EDITOR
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

	const FString SafeName = InstanceAssetName.IsEmpty() ? FString::Printf(TEXT("COI_%s"), *TargetActor->GetActorLabel()) : InstanceAssetName;
	const FString LongPkgName = InstancePackagePath / SafeName;
	UCustomizableObjectInstance* TempCOI = CustomizableObject->CreateInstance();
	if (!TempCOI) { return false; }

	for (const TPair<FString, float>& KV : FloatParams)
	{
		if (CustomizableObject->ContainsParameter(KV.Key)) { TempCOI->SetFloatParameterSelectedOption(KV.Key, KV.Value); }
	}
	for (const TPair<FString, FLinearColor>& KV : ColorParams)
	{
		if (CustomizableObject->ContainsParameter(KV.Key)) { TempCOI->SetColorParameterSelectedOption(KV.Key, KV.Value); }
	}
	for (const TPair<FString, FString>& KV : IntEnumParams)
	{
		if (CustomizableObject->ContainsParameter(KV.Key)) { TempCOI->SetEnumParameterSelectedOption(KV.Key, KV.Value); }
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
			if (PersistentCOI) { PersistentCOI->Rename(*SafeName, Pkg, REN_DontCreateRedirectors | REN_AllowPackageLinkerMismatch); }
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
		if (!PersistentCOI) { PersistentCOI = TempCOI; }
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
	if (!World) { return 0; }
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
	if (!World) { return 0; }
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
	if (!GEditor) { return false; }
	FViewport* VP = GEditor->GetPIEViewport();
	if (!VP || VP->GetSizeXY().X <= 0 || VP->GetSizeXY().Y <= 0)
	{
		FLevelEditorViewportClient* ViewportClient = nullptr;
		for (FLevelEditorViewportClient* VC : GEditor->GetLevelViewportClients())
		{
			if (VC && VC->IsPerspective() && VC->Viewport) { ViewportClient = VC; break; }
		}
		VP = ViewportClient ? ViewportClient->Viewport : nullptr;
	}
	if (!VP)
	{
		UE_LOG(LogMurimMutableTest, Error, TEXT("CaptureActiveViewportToPng: no active PIE or perspective viewport found."));
		return false;
	}

	VP->Draw(true);
	FlushRenderingCommands();

	TArray<FColor> Bitmap;
	FIntVector Size(VP->GetSizeXY().X, VP->GetSizeXY().Y, 0);
	if (Size.X <= 0 || Size.Y <= 0 || !VP->ReadPixels(Bitmap))
	{
		UE_LOG(LogMurimMutableTest, Error, TEXT("CaptureActiveViewportToPng: ReadPixels failed."));
		return false;
	}
	for (FColor& C : Bitmap) { C.A = 255; }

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
