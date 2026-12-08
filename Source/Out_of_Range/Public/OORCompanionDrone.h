#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OORCompanionDrone.generated.h"

class USkeletalMeshComponent;
class UPointLightComponent;
class UAudioComponent;
class UNiagaraSystem;
class USoundBase;
class AOORRobot;

/**
 * KITE — the player's recon drone. Uses the Advanced Companion Drone System art (Aeris mesh,
 * engine/shot sounds, heal and trace FX); behaviour is our own:
 *  - follows over the player's shoulder and keeps line of sight,
 *  - auto-spots robots it can see and marks them on the HUD,
 *  - F = active ping: marks every robot within range for a few seconds (cooldown),
 *  - emergency field repair when the player's health drops low (cooldown scales with difficulty).
 */
UCLASS()
class OUT_OF_RANGE_API AOORCompanionDrone : public AActor
{
	GENERATED_BODY()

public:
	AOORCompanionDrone();

	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USkeletalMeshComponent> Body;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPointLightComponent> Lamp;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UAudioComponent> Engine;

	UPROPERTY(EditAnywhere, Category = "Drone") FVector FollowOffset = FVector(-110.f, 95.f, 120.f);
	UPROPERTY(EditAnywhere, Category = "Drone") float SpotRange = 3200.f;
	UPROPERTY(EditAnywhere, Category = "Drone") float PingRange = 4500.f;
	UPROPERTY(EditAnywhere, Category = "Drone") float PingCooldown = 20.f;
	UPROPERTY(EditAnywhere, Category = "Drone") float PingMarkTime = 8.f;
	UPROPERTY(EditAnywhere, Category = "Drone") float HealAmount = 45.f;
	UPROPERTY(EditAnywhere, Category = "Drone") float HealThreshold = 0.35f;

	/** Active ping. Returns number of robots marked (or -1 if on cooldown). */
	int32 Ping();
	float GetPingCooldownLeft() const;
	float GetHealCooldownLeft() const;
	float GetHealCooldown() const;

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	void Spot();
	void TryHeal();
	void PlayTrace(const FVector& To);

	UPROPERTY() TObjectPtr<UNiagaraSystem> HealFX;
	UPROPERTY() TObjectPtr<UNiagaraSystem> TraceFX;
	UPROPERTY() TObjectPtr<USoundBase> PingSound;
	UPROPERTY() TObjectPtr<USoundBase> HealSound;
	UPROPERTY() TObjectPtr<USoundBase> DeniedSound;

	FVector Velocity = FVector::ZeroVector;
	float SpotTimer = 0.f;
	float LastPing = -1000.f;
	float LastHeal = -1000.f;
	float HealRemaining = 0.f;
	float NextBusyLine = 0.f;
	float LookYaw = 0.f;
};
