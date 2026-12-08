#pragma once

#include "CoreMinimal.h"
#include "OORTypes.generated.h"

UENUM(BlueprintType)
enum class EOORDifficulty : uint8
{
	Easy,
	Normal,
	Hard
};

/** Every number the difficulty setting changes, in one place. */
USTRUCT(BlueprintType)
struct FOORDifficultyTuning
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) float RobotHealth = 100.f;
	UPROPERTY(BlueprintReadOnly) float RobotDamage = 9.f;
	UPROPERTY(BlueprintReadOnly) float RobotSpreadDeg = 4.5f;
	UPROPERTY(BlueprintReadOnly) float RobotReactionTime = 0.75f;
	UPROPERTY(BlueprintReadOnly) float RobotBurstInterval = 1.6f;
	UPROPERTY(BlueprintReadOnly) float RobotSightRange = 3200.f;
	UPROPERTY(BlueprintReadOnly) float RobotMoveSpeed = 380.f;
	UPROPERTY(BlueprintReadOnly) int32 RobotBurstSize = 3;
	UPROPERTY(BlueprintReadOnly) float PlayerMaxHealth = 100.f;
	UPROPERTY(BlueprintReadOnly) float PlayerRegenPerSec = 4.f;
	UPROPERTY(BlueprintReadOnly) int32 StartReserveAmmo = 48;
	UPROPERTY(BlueprintReadOnly) bool bSpawnHardOnlyRobots = false;

	static FOORDifficultyTuning For(EOORDifficulty D)
	{
		FOORDifficultyTuning T;
		switch (D)
		{
		case EOORDifficulty::Easy:
			T.RobotHealth = 70.f; T.RobotDamage = 5.f; T.RobotSpreadDeg = 7.5f; T.RobotReactionTime = 1.2f;
			T.RobotBurstInterval = 2.2f; T.RobotSightRange = 2500.f; T.RobotMoveSpeed = 300.f; T.RobotBurstSize = 2;
			T.PlayerMaxHealth = 150.f; T.PlayerRegenPerSec = 8.f; T.StartReserveAmmo = 84;
			break;
		case EOORDifficulty::Hard:
			T.RobotHealth = 140.f; T.RobotDamage = 14.f; T.RobotSpreadDeg = 2.5f; T.RobotReactionTime = 0.4f;
			T.RobotBurstInterval = 1.2f; T.RobotSightRange = 4000.f; T.RobotMoveSpeed = 450.f; T.RobotBurstSize = 4;
			T.PlayerMaxHealth = 100.f; T.PlayerRegenPerSec = 0.f; T.StartReserveAmmo = 36; T.bSpawnHardOnlyRobots = true;
			break;
		default:
			break;
		}
		return T;
	}
};

UENUM(BlueprintType)
enum class EOORMenuPage : uint8
{
	None,
	Main,
	Pause,
	Settings,
	Credits,
	Dead,
	Victory,
	Difficulty
};
