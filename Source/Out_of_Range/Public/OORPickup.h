#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OORPickup.generated.h"

class UStaticMeshComponent;
class USphereComponent;
class UPointLightComponent;

UENUM(BlueprintType)
enum class EOORPickupType : uint8
{
	Ammo,
	Health
};

/** Ammo box or med kit. Walk over it to take it. */
UCLASS()
class OUT_OF_RANGE_API AOORPickup : public AActor
{
	GENERATED_BODY()
public:
	AOORPickup();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup") EOORPickupType Type = EOORPickupType::Ammo;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup") int32 Amount = 0;

	UPROPERTY(VisibleAnywhere) TObjectPtr<USphereComponent> Trigger;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Mesh;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPointLightComponent> Glow;

	void SetType(EOORPickupType NewType);
	virtual void Tick(float DeltaSeconds) override;
	virtual void OnConstruction(const FTransform& Transform) override;

protected:
	virtual void BeginPlay() override;
	UFUNCTION() void OnOverlap(UPrimitiveComponent* Comp, AActor* Other, UPrimitiveComponent* OtherComp, int32 BodyIndex, bool bFromSweep, const FHitResult& Sweep);

private:
	void ApplyLook();
	FVector BaseLocation;
	float Phase = 0.f;
};
