#include "OORPickup.h"
#include "OORPlayerCombatComponent.h"
#include "OORHealthComponent.h"
#include "OORDirector.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "UObject/ConstructorHelpers.h"

AOORPickup::AOORPickup()
{
	PrimaryActorTick.bCanEverTick = true;
	Trigger = CreateDefaultSubobject<USphereComponent>(TEXT("Trigger"));
	Trigger->InitSphereRadius(90.f);
	Trigger->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
	RootComponent = Trigger;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Trigger);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (Cube.Succeeded()) Mesh->SetStaticMesh(Cube.Object);

	Glow = CreateDefaultSubobject<UPointLightComponent>(TEXT("Glow"));
	Glow->SetupAttachment(Trigger);
	Glow->SetIntensity(900.f);
	Glow->SetAttenuationRadius(220.f);
	Glow->SetCastShadows(false);
}

void AOORPickup::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyLook();
}

void AOORPickup::SetType(EOORPickupType NewType)
{
	Type = NewType;
	ApplyLook();
}

void AOORPickup::ApplyLook()
{
	const bool bAmmo = Type == EOORPickupType::Ammo;
	Mesh->SetRelativeScale3D(bAmmo ? FVector(0.32f, 0.2f, 0.18f) : FVector(0.34f, 0.26f, 0.14f));
	Glow->SetLightColor(bAmmo ? FLinearColor(1.f, 0.7f, 0.25f) : FLinearColor(0.3f, 1.f, 0.45f));
	const TCHAR* Path = bAmmo ? TEXT("/Game/LastSignal/Pickups/M_AmmoBox.M_AmmoBox") : TEXT("/Game/LastSignal/Pickups/M_MedKit.M_MedKit");
	if (UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, Path)) Mesh->SetMaterial(0, Mat);
}

void AOORPickup::BeginPlay()
{
	Super::BeginPlay();
	ApplyLook();
	BaseLocation = GetActorLocation();
	Phase = FMath::FRand() * 6.f;
	Trigger->OnComponentBeginOverlap.AddDynamic(this, &AOORPickup::OnOverlap);
}

void AOORPickup::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Phase += DeltaSeconds;
	Mesh->SetRelativeLocation(FVector(0.f, 0.f, 25.f + FMath::Sin(Phase * 2.f) * 6.f));
	Mesh->AddRelativeRotation(FRotator(0.f, 60.f * DeltaSeconds, 0.f));
}

void AOORPickup::OnOverlap(UPrimitiveComponent* Comp, AActor* Other, UPrimitiveComponent* OtherComp, int32 BodyIndex, bool bFromSweep, const FHitResult& Sweep)
{
	APawn* Pawn = Cast<APawn>(Other);
	if (!Pawn || !Pawn->IsPlayerControlled()) return;
	AOORDirector* D = AOORDirector::Get(this);
	if (Type == EOORPickupType::Ammo)
	{
		UOORPlayerCombatComponent* Gun = Pawn->FindComponentByClass<UOORPlayerCombatComponent>();
		if (!Gun) return;
		const int32 Amt = Amount > 0 ? Amount : 12;
		Gun->AddAmmo(Amt);
		if (D) D->Toast(FString::Printf(TEXT("+%d ROUNDS"), Amt));
	}
	else
	{
		UOORHealthComponent* H = Pawn->FindComponentByClass<UOORHealthComponent>();
		if (!H || H->Health >= H->MaxHealth) return;
		const int32 Amt = Amount > 0 ? Amount : 40;
		H->Heal(Amt);
		if (D) D->Toast(TEXT("MED KIT USED"));
	}
	Destroy();
}
