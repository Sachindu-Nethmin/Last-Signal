#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OORTracer.generated.h"

class UStaticMeshComponent;
class UMaterialInstanceDynamic;

/** A short glowing bullet streak that fades in a few hundredths of a second. */
UCLASS()
class OUT_OF_RANGE_API AOORTracer : public AActor
{
	GENERATED_BODY()
public:
	AOORTracer();

	static void SpawnTracer(UWorld* World, const FVector& From, const FVector& To, const FLinearColor& Color, float Width);

	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Beam;

private:
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> MID;
	float Age = 0.f;
	float Life = 0.06f;
	FLinearColor BaseColor;
};
