#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "GameFramework/SaveGame.h"
#include "OORTypes.h"
#include "OORGameInstance.generated.h"

/** Player settings and the story checkpoint, kept on disk between sessions. */
UCLASS()
class OUT_OF_RANGE_API UOORSaveGame : public USaveGame
{
	GENERATED_BODY()
public:
	UPROPERTY() EOORDifficulty Difficulty = EOORDifficulty::Normal;
	UPROPERTY() float MouseSensitivity = 1.f;
	UPROPERTY() float MasterVolume = 1.f;
	UPROPERTY() bool bInvertY = false;
	UPROPERTY() int32 GraphicsQuality = 2;
	UPROPERTY() bool bFullscreen = true;
	UPROPERTY() bool bShowFPS = false;

	// Checkpoint ("Continue")
	UPROPERTY() bool bHasCheckpoint = false;
	UPROPERTY() FVector CheckpointLocation = FVector::ZeroVector;
	UPROPERTY() FRotator CheckpointRotation = FRotator::ZeroRotator;
	UPROPERTY() int32 StoryStage = 0;
	UPROPERTY() EOORDifficulty CheckpointDifficulty = EOORDifficulty::Normal;
};

UCLASS()
class OUT_OF_RANGE_API UOORGameInstance : public UGameInstance
{
	GENERATED_BODY()
public:
	virtual void Init() override;

	UFUNCTION(BlueprintCallable) UOORSaveGame* GetSave();
	UFUNCTION(BlueprintCallable) void SaveNow();
	UFUNCTION(BlueprintCallable) void ApplySettings();
	UFUNCTION(BlueprintCallable) FOORDifficultyTuning GetTuning() const;

	/** Set by the main menu before the world reloads; read once by the director. */
	UPROPERTY() bool bSkipMainMenuOnce = false;
	UPROPERTY() bool bContinueFromCheckpoint = false;

private:
	UPROPERTY() TObjectPtr<UOORSaveGame> Save;
};
