#include "OORCompanionDrone.h"
#include "OORDirector.h"
#include "OORRobot.h"
#include "OORHealthComponent.h"
#include "OORGameInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/AudioComponent.h"
#include "Engine/SkeletalMesh.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Kismet/GameplayStatics.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/Controller.h"

namespace
{
	template <typename T> T* LoadPath(const TCHAR* Path) { return LoadObject<T>(nullptr, Path); }
}

AOORCompanionDrone::AOORCompanionDrone()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	Body = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(Root);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetCastShadow(true);
	Body->SetRelativeScale3D(FVector(0.8f));

	Lamp = CreateDefaultSubobject<UPointLightComponent>(TEXT("Lamp"));
	Lamp->SetupAttachment(Root);
	Lamp->SetRelativeLocation(FVector(25.f, 0.f, -10.f));
	Lamp->SetIntensity(900.f);
	Lamp->SetAttenuationRadius(380.f);
	Lamp->SetLightColor(FLinearColor(0.35f, 0.85f, 1.f));
	Lamp->SetCastShadows(false);

	Engine = CreateDefaultSubobject<UAudioComponent>(TEXT("Engine"));
	Engine->SetupAttachment(Root);
	Engine->bAutoActivate = false;
	Engine->SetVolumeMultiplier(0.35f);
}

void AOORCompanionDrone::BeginPlay()
{
	Super::BeginPlay();
	if (USkeletalMesh* M = LoadPath<USkeletalMesh>(TEXT("/Game/AdvancedCompanionDroneSystem/Mesh/Drone/Aeris/SKM_AerisDrone.SKM_AerisDrone")))
	{
		Body->SetSkeletalMesh(M);
		if (UClass* ABP = LoadPath<UClass>(TEXT("/Game/AdvancedCompanionDroneSystem/Mesh/Drone/Aeris/Animation/ABP_AerisDrone.ABP_AerisDrone_C")))
		{
			Body->SetAnimInstanceClass(ABP);
		}
	}
	if (USoundBase* S = LoadPath<USoundBase>(TEXT("/Game/AdvancedCompanionDroneSystem/Sounds/Cues/SC_EngineLoop.SC_EngineLoop")))
	{
		Engine->SetSound(S);
		Engine->Play();
	}
	HealFX = LoadPath<UNiagaraSystem>(TEXT("/Game/AdvancedCompanionDroneSystem/Particles/NS_Healer.NS_Healer"));
	TraceFX = LoadPath<UNiagaraSystem>(TEXT("/Game/AdvancedCompanionDroneSystem/Particles/NS_TargetTrace.NS_TargetTrace"));
	PingSound = LoadPath<USoundBase>(TEXT("/Game/AdvancedCompanionDroneSystem/Sounds/Cues/SC_Target.SC_Target"));
	HealSound = LoadPath<USoundBase>(TEXT("/Game/AdvancedCompanionDroneSystem/Sounds/Cues/SC_Healing.SC_Healing"));
	DeniedSound = LoadPath<USoundBase>(TEXT("/Game/AdvancedCompanionDroneSystem/Sounds/Cues/SC_Denied.SC_Denied"));
	if (USoundBase* Dep = LoadPath<USoundBase>(TEXT("/Game/AdvancedCompanionDroneSystem/Sounds/Cues/SC_DroneDeploying.SC_DroneDeploying"))) UGameplayStatics::PlaySoundAtLocation(this, Dep, GetActorLocation());
	if (APawn* P = UGameplayStatics::GetPlayerPawn(this, 0)) LookYaw = P->GetActorRotation().Yaw;
	UE_LOG(LogTemp, Display, TEXT("OORDIR KITE online mesh=%s"), Body->GetSkeletalMeshAsset() ? *Body->GetSkeletalMeshAsset()->GetName() : TEXT("none"));
}

float AOORCompanionDrone::GetHealCooldown() const
{
	UOORGameInstance* GI = Cast<UOORGameInstance>(GetGameInstance());
	const EOORDifficulty D = (GI && GI->GetSave()) ? GI->GetSave()->Difficulty : EOORDifficulty::Normal;
	return D == EOORDifficulty::Easy ? 40.f : (D == EOORDifficulty::Hard ? 90.f : 60.f);
}

float AOORCompanionDrone::GetPingCooldownLeft() const
{
	return FMath::Max(0.f, PingCooldown - (GetWorld()->GetTimeSeconds() - LastPing));
}

float AOORCompanionDrone::GetHealCooldownLeft() const
{
	return FMath::Max(0.f, GetHealCooldown() - (GetWorld()->GetTimeSeconds() - LastHeal));
}

void AOORCompanionDrone::Tick(float Dt)
{
	Super::Tick(Dt);
	APawn* P = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!P) return;
	const float T = GetWorld()->GetTimeSeconds();

	// Follow: shoulder offset in the player's yaw frame, critically damped spring, gentle bob.
	const FRotator Yaw(0.f, P->GetControlRotation().Yaw, 0.f);
	FVector Goal = P->GetActorLocation() + Yaw.RotateVector(FollowOffset) + FVector(0.f, 0.f, FMath::Sin(T * 1.7f) * 12.f);
	// Keep out of walls/ceilings: pull the goal back toward the player if blocked.
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(OORDroneFollow), false, this);
	Q.AddIgnoredActor(P);
	if (GetWorld()->SweepSingleByChannel(Hit, P->GetActorLocation() + FVector(0, 0, 60), Goal, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(30.f), Q))
	{
		Goal = Hit.Location;
	}
	const FVector ToGoal = Goal - GetActorLocation();
	if (ToGoal.SizeSquared() > FMath::Square(4000.f))
	{
		SetActorLocation(Goal); // teleport if left far behind (e.g. retry from checkpoint)
		Velocity = FVector::ZeroVector;
	}
	else
	{
		const float K = 9.f;
		Velocity += (ToGoal * K * K - Velocity * 2.f * K) * Dt;
		SetActorLocation(GetActorLocation() + Velocity * Dt);
	}

	// Face where the player looks; bank slightly with sideways speed.
	LookYaw = FMath::FixedTurn(LookYaw, P->GetControlRotation().Yaw, 220.f * Dt);
	const float Bank = FMath::Clamp(FVector::DotProduct(Velocity, Yaw.RotateVector(FVector::RightVector)) * 0.04f, -20.f, 20.f);
	SetActorRotation(FRotator(0.f, LookYaw, Bank));

	AOORDirector* D = AOORDirector::Get(this);
	if (!D || !D->IsGameplayActive()) return;

	SpotTimer -= Dt;
	if (SpotTimer <= 0.f)
	{
		SpotTimer = 0.35f;
		Spot();
	}
	TryHeal();

	if (HealRemaining > 0.f)
	{
		if (UOORHealthComponent* H = D->GetPlayerHealth())
		{
			const float Step = FMath::Min(HealRemaining, HealAmount / 2.5f * Dt);
			H->Heal(Step);
			HealRemaining -= Step;
		}
	}
}

void AOORCompanionDrone::Spot()
{
	const float T = GetWorld()->GetTimeSeconds();
	APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	for (TActorIterator<AOORRobot> It(GetWorld()); It; ++It)
	{
		AOORRobot* R = *It;
		if (R->IsDead() || R->IsHidden()) continue;
		const FVector Eye = R->GetEyeLocation();
		if (FVector::DistSquared(Eye, GetActorLocation()) > SpotRange * SpotRange) continue;
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(OORDroneSpot), false, this);
		Q.AddIgnoredActor(Player);
		Q.AddIgnoredActor(R);
		if (!GetWorld()->LineTraceSingleByChannel(Hit, GetActorLocation(), Eye, ECC_Visibility, Q))
		{
			const bool bNew = R->MarkedUntil < T;
			R->MarkedUntil = FMath::Max(R->MarkedUntil, T + 2.5f);
			if (bNew && T > NextBusyLine)
			{
				NextBusyLine = T + 25.f;
				if (AOORDirector* D = AOORDirector::Get(this)) D->Say(TEXT("KITE"), TEXT("Contact. Marking it."), 2.5f);
			}
		}
	}
}

int32 AOORCompanionDrone::Ping()
{
	const float T = GetWorld()->GetTimeSeconds();
	AOORDirector* D = AOORDirector::Get(this);
	if (GetPingCooldownLeft() > 0.f)
	{
		if (DeniedSound) UGameplayStatics::PlaySound2D(this, DeniedSound, 0.6f);
		if (D) D->Toast(FString::Printf(TEXT("KITE PING RECHARGING  %ds"), FMath::CeilToInt(GetPingCooldownLeft())));
		return -1;
	}
	LastPing = T;
	if (PingSound) UGameplayStatics::PlaySound2D(this, PingSound, 0.8f);
	int32 N = 0;
	for (TActorIterator<AOORRobot> It(GetWorld()); It; ++It)
	{
		AOORRobot* R = *It;
		if (R->IsDead() || R->IsHidden()) continue;
		if (FVector::DistSquared(R->GetActorLocation(), GetActorLocation()) > PingRange * PingRange) continue;
		R->MarkedUntil = FMath::Max(R->MarkedUntil, T + PingMarkTime);
		PlayTrace(R->GetEyeLocation());
		++N;
	}
	if (D)
	{
		D->Say(TEXT("KITE"), N > 0 ? FString(TEXT("Ping out. Hostiles marked.")) : FString(TEXT("Ping out. Nothing nearby.")), 3.f);
		if (N > 0) D->Toast(FString::Printf(TEXT("%d HOSTILE%s MARKED"), N, N == 1 ? TEXT("") : TEXT("S")));
	}
	return N;
}

void AOORCompanionDrone::PlayTrace(const FVector& To)
{
	if (!TraceFX) return;
	const FVector From = GetActorLocation();
	UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, TraceFX, From, (To - From).Rotation());
}

void AOORCompanionDrone::TryHeal()
{
	AOORDirector* D = AOORDirector::Get(this);
	UOORHealthComponent* H = D ? D->GetPlayerHealth() : nullptr;
	if (!H || H->bDead || HealRemaining > 0.f) return;
	if (H->GetFraction() > HealThreshold || GetHealCooldownLeft() > 0.f) return;
	LastHeal = GetWorld()->GetTimeSeconds();
	HealRemaining = HealAmount;
	if (HealSound) UGameplayStatics::PlaySound2D(this, HealSound, 0.8f);
	if (HealFX)
	{
		if (APawn* P = UGameplayStatics::GetPlayerPawn(this, 0))
		{
			UNiagaraFunctionLibrary::SpawnSystemAttached(HealFX, P->GetRootComponent(), NAME_None, FVector(0, 0, -40.f), FRotator::ZeroRotator, EAttachLocation::KeepRelativeOffset, true);
		}
	}
	D->Say(TEXT("KITE"), TEXT("You're hurt. Field repair, hold still."), 3.f);
}
