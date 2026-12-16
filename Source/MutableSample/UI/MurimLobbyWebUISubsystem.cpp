#include "UI/MurimLobbyWebUI_Internal.h"

DEFINE_LOG_CATEGORY(LogMurimWebUI);

static FAutoConsoleCommandWithWorld GCmdMurimReloadUI(
	TEXT("murim.ReloadUI"),
	TEXT("Hot-reloads the Murim HTML/CSS WebBrowser panels from Content/MurimSim/UI/."),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		if (World)
		{
			if (UMurimLobbyWebUISubsystem* Sub = World->GetSubsystem<UMurimLobbyWebUISubsystem>())
			{
				Sub->ReloadBrowsers();
			}
		}
	}));


bool UMurimLobbyWebUISubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (const UWorld* World = Cast<UWorld>(Outer))
	{
		return World->IsGameWorld();
	}
	return false;
}

void UMurimLobbyWebUISubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	PopulateStudioAnimations();
}

void UMurimLobbyWebUISubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	if (IsMurimLobbyWorld())
	{
		TryActivateOnLobbyWorld();
	}
}

bool UMurimLobbyWebUISubsystem::IsMurimLobbyWorld() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	const FString MapName = World->GetMapName();
	return MapName.Contains(TEXT("MurimLobby")) || MapName.Contains(TEXT("Lobby"));
}

void UMurimLobbyWebUISubsystem::Deinitialize()
{
	UnmountWebOverlay();
	BridgeObject = nullptr;
	Super::Deinitialize();
}

TStatId UMurimLobbyWebUISubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UMurimLobbyWebUISubsystem, STATGROUP_Tickables);
}

void UMurimLobbyWebUISubsystem::PopulateStudioAnimations()
{
	StudioAnims.Reset();
	StudioAnims.Add({ 0, TEXT("apose"),     TEXT("A-Pose (Ref)"),     TEXT("Base"),       TEXT("") });
	StudioAnims.Add({ 1, TEXT("idle"),      TEXT("Stand Idle"),       TEXT("Base"),       TEXT("/Game/MurimSim/Animations/GASP/AS_GASP_StandIdle") });
	StudioAnims.Add({ 2, TEXT("walk"),      TEXT("Walk"),             TEXT("Locomotion"), TEXT("/Game/MurimSim/Animations/GASP/AS_GASP_Walk") });
	StudioAnims.Add({ 3, TEXT("run"),       TEXT("Run"),              TEXT("Locomotion"), TEXT("/Game/MurimSim/Animations/GASP/AS_GASP_Run") });
	StudioAnims.Add({ 4, TEXT("sprint"),    TEXT("Sprint"),           TEXT("Locomotion"), TEXT("/Game/MurimSim/Animations/GASP/AS_GASP_Sprint") });
	StudioAnims.Add({ 5, TEXT("crouch"),    TEXT("Crouch Walk"),      TEXT("Locomotion"), TEXT("/Game/MurimSim/Animations/GASP/AS_GASP_CrouchWalk") });
	StudioAnims.Add({ 6, TEXT("turn180"),   TEXT("Turn 180"),         TEXT("Agility"),    TEXT("/Game/MurimSim/Animations/GASP/AS_GASP_Turn180") });
	StudioAnims.Add({ 7, TEXT("jumproll"),  TEXT("Jump & Roll"),      TEXT("Agility"),    TEXT("/Game/MurimSim/Animations/GASP/AS_GASP_JumpRoll") });
	StudioAnims.Add({ 8, TEXT("hurdle"),    TEXT("Hurdle"),           TEXT("Agility"),    TEXT("/Game/MurimSim/Animations/GASP/AS_GASP_Hurdle") });
	StudioAnims.Add({ 9, TEXT("katana"),    TEXT("Katana Combo"),     TEXT("Combat"),     TEXT("/Game/MurimSim/Animations/AS_Katana_Combo") });
	StudioAnims.Add({ 10, TEXT("sitbench"), TEXT("Sit Bench"),        TEXT("Base"),       TEXT("/Game/MurimSim/Animations/GASP/AS_GASP_SitBench") });
	StudioAnims.Add({ 11, TEXT("slide"),    TEXT("Slide Split"),      TEXT("Agility"),    TEXT("/Game/MurimSim/Animations/GASP/AS_GASP_Slide") });
	StudioAnims.Add({ 12, TEXT("climb"),    TEXT("Climb High"),       TEXT("Agility"),    TEXT("/Game/MurimSim/Animations/GASP/AS_GASP_ClimbHigh") });
	StudioAnims.Add({ 13, TEXT("getup"),    TEXT("Ground GetUp"),     TEXT("Agility"),    TEXT("/Game/MurimSim/Animations/GASP/AS_GASP_GetUp") });
}

void UMurimLobbyWebUISubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (!IsMurimLobbyWorld())
	{
		return;
	}

	if (!bOverlayMounted)
	{
		TryActivateOnLobbyWorld();
		return;
	}

	// Update Middle-Click Viewport Pan, smooth 3D ViewCube orbit interpolation, and live camera telemetry push
	UpdateViewportCameraControls(DeltaTime);

	// Preserve active Studio animation & timestamp seamlessly across Mutable async mesh rebuilds / gender swaps
	EnsureStudioAnimationIntact(false);
	EnsureStudioLodAndTeethIntact();

	// Fallback proactive wrap guard ONLY when the character has no UMurimClothSyncComponent
	// (UMurimClothSyncComponent performs automatic bone-seam detection for all animations and
	// handles discontinuous clips cleanly without resetting seamless loops or double-resetting).
	if (bAnimPlaying && !bAnimPaused && CurrentAnimIndex >= 6)
	{
		if (USkeletalMeshComponent* Body = ResolveBodyMeshComponent())
		{
			const bool bHandledByClothSync = (Body->GetOwner() && Body->GetOwner()->FindComponentByClass<UMurimClothSyncComponent>() != nullptr);
			if (!bHandledByClothSync)
			{
				const float CurPos = Body->GetPosition();
				float PlayLen = 0.0f;
				if (const UAnimSequenceBase* AnimAsset = Cast<UAnimSequenceBase>(Body->AnimationData.AnimToPlay))
				{
					PlayLen = AnimAsset->GetPlayLength();
				}
				const float PreWrapMargin = FMath::Max(0.05f, DeltaTime * 2.5f * FMath::Max(0.5f, AnimSpeed));
				if (PlayLen > 0.3f && CurPos >= PlayLen - PreWrapMargin)
				{
					Body->SetPosition(0.0f, false);
					Body->TickAnimation(0.0f, false);
					Body->RefreshBoneTransforms();
					Body->ForceClothNextUpdateTeleportAndReset();
					LastPolledAnimPos = 0.0f;
				}
				else
				{
					if (LastPolledAnimPos >= 0.0f && CurPos < LastPolledAnimPos - 0.15f)
					{
						Body->ForceClothNextUpdateTeleportAndReset();
					}
					LastPolledAnimPos = CurPos;
				}
			}
			else
			{
				LastPolledAnimPos = -1.0f;
			}
		}
	}
	else
	{
		LastPolledAnimPos = -1.0f;
	}
}

void UMurimLobbyWebUISubsystem::TryActivateOnLobbyWorld()
{
	UWorld* World = GetWorld();
	if (!World || !World->GetGameViewport())
	{
		return;
	}

	if (!IsMurimLobbyWorld())
	{
		return;
	}

	// Wait until CharacterActor and its CustomizableObjectInstance are ready
	UCustomizableObjectInstance* COI = ResolveCOInstance();
	if (!COI || !COI->GetCustomizableObject())
	{
		return;
	}

	if (!bCapturedInitialYaw)
	{
		if (AActor* CharActor = ResolveCharacterActor())
		{
			InitialCharYaw = CharActor->GetActorRotation().Yaw;
			bCapturedInitialYaw = true;
		}
	}

	bLobbyDetected = true;
	MountWebOverlay();
}

FString UMurimLobbyWebUISubsystem::BuildHtmlFileUrl(const FString& RelativeFilename) const
{
	FString FullPath = FPaths::ConvertRelativePathToFull(
		FPaths::Combine(FPaths::ProjectContentDir(), TEXT("MurimSim/UI"), RelativeFilename));
	FPaths::NormalizeFilename(FullPath);
	const int64 CacheBust = FDateTime::UtcNow().ToUnixTimestamp();
	return FString::Printf(TEXT("file:///%s?v=%lld"), *FullPath, CacheBust);
}

void UMurimLobbyWebUISubsystem::MountWebOverlay()
{
	if (bOverlayMounted)
	{
		return;
	}
	UWorld* World = GetWorld();
	UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	if (!Viewport)
	{
		return;
	}

	if (!BridgeObject)
	{
		BridgeObject = NewObject<UMurimLobbyUIBridge>(this);
		BridgeObject->Initialize(this);
	}

	const FString LeftUrl = BuildHtmlFileUrl(TEXT("left_panel.html"));
	const FString RightUrl = BuildHtmlFileUrl(TEXT("right_panel.html"));

	// Build two independent transparent SWebBrowser side panels inside a SelfHitTestInvisible SOverlay.
	// The entire center viewport remains 100% open for native right-click orbit & mouse wheel zoom!
	SAssignNew(LeftBrowser, SWebBrowser)
		.InitialURL(TEXT("about:blank"))
		.ShowControls(false)
		.ShowAddressBar(false)
		.ShowErrorMessage(true)
		.ShowInitialThrobber(false)
		.SupportsTransparency(true)
		.SupportsThumbMouseButtonNavigation(false)
		.BackgroundColor(FColor(0, 0, 0, 0))
		.BrowserFrameRate(60)
		.OnSuppressContextMenu(FOnSuppressContextMenu::CreateLambda([]() { return true; }));

	SAssignNew(RightBrowser, SWebBrowser)
		.InitialURL(TEXT("about:blank"))
		.ShowControls(false)
		.ShowAddressBar(false)
		.ShowErrorMessage(true)
		.ShowInitialThrobber(false)
		.SupportsTransparency(true)
		.SupportsThumbMouseButtonNavigation(false)
		.BackgroundColor(FColor(0, 0, 0, 0))
		.BrowserFrameRate(60)
		.OnSuppressContextMenu(FOnSuppressContextMenu::CreateLambda([]() { return true; }));

	// Bind C++ bridge permanently BEFORE loading HTML so window.ue.murim is ready immediately
	LeftBrowser->BindUObject(TEXT("murim"), BridgeObject, true);
	RightBrowser->BindUObject(TEXT("murim"), BridgeObject, true);

	LeftBrowser->LoadURL(LeftUrl);
	RightBrowser->LoadURL(RightUrl);

	RootOverlayWidget =
		SNew(SOverlay)
		.Visibility(EVisibility::SelfHitTestInvisible)
		+ SOverlay::Slot()
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Fill)
		.Padding(FMargin(14.0f, 14.0f, 0.0f, 14.0f))
		[
			SAssignNew(LeftPanelBox, SBox)
			.WidthOverride(392.0f)
			[
				LeftBrowser.ToSharedRef()
			]
		]
		+ SOverlay::Slot()
		.HAlign(HAlign_Right)
		.VAlign(VAlign_Fill)
		.Padding(FMargin(0.0f, 14.0f, 14.0f, 14.0f))
		[
			SAssignNew(RightPanelBox, SBox)
			.WidthOverride(332.0f)
			[
				RightBrowser.ToSharedRef()
			]
		];

	Viewport->AddViewportWidgetContent(RootOverlayWidget.ToSharedRef(), 50);
	bOverlayMounted = true;

	// Pre-warm Female CustomizableObject from DDC asynchronously so Male <-> Female lobby toggle is instant
	if (UCustomizableObject* FemaleCO = LoadObject<UCustomizableObject>(nullptr, TEXT("/Game/MurimSim/Mutable/CO_MurimBase_Female.CO_MurimBase_Female")))
	{
		if (!FemaleCO->IsCompiled())
		{
			FCompileParams WarmParams;
			WarmParams.bSkipIfCompiled = true;
			WarmParams.bSkipIfNotOutOfDate = true;
			WarmParams.bAsync = true;
			FemaleCO->Compile(WarmParams);
		}
	}

	// Ensure mouse cursor stays visible & GameAndUI input mode allows orbiting in center viewport
	if (APlayerController* PC = World->GetFirstPlayerController())
	{
		PC->bShowMouseCursor = true;
		FInputModeGameAndUI InputMode;
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		InputMode.SetHideCursorDuringCapture(false);
		PC->SetInputMode(InputMode);
		if (AActor* StudioCam = ResolveStudioCameraActor())
		{
			PC->SetViewTarget(StudioCam);
		}
	}

	UE_LOG(LogMurimWebUI, Display, TEXT("MurimLobbyWebUI mounted: Left=%s | Right=%s"), *LeftUrl, *RightUrl);
}

void UMurimLobbyWebUISubsystem::UnmountWebOverlay()
{
	if (!bOverlayMounted)
	{
		return;
	}
	if (LeftBrowser.IsValid() && BridgeObject)
	{
		LeftBrowser->UnbindUObject(TEXT("murim"), BridgeObject, true);
	}
	if (RightBrowser.IsValid() && BridgeObject)
	{
		RightBrowser->UnbindUObject(TEXT("murim"), BridgeObject, true);
	}

	UWorld* World = GetWorld();
	if (World && World->GetGameViewport() && RootOverlayWidget.IsValid())
	{
		World->GetGameViewport()->RemoveViewportWidgetContent(RootOverlayWidget.ToSharedRef());
	}

	RootOverlayWidget.Reset();
	LeftPanelBox.Reset();
	RightPanelBox.Reset();
	LeftBrowser.Reset();
	RightBrowser.Reset();
	bOverlayMounted = false;
}

void UMurimLobbyWebUISubsystem::SetLeftPanelCollapsed(bool bCollapsed)
{
	bLeftCollapsed = bCollapsed;
	if (LeftPanelBox.IsValid())
	{
		LeftPanelBox->SetWidthOverride(bCollapsed ? 58.0f : 392.0f);
	}
}

void UMurimLobbyWebUISubsystem::SetRightPanelCollapsed(bool bCollapsed)
{
	bRightCollapsed = bCollapsed;
	if (RightPanelBox.IsValid())
	{
		RightPanelBox->SetWidthOverride(bCollapsed ? 58.0f : 332.0f);
	}
}

void UMurimLobbyWebUISubsystem::ReloadBrowsers()
{
	if (LeftBrowser.IsValid())
	{
		LeftBrowser->LoadURL(BuildHtmlFileUrl(TEXT("left_panel.html")));
	}
	if (RightBrowser.IsValid())
	{
		RightBrowser->LoadURL(BuildHtmlFileUrl(TEXT("right_panel.html")));
	}
}

void UMurimLobbyWebUISubsystem::BroadcastJsEvent(const FString& JsCode)
{
	if (LeftBrowser.IsValid())
	{
		LeftBrowser->ExecuteJavascript(JsCode);
	}
	if (RightBrowser.IsValid())
	{
		RightBrowser->ExecuteJavascript(JsCode);
	}
}

bool UMurimLobbyWebUISubsystem::CaptureWebPanelToPng(bool bRightPanel, const FString& OutputFilePath, int32 HeightPx)
{
#if WITH_EDITOR
	TSharedPtr<SWidget> TargetWidget = bRightPanel
		? StaticCastSharedPtr<SWidget>(RightPanelBox)
		: StaticCastSharedPtr<SWidget>(LeftPanelBox);
	if (!TargetWidget.IsValid())
	{
		return false;
	}

	const int32 WidthPx = bRightPanel
		? (bRightCollapsed ? 58 : 332)
		: (bLeftCollapsed ? 58 : 392);
	const int32 SafeH = FMath::Clamp(HeightPx, 400, 1440);

	UTextureRenderTarget2D* RT = NewObject<UTextureRenderTarget2D>();
	if (!RT)
	{
		return false;
	}
	RT->RenderTargetFormat = RTF_RGBA8;
	RT->ClearColor = FLinearColor(0.06f, 0.07f, 0.09f, 1.0f);
	RT->bAutoGenerateMips = false;
	RT->InitAutoFormat(WidthPx, SafeH);
	RT->UpdateResourceImmediate(true);

	FWidgetRenderer* Renderer = new FWidgetRenderer(true, false);
	Renderer->DrawWidget(RT, TargetWidget.ToSharedRef(), FVector2D(WidthPx, SafeH), 0.0f, false);
	FlushRenderingCommands();
	delete Renderer;

	FTextureRenderTargetResource* RTRes = RT->GameThread_GetRenderTargetResource();
	if (!RTRes)
	{
		return false;
	}

	TArray<FColor> Pixels;
	if (!RTRes->ReadPixels(Pixels) || Pixels.Num() != WidthPx * SafeH)
	{
		return false;
	}
	for (FColor& P : Pixels)
	{
		P.A = 255;
	}

	IImageWrapperModule& ImgMod = FModuleManager::LoadModuleChecked<IImageWrapperModule>(FName("ImageWrapper"));
	TSharedPtr<IImageWrapper> Wrapper = ImgMod.CreateImageWrapper(EImageFormat::PNG);
	if (!Wrapper.IsValid() || !Wrapper->SetRaw(Pixels.GetData(), Pixels.Num() * sizeof(FColor), WidthPx, SafeH, ERGBFormat::BGRA, 8))
	{
		return false;
	}

	const TArray64<uint8>& PngData = Wrapper->GetCompressed(0);
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(OutputFilePath), true);
	return FFileHelper::SaveArrayToFile(PngData, *OutputFilePath);
#else
	return false;
#endif
}
