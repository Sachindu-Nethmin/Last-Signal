#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Containers/Ticker.h"
#include "Styling/SlateBrush.h"
#include "OORLoadingScreen.generated.h"

class UTexture2D;
class SWidget;

/**
 * Loading screen: a top view of the island with a status line and progress bar.
 * Shown by the movie player while a map loads, then kept over the game viewport until
 * sublevels, async loads, shader/asset compiles, PSO precaching and texture streaming settle.
 */
UCLASS()
class OUT_OF_RANGE_API UOORLoadingScreen : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** True while the loading screen is up (gameplay code can wait on it). */
	bool IsShowing() const { return Overlay.IsValid() || bInMapLoad; }

private:
	void OnPreLoadMap(const FString& MapName);
	void OnPostLoadMap(UWorld* World);
	bool Tick(float DeltaTime);

	TSharedRef<SWidget> MakeWidget();
	void ShowOverlay();
	void HideOverlay();

	/** Returns true when everything is ready; fills Status and the target progress. */
	bool CheckReady(UWorld* World, double Now);

	UPROPERTY() TObjectPtr<UTexture2D> Background;
	FSlateBrush BackgroundBrush;

	TSharedPtr<SWidget> Overlay;
	TWeakObjectPtr<UWorld> LoadedWorld;
	FTSTicker::FDelegateHandle TickHandle;

	bool bInMapLoad = false;
	double ShownAt = 0.0;
	double ReadySince = -1.0;
	double CoreReadyAt = -1.0;
	float Progress = 0.f;
	float TargetProgress = 0.f;
	float Fade = 1.f;
	bool bFading = false;
	FText Status;

	// Peak counts seen this load, so each part reports how far it has come.
	int32 PeakStreaming = 0;
	int32 PeakShaders = 0;
	int32 PeakAssets = 0;
	int32 PeakPSO = 0;
	int32 PeakTextures = 0;
};
