#include "OORLoadingScreen.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LevelStreaming.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "ContentStreaming.h"
#include "MoviePlayer.h"
#include "PipelineStateCache.h"
#include "UObject/UObjectGlobals.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/Text/STextBlock.h"
#include "Styling/CoreStyle.h"
#if WITH_EDITOR
#include "ShaderCompiler.h"
#include "AssetCompilingManager.h"
#endif

namespace
{
	const TCHAR* LoadingImagePath = TEXT("/Game/LastSignal/UI/T_LoadingMap.T_LoadingMap");
	constexpr double MinShowSeconds = 2.0;     // never flash the screen
	constexpr double StableSeconds = 0.75;     // everything must stay ready this long
	constexpr double TextureGraceSeconds = 8.0; // texture streaming may trickle; don't wait forever on it
	constexpr double MaxShowSeconds = 120.0;   // safety net

	float PartDone(int32 Remaining, int32& Peak)
	{
		Peak = FMath::Max(Peak, Remaining);
		return Peak > 0 ? 1.f - float(Remaining) / float(Peak) : 1.f;
	}
}

void UOORLoadingScreen::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (IsRunningDedicatedServer()) return;

	Background = LoadObject<UTexture2D>(nullptr, LoadingImagePath);
	if (Background)
	{
		BackgroundBrush.SetResourceObject(Background);
		BackgroundBrush.ImageSize = FVector2D(Background->GetSizeX(), Background->GetSizeY());
		BackgroundBrush.DrawAs = ESlateBrushDrawType::Image;
	}

	FCoreUObjectDelegates::PreLoadMap.AddUObject(this, &UOORLoadingScreen::OnPreLoadMap);
	FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &UOORLoadingScreen::OnPostLoadMap);
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UOORLoadingScreen::Tick), 0.f);
}

void UOORLoadingScreen::Deinitialize()
{
	FCoreUObjectDelegates::PreLoadMap.RemoveAll(this);
	FCoreUObjectDelegates::PostLoadMapWithWorld.RemoveAll(this);
	if (TickHandle.IsValid()) FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
	HideOverlay();
	Super::Deinitialize();
}

void UOORLoadingScreen::OnPreLoadMap(const FString& MapName)
{
	// Play-in-editor has its own flow; only the game itself gets the loading screen.
	if (GIsEditor) return;
	HideOverlay();
	bInMapLoad = true;
	Progress = TargetProgress = 0.f;
	PeakStreaming = PeakShaders = PeakAssets = PeakPSO = PeakTextures = 0;
	Status = NSLOCTEXT("OOR", "LoadWorld", "Loading the island...");

	if (IsMoviePlayerEnabled())
	{
		FLoadingScreenAttributes Attr;
		Attr.bAutoCompleteWhenLoadingCompletes = true;
		Attr.bMoviesAreSkippable = false;
		Attr.MinimumLoadingScreenDisplayTime = 0.f;
		Attr.WidgetLoadingScreen = MakeWidget();
		GetMoviePlayer()->SetupLoadingScreen(Attr);
	}
}

void UOORLoadingScreen::OnPostLoadMap(UWorld* World)
{
	if (GIsEditor || !World || !World->IsGameWorld()) return;
	bInMapLoad = false;
	LoadedWorld = World;
	TargetProgress = Progress = FMath::Max(TargetProgress, 0.15f);
	ShowOverlay();
}

void UOORLoadingScreen::ShowOverlay()
{
	if (Overlay.IsValid() || !GEngine || !GEngine->GameViewport) return;
	Overlay = MakeWidget();
	GEngine->GameViewport->AddViewportWidgetContent(Overlay.ToSharedRef(), 10000);
	ShownAt = FPlatformTime::Seconds();
	ReadySince = -1.0;
	CoreReadyAt = -1.0;
	Fade = 1.f;
	bFading = false;
	UE_LOG(LogTemp, Display, TEXT("OORLOAD overlay shown"));
}

void UOORLoadingScreen::HideOverlay()
{
	if (Overlay.IsValid() && GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(Overlay.ToSharedRef());
	}
	Overlay.Reset();
}

bool UOORLoadingScreen::CheckReady(UWorld* World, double Now)
{
	// 1) Sublevels the world wants loaded and shown.
	int32 PendingLevels = 0;
	for (ULevelStreaming* L : World->GetStreamingLevels())
	{
		if (L && L->ShouldBeLoaded() && (!L->IsLevelLoaded() || (L->ShouldBeVisible() && !L->IsLevelVisible()))) ++PendingLevels;
	}
	const bool bAsync = IsAsyncLoading();

	// 2) Shader and asset (mesh/texture) builds, when running from the editor binaries.
	int32 Shaders = 0, Assets = 0;
#if WITH_EDITOR
	if (GShaderCompilingManager) Shaders = GShaderCompilingManager->GetNumRemainingJobs();
	Assets = FAssetCompilingManager::Get().GetNumRemainingAssets();
#endif
	// 3) Pipeline-state precaching (the "Preparing ..." hitch source).
	const int32 PSO = int32(PipelineStateCache::NumActivePrecacheRequests());
	// 4) Texture/mesh streaming.
	const int32 Textures = int32(IStreamingManager::Get().GetNumWantingResources());

	const float FLevels = PartDone(PendingLevels + (bAsync ? 1 : 0), PeakStreaming);
	const float FShaders = PartDone(Shaders, PeakShaders);
	const float FAssets = PartDone(Assets, PeakAssets);
	const float FPSO = PartDone(PSO, PeakPSO);
	const float FTex = PartDone(Textures, PeakTextures);
	TargetProgress = FMath::Max(TargetProgress, 0.15f + 0.85f * (0.25f * FLevels + 0.25f * FShaders + 0.15f * FAssets + 0.2f * FPSO + 0.15f * FTex));

	const bool bCoreReady = PendingLevels == 0 && !bAsync && Shaders == 0 && Assets == 0 && PSO == 0;
	if (PendingLevels > 0 || bAsync) Status = FText::Format(NSLOCTEXT("OOR", "LoadLevels", "Streaming the island ({0} areas left)..."), FText::AsNumber(FMath::Max(PendingLevels, 1)));
	else if (Shaders > 0) Status = FText::Format(NSLOCTEXT("OOR", "LoadShaders", "Compiling shaders ({0} left)..."), FText::AsNumber(Shaders));
	else if (Assets > 0) Status = FText::Format(NSLOCTEXT("OOR", "LoadAssets", "Building assets ({0} left)..."), FText::AsNumber(Assets));
	else if (PSO > 0) Status = FText::Format(NSLOCTEXT("OOR", "LoadPSO", "Preparing graphics ({0} left)..."), FText::AsNumber(PSO));
	else if (Textures > 0) Status = NSLOCTEXT("OOR", "LoadTextures", "Streaming textures...");
	else Status = NSLOCTEXT("OOR", "LoadDone", "Ready");

	if (!bCoreReady) { CoreReadyAt = -1.0; return false; }
	if (CoreReadyAt < 0.0) CoreReadyAt = Now;
	return Textures == 0 || Now - CoreReadyAt > TextureGraceSeconds;
}

bool UOORLoadingScreen::Tick(float DeltaTime)
{
	Progress = FMath::FInterpTo(Progress, TargetProgress, DeltaTime, 3.f);
	if (!Overlay.IsValid()) return true;

	UWorld* World = LoadedWorld.Get();
	const double Now = FPlatformTime::Seconds();
	if (bFading)
	{
		Fade = FMath::Max(0.f, Fade - DeltaTime * 2.f);
		if (Fade <= 0.f)
		{
			HideOverlay();
			UE_LOG(LogTemp, Display, TEXT("OORLOAD hidden after %.1fs"), Now - ShownAt);
		}
		return true;
	}

	const FString Before = Status.ToString();
	const bool bReady = !World || CheckReady(World, Now);
	if (Status.ToString() != Before) UE_LOG(LogTemp, Display, TEXT("OORLOAD %.1fs %s (%.0f%%)"), Now - ShownAt, *Status.ToString(), TargetProgress * 100.f);
	if (bReady) { if (ReadySince < 0.0) ReadySince = Now; }
	else ReadySince = -1.0;

	const bool bDone = (bReady && Now - ReadySince >= StableSeconds && Now - ShownAt >= MinShowSeconds) || Now - ShownAt > MaxShowSeconds;
	if (bDone)
	{
		TargetProgress = 1.f;
		Progress = 1.f;
		Status = NSLOCTEXT("OOR", "LoadDone", "Ready");
		bFading = true;
		UE_LOG(LogTemp, Display, TEXT("OORLOAD ready after %.1fs"), Now - ShownAt);
	}
	return true;
}

TSharedRef<SWidget> UOORLoadingScreen::MakeWidget()
{
	const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
	TWeakObjectPtr<UOORLoadingScreen> Self(this);

	return SNew(SBorder)
		.BorderImage(White)
		.BorderBackgroundColor(FLinearColor(0.02f, 0.03f, 0.03f, 1.f))
		.Padding(0.f)
		.Visibility(EVisibility::Visible)
		.ColorAndOpacity_Lambda([Self]() { return FLinearColor(1.f, 1.f, 1.f, Self.IsValid() ? Self->Fade : 1.f); })
		[
			SNew(SOverlay)
			// Top view of the island, filling the screen.
			+ SOverlay::Slot()
			[
				SNew(SScaleBox)
				.Stretch(EStretch::ScaleToFill)
				[
					SNew(SImage).Image(Background ? &BackgroundBrush : White)
					.ColorAndOpacity(Background ? FLinearColor::White : FLinearColor(0.05f, 0.08f, 0.07f, 1.f))
				]
			]
			// Darken the bottom so the text reads.
			+ SOverlay::Slot().VAlign(VAlign_Bottom)
			[
				SNew(SBorder)
				.BorderImage(White)
				.BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.62f))
				.Padding(FMargin(56.f, 26.f, 56.f, 34.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock)
						.Text(NSLOCTEXT("OOR", "LoadTitle", "OUT OF RANGE"))
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 34))
						.ColorAndOpacity(FLinearColor(0.96f, 0.78f, 0.36f, 1.f))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 14.f)
					[
						SNew(STextBlock)
						.Text_Lambda([Self]() { return Self.IsValid() ? Self->Status : FText::GetEmpty(); })
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 15))
						.ColorAndOpacity(FLinearColor(0.85f, 0.88f, 0.86f, 1.f))
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SBox).HeightOverride(6.f)
						[
							SNew(SProgressBar)
							.Percent_Lambda([Self]() -> TOptional<float> { return Self.IsValid() ? TOptional<float>(Self->Progress) : TOptional<float>(); })
							.FillColorAndOpacity(FLinearColor(0.96f, 0.78f, 0.36f, 1.f))
						]
					]
				]
			]
		];
}
