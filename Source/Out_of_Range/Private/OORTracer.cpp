#include "OORTracer.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"
#include "Engine/World.h"

AOORTracer::AOORTracer()
{
	PrimaryActorTick.bCanEverTick = true;
	Beam = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Beam"));
	RootComponent = Beam;
	Beam->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Beam->SetCastShadow(false);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cyl(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (Cyl.Succeeded()) Beam->SetStaticMesh(Cyl.Object);
	InitialLifeSpan = 0.25f;
}

void AOORTracer::SpawnTracer(UWorld* World, const FVector& From, const FVector& To, const FLinearColor& Color, float Width)
{
	if (!World) return;
	const FVector Delta = To - From;
	const float Len = Delta.Size();
	if (Len < 50.f) return;
	// Only draw the far part of the streak so it does not cover the camera.
	const FVector Start = From + Delta.GetSafeNormal() * FMath::Min(60.f, Len * 0.2f);
	const FVector Mid = (Start + To) * 0.5f;
	const float L = (To - Start).Size();
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FRotator Rot = FRotationMatrix::MakeFromZ(Delta.GetSafeNormal()).Rotator();
	AOORTracer* T = World->SpawnActor<AOORTracer>(AOORTracer::StaticClass(), Mid, Rot, P);
	if (!T) return;
	T->SetActorScale3D(FVector(Width * 0.02f, Width * 0.02f, L / 100.f));
	T->BaseColor = Color;
	UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/LastSignal/FX/M_Tracer.M_Tracer"));
	if (Mat)
	{
		T->MID = UMaterialInstanceDynamic::Create(Mat, T);
		T->MID->SetVectorParameterValue(TEXT("Color"), Color * 30.f);
		T->Beam->SetMaterial(0, T->MID);
	}
}

void AOORTracer::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	const float A = FMath::Clamp(1.f - Age / Life, 0.f, 1.f);
	if (MID) MID->SetVectorParameterValue(TEXT("Color"), BaseColor * 30.f * A);
	if (Age >= Life) Destroy();
}
