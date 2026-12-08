#include "OORHealthComponent.h"
#include "GameFramework/Actor.h"

UOORHealthComponent::UOORHealthComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UOORHealthComponent::BeginPlay()
{
	Super::BeginPlay();
	Health = MaxHealth;
	if (AActor* Owner = GetOwner())
	{
		Owner->OnTakeAnyDamage.AddUniqueDynamic(this, &UOORHealthComponent::HandleAnyDamage);
	}
}

void UOORHealthComponent::HandleAnyDamage(AActor* DamagedActor, float Damage, const UDamageType* DamageType, AController* InstigatedBy, AActor* DamageCauser)
{
	ApplyDamage(Damage, DamageCauser);
}

void UOORHealthComponent::ApplyDamage(float Amount, AActor* Instigator)
{
	if (bDead || bInvulnerable || Amount <= 0.f) return;
	Health = FMath::Max(0.f, Health - Amount);
	TimeSinceDamage = 0.f;
	OnDamaged.Broadcast(Amount, Instigator);
	if (Health <= 0.f)
	{
		bDead = true;
		OnDeath.Broadcast(Instigator);
	}
}

void UOORHealthComponent::Heal(float Amount)
{
	if (bDead) return;
	Health = FMath::Min(MaxHealth, Health + Amount);
}

void UOORHealthComponent::ResetHealth(float NewMax)
{
	MaxHealth = NewMax;
	Health = NewMax;
	bDead = false;
	TimeSinceDamage = 100.f;
}

void UOORHealthComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	TimeSinceDamage += DeltaTime;
	if (!bDead && RegenPerSec > 0.f && TimeSinceDamage > RegenDelay && Health < MaxHealth)
	{
		Health = FMath::Min(MaxHealth, Health + RegenPerSec * DeltaTime);
	}
}
