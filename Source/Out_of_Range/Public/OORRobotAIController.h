#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "OORRobot.h"
#include "OORRobotAIController.generated.h"

/**
 * Hand-written robot brain (finite state machine):
 *   Patrol -> (sees player, awareness fills) -> Combat
 *   Patrol -> (hears a shot / squad call) -> Investigate -> Search -> Patrol
 *   Combat -> (loses sight 3s) -> Search -> Patrol
 * Combat keeps a preferred range, strafes between bursts, takes cover distance
 * when hurt and calls nearby robots in.
 */
UCLASS()
class OUT_OF_RANGE_API AOORRobotAIController : public AAIController
{
	GENERATED_BODY()
public:
	AOORRobotAIController();

	virtual void Tick(float DeltaSeconds) override;
	virtual void OnPossess(APawn* InPawn) override;

	void HearNoise(const FVector& Location, bool bFromSquad);
	void OnHurt(AActor* Shooter);
	void OnOwnerDied();
	void ResetToPatrol();

	UFUNCTION(BlueprintPure) EOORRobotState GetState() const { return State; }
	UFUNCTION(BlueprintPure) float GetAwareness() const { return Awareness; }

private:
	void SetState(EOORRobotState NewState);
	bool CanSeePlayer(APawn* Player, float& OutDist) const;
	void TickPatrol(float Dt, APawn* Player, bool bSees, float Dist);
	void TickCombat(float Dt, APawn* Player, bool bSees, float Dist);
	void TickSearch(float Dt, APawn* Player, bool bSees, float Dist);
	void GoTo(const FVector& Dest, float Acceptance = 80.f);
	void CallSquad(const FVector& Where);
	APawn* GetPlayer() const;

	UPROPERTY() TObjectPtr<AOORRobot> Robot;

	EOORRobotState State = EOORRobotState::Patrol;
	float Awareness = 0.f;
	float StateTime = 0.f;
	float WaitTimer = 0.f;
	float TimeSinceSeen = 100.f;
	float BurstCooldown = 0.f;
	float ShotTimer = 0.f;
	int32 ShotsLeftInBurst = 0;
	float StrafeTimer = 0.f;
	float SenseTimer = 0.f;
	bool bCachedSees = false;
	float CachedDist = 0.f;
	FVector LastKnownPlayer = FVector::ZeroVector;
	FVector MoveGoal = FVector::ZeroVector;
	bool bHasMoveGoal = false;
	bool bDirectSteer = false;
};
