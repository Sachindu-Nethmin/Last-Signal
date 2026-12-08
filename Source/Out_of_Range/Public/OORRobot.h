#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "OORTypes.h"
#include "OORRobot.generated.h"

class UOORHealthComponent;
class UStaticMeshComponent;
class UPointLightComponent;
class USoundBase;
class UNiagaraSystem;
class UMaterialInstanceDynamic;
class UMaterialInterface;

UENUM(BlueprintType)
enum class EOORRobotState : uint8
{
	Patrol,
	Investigate,
	Combat,
	Search,
	Dead
};

/**
 * Security robot left over from the island's abandoned factory.
 * Body is the mannequin rig dressed in robot materials; the brain lives in AOORRobotAIController.
 */
UCLASS()
class OUT_OF_RANGE_API AOORRobot : public ACharacter
{
	GENERATED_BODY()
public:
	AOORRobot();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UOORHealthComponent> Health;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> Gun;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> Visor;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UPointLightComponent> EyeLight;

	/** Holds its post instead of wandering. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Robot") bool bStationary = false;
	/** Only appears on Hard difficulty. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Robot") bool bHardOnly = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Robot") float PatrolRadius = 1200.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Robot") float FieldOfViewDeg = 140.f;

	UPROPERTY(EditAnywhere, Category = "Robot|Look") TSoftObjectPtr<UMaterialInterface> BodyMaterial;
	UPROPERTY(EditAnywhere, Category = "Robot|Look") TSoftObjectPtr<UMaterialInterface> VisorMaterial;
	UPROPERTY(EditAnywhere, Category = "Robot|FX") TSoftObjectPtr<USoundBase> ShootSound;
	UPROPERTY(EditAnywhere, Category = "Robot|FX") TSoftObjectPtr<USoundBase> AlertSound;
	UPROPERTY(EditAnywhere, Category = "Robot|FX") TSoftObjectPtr<USoundBase> DeathSound;
	UPROPERTY(EditAnywhere, Category = "Robot|FX") TSoftObjectPtr<UNiagaraSystem> MuzzleFlash;
	UPROPERTY(EditAnywhere, Category = "Robot|FX") TSoftObjectPtr<UNiagaraSystem> DeathFX;

	UPROPERTY(BlueprintReadOnly) FOORDifficultyTuning Tuning;
	UPROPERTY(BlueprintReadOnly) FVector HomeLocation;
	/** World time until which KITE has this robot marked on the HUD. */
	float MarkedUntil = -1.f;

	void ApplyTuning(const FOORDifficultyTuning& InTuning);
	void TakeShot(float Damage, AActor* Shooter, const FVector& Point, const FVector& Dir);
	/** Fires one round at Target with the current difficulty's spread. Returns true on hit. */
	bool FireAt(APawn* Target);
	void SetStateVisual(EOORRobotState State);
	void ReviveForRetry();

	UFUNCTION(BlueprintPure) bool IsDead() const;
	FVector GetEyeLocation() const;

protected:
	virtual void BeginPlay() override;
	UFUNCTION() void HandleDeath(AActor* Killer);

private:
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> VisorMID;
	FVector LastHitDir = FVector::ForwardVector;
};
