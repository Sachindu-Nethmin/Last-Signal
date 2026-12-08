#include "OORRobot.h"
#include "OORRobotAIController.h"
#include "OORHealthComponent.h"
#include "OORTracer.h"
#include "OORPickup.h"
#include "OORDirector.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "UObject/ConstructorHelpers.h"
#include "Animation/AnimInstance.h"
#include "Engine/World.h"

AOORRobot::AOORRobot()
{
	PrimaryActorTick.bCanEverTick = false;
	AIControllerClass = AOORRobotAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;

	GetCapsuleComponent()->InitCapsuleSize(38.f, 92.f);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);

	static ConstructorHelpers::FObjectFinder<USkeletalMesh> Body(TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"));
	// First Person template shooter-NPC rifle animation: rifle aim upper body over walk/run.
	static ConstructorHelpers::FClassFinder<UAnimInstance> Anim(TEXT("/Game/Variant_Shooter/Anims/ABP_TP_Rifle"));
	USkeletalMeshComponent* M = GetMesh();
	if (Body.Succeeded()) M->SetSkeletalMesh(Body.Object);
	if (Anim.Succeeded()) M->SetAnimInstanceClass(Anim.Class);
	M->SetRelativeLocation(FVector(0.f, 0.f, -92.f));
	M->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
	M->SetCollisionProfileName(TEXT("CharacterMesh"));
	M->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	M->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	M->SetGenerateOverlapEvents(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));

	// The template rifle sits in the mannequin's HandGrip_R socket, as the template's shooter NPCs carry it.
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Rifle(TEXT("/Game/Weapons/Rifle/Meshes/SM_Rifle.SM_Rifle"));
	Gun = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Gun"));
	Gun->SetupAttachment(M, TEXT("HandGrip_R"));
	if (Rifle.Succeeded()) Gun->SetStaticMesh(Rifle.Object);
	else if (Cube.Succeeded()) Gun->SetStaticMesh(Cube.Object);
	Gun->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Gun->SetCastShadow(true);

	Visor = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Visor"));
	Visor->SetupAttachment(M, TEXT("head"));
	if (Cube.Succeeded()) Visor->SetStaticMesh(Cube.Object);
	Visor->SetRelativeLocation(FVector(9.f, 11.f, 0.f));
	Visor->SetRelativeScale3D(FVector(0.05f, 0.04f, 0.16f));
	Visor->SetRelativeRotation(FRotator(0.f, 0.f, 0.f));
	Visor->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	EyeLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("EyeLight"));
	EyeLight->SetupAttachment(M, TEXT("head"));
	EyeLight->SetRelativeLocation(FVector(10.f, 22.f, 0.f));
	EyeLight->SetIntensity(1200.f);
	EyeLight->SetAttenuationRadius(260.f);
	EyeLight->SetCastShadows(false);
	EyeLight->SetLightColor(FLinearColor(0.2f, 0.9f, 1.f));

	Health = CreateDefaultSubobject<UOORHealthComponent>(TEXT("Health"));

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bOrientRotationToMovement = true;
	Move->bUseControllerDesiredRotation = false;
	Move->RotationRate = FRotator(0.f, 360.f, 0.f);
	Move->MaxWalkSpeed = 380.f;
	bUseControllerRotationYaw = false;

	BodyMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/LastSignal/Robots/M_RobotBody.M_RobotBody")));
	VisorMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/LastSignal/Robots/M_RobotVisor.M_RobotVisor")));
	ShootSound = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/AdvancedCompanionDroneSystem/Sounds/Cues/SC_SkillShotGun1.SC_SkillShotGun1")));
	MuzzleFlash = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT("/Game/AdvancedCompanionDroneSystem/Particles/NS_MuzzleFlash.NS_MuzzleFlash")));
}

void AOORRobot::BeginPlay()
{
	Super::BeginPlay();
	HomeLocation = GetActorLocation();
	Health->OnDeath.AddDynamic(this, &AOORRobot::HandleDeath);

	if (UMaterialInterface* BM = BodyMaterial.LoadSynchronous())
	{
		for (int32 i = 0; i < GetMesh()->GetNumMaterials(); ++i) GetMesh()->SetMaterial(i, BM);
	}
	if (UMaterialInterface* VM = VisorMaterial.LoadSynchronous())
	{
		VisorMID = UMaterialInstanceDynamic::Create(VM, this);
		Visor->SetMaterial(0, VisorMID);
	}
	SetStateVisual(EOORRobotState::Patrol);
}

bool AOORRobot::IsDead() const
{
	return Health && Health->bDead;
}

FVector AOORRobot::GetEyeLocation() const
{
	return GetMesh()->DoesSocketExist(TEXT("head")) ? GetMesh()->GetSocketLocation(TEXT("head")) : GetActorLocation() + FVector(0, 0, 70);
}

void AOORRobot::ApplyTuning(const FOORDifficultyTuning& InTuning)
{
	Tuning = InTuning;
	Health->ResetHealth(Tuning.RobotHealth);
	GetCharacterMovement()->MaxWalkSpeed = Tuning.RobotMoveSpeed;
}

void AOORRobot::SetStateVisual(EOORRobotState State)
{
	FLinearColor C(0.25f, 0.95f, 1.f);
	switch (State)
	{
	case EOORRobotState::Investigate:
	case EOORRobotState::Search: C = FLinearColor(1.f, 0.6f, 0.05f); break;
	case EOORRobotState::Combat: C = FLinearColor(1.f, 0.05f, 0.02f); break;
	case EOORRobotState::Dead: C = FLinearColor::Black; break;
	default: break;
	}
	EyeLight->SetLightColor(C);
	EyeLight->SetVisibility(State != EOORRobotState::Dead);
	if (VisorMID) VisorMID->SetVectorParameterValue(TEXT("Color"), C * 40.f);
}

void AOORRobot::TakeShot(float Damage, AActor* Shooter, const FVector& Point, const FVector& Dir)
{
	if (IsDead()) return;
	LastHitDir = Dir;
	Health->ApplyDamage(Damage, Shooter);
	if (AOORRobotAIController* AIC = Cast<AOORRobotAIController>(GetController()))
	{
		AIC->OnHurt(Shooter);
	}
	AOORTracer::SpawnTracer(GetWorld(), Point - Dir * 2.f, Point + FMath::VRand() * 60.f, FLinearColor(1.f, 0.8f, 0.3f), 0.25f);
}

bool AOORRobot::FireAt(APawn* Target)
{
	UWorld* World = GetWorld();
	if (!World || !Target || IsDead()) return false;

	// Muzzle: front of the rifle along the robot's facing.
	const FBoxSphereBounds GB = Gun->Bounds;
	const FVector Muzzle = GB.Origin + GetActorForwardVector() * GB.BoxExtent.GetMax();
	const FVector Aim = Target->GetActorLocation() + FVector(0.f, 0.f, 35.f);
	const FVector Dir = FMath::VRandCone((Aim - Muzzle).GetSafeNormal(), FMath::DegreesToRadians(Tuning.RobotSpreadDeg));
	const float Range = Tuning.RobotSightRange * 1.3f;
	const FVector End = Muzzle + Dir * Range;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(OORRobotShot), false, this);
	Params.AddIgnoredActor(Target);
	FHitResult Hit;
	const bool bBlocked = World->LineTraceSingleByChannel(Hit, Muzzle, End, ECC_Visibility, Params);
	const FVector RayEnd = bBlocked ? Hit.ImpactPoint : End;

	// Does the ray pass through the target's capsule before the world blocks it?
	bool bHitTarget = false;
	FVector HitPoint = RayEnd;
	if (const ACharacter* TC = Cast<ACharacter>(Target))
	{
		const UCapsuleComponent* Cap = TC->GetCapsuleComponent();
		const float R = Cap->GetScaledCapsuleRadius() + 6.f;
		const float HH = Cap->GetScaledCapsuleHalfHeight();
		const FVector C = Cap->GetComponentLocation();
		FVector OnRay, OnAxis;
		FMath::SegmentDistToSegmentSafe(Muzzle, RayEnd, C - FVector(0, 0, HH - R), C + FVector(0, 0, HH - R), OnRay, OnAxis);
		if (FVector::Dist(OnRay, OnAxis) <= R)
		{
			bHitTarget = true;
			HitPoint = OnRay;
		}
	}

	if (bHitTarget)
	{
		UGameplayStatics::ApplyDamage(Target, Tuning.RobotDamage, GetController(), this, nullptr);
		if (AOORDirector* D = AOORDirector::Get(this)) D->NotifyPlayerHitFrom(GetActorLocation());
	}

	AOORTracer::SpawnTracer(World, Muzzle, HitPoint, FLinearColor(1.f, 0.15f, 0.05f), 0.8f);
	if (UNiagaraSystem* FX = MuzzleFlash.LoadSynchronous())
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, FX, Muzzle, Dir.Rotation());
	}
	if (USoundBase* S = ShootSound.LoadSynchronous())
	{
		UGameplayStatics::PlaySoundAtLocation(this, S, Muzzle, 0.9f, FMath::FRandRange(0.85f, 1.0f));
	}
	return bHitTarget;
}

void AOORRobot::HandleDeath(AActor* Killer)
{
	SetStateVisual(EOORRobotState::Dead);
	if (AOORRobotAIController* AIC = Cast<AOORRobotAIController>(GetController()))
	{
		AIC->OnOwnerDied();
	}
	GetCharacterMovement()->DisableMovement();
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	USkeletalMeshComponent* M = GetMesh();
	M->SetCollisionProfileName(TEXT("Ragdoll"));
	M->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	M->SetSimulatePhysics(true);
	M->AddImpulse(LastHitDir * 9000.f, TEXT("spine_03"), false);

	if (UNiagaraSystem* FX = DeathFX.LoadSynchronous())
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), FX, GetActorLocation());
	}
	if (USoundBase* S = DeathSound.LoadSynchronous()) UGameplayStatics::PlaySoundAtLocation(this, S, GetActorLocation());

	// Robots drop salvage: ammo most of the time, sometimes a med kit.
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	const EOORPickupType Type = FMath::FRand() < 0.25f ? EOORPickupType::Health : EOORPickupType::Ammo;
	if (AOORPickup* Drop = GetWorld()->SpawnActor<AOORPickup>(AOORPickup::StaticClass(), GetActorLocation() + FVector(0, 0, -40.f), FRotator::ZeroRotator, P))
	{
		Drop->SetType(Type);
	}

	if (AOORDirector* D = AOORDirector::Get(this)) D->NotifyRobotKilled(this);
	SetLifeSpan(25.f);
}

void AOORRobot::ReviveForRetry()
{
	if (IsDead()) return;
	Health->ResetHealth(Tuning.RobotHealth);
	SetActorLocation(HomeLocation, false, nullptr, ETeleportType::TeleportPhysics);
	if (AOORRobotAIController* AIC = Cast<AOORRobotAIController>(GetController())) AIC->ResetToPatrol();
}
