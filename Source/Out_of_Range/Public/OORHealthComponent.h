#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "OORHealthComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOORDamagedSignature, float, Damage, AActor*, Instigator);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOORDeathSignature, AActor*, Killer);

UCLASS(ClassGroup = (OutOfRange), meta = (BlueprintSpawnableComponent))
class OUT_OF_RANGE_API UOORHealthComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UOORHealthComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite) float MaxHealth = 100.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) float Health = 100.f;
	/** Health per second, starts after RegenDelay seconds without damage. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float RegenPerSec = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float RegenDelay = 5.f;
	UPROPERTY(BlueprintReadOnly) bool bDead = false;
	UPROPERTY(BlueprintReadWrite) bool bInvulnerable = false;

	UPROPERTY(BlueprintAssignable) FOORDamagedSignature OnDamaged;
	UPROPERTY(BlueprintAssignable) FOORDeathSignature OnDeath;

	UFUNCTION(BlueprintCallable) void ApplyDamage(float Amount, AActor* Instigator);
	UFUNCTION(BlueprintCallable) void Heal(float Amount);
	UFUNCTION(BlueprintCallable) void ResetHealth(float NewMax);
	UFUNCTION(BlueprintPure) float GetFraction() const { return MaxHealth > 0.f ? Health / MaxHealth : 0.f; }

	float TimeSinceDamage = 100.f;

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UFUNCTION() void HandleAnyDamage(AActor* DamagedActor, float Damage, const UDamageType* DamageType, AController* InstigatedBy, AActor* DamageCauser);
};
