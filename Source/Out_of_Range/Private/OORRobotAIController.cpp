#include "OORRobotAIController.h"
#include "OORDirector.h"
#include "OORHealthComponent.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "EngineUtils.h"
#include "Engine/World.h"

AOORRobotAIController::AOORRobotAIController()
{
	PrimaryActorTick.bCanEverTick = true;
	bWantsPlayerState = false;
}

void AOORRobotAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	Robot = Cast<AOORRobot>(InPawn);
	WaitTimer = FMath::FRandRange(0.5f, 3.f);
	SetState(EOORRobotState::Patrol);
}

APawn* AOORRobotAIController::GetPlayer() const
{
	AOORDirector* D = AOORDirector::Get(this);
	if (D && !D->IsPlayerTargetable()) return nullptr;
	return UGameplayStatics::GetPlayerPawn(this, 0);
}

void AOORRobotAIController::SetState(EOORRobotState NewState)
{
	if (State == NewState && StateTime > 0.f) return;
	const EOORRobotState Old = State;
	State = NewState;
	StateTime = 0.f;
	if (!Robot) return;
	UE_LOG(LogTemp, Verbose, TEXT("OORAI %s %d -> %d"), *Robot->GetName(), (int32)Old, (int32)NewState);
	if (FParse::Param(FCommandLine::Get(), TEXT("OORTestFactory"))) UE_LOG(LogTemp, Display, TEXT("OORAI %s %d -> %d"), *Robot->GetName(), (int32)Old, (int32)NewState);
	Robot->SetStateVisual(NewState);
	UCharacterMovementComponent* Move = Robot->GetCharacterMovement();
	const float Run = Robot->Tuning.RobotMoveSpeed;
	switch (NewState)
	{
	case EOORRobotState::Patrol:
		Move->MaxWalkSpeed = Run * 0.42f;
		Move->bOrientRotationToMovement = true;
		Move->bUseControllerDesiredRotation = false;
		ClearFocus(EAIFocusPriority::Gameplay);
		break;
	case EOORRobotState::Investigate:
	case EOORRobotState::Search:
		Move->MaxWalkSpeed = Run * 0.75f;
		Move->bOrientRotationToMovement = true;
		Move->bUseControllerDesiredRotation = false;
		ClearFocus(EAIFocusPriority::Gameplay);
		break;
	case EOORRobotState::Combat:
		Move->MaxWalkSpeed = Run;
		Move->bOrientRotationToMovement = false;
		Move->bUseControllerDesiredRotation = true;
		BurstCooldown = Robot->Tuning.RobotReactionTime;
		if (Old != EOORRobotState::Combat)
		{
			if (USoundBase* S = Robot->AlertSound.LoadSynchronous()) UGameplayStatics::PlaySoundAtLocation(this, S, Robot->GetActorLocation());
			CallSquad(LastKnownPlayer);
			if (AOORDirector* D = AOORDirector::Get(this)) D->NotifyRobotEngaged(Robot);
		}
		break;
	case EOORRobotState::Dead:
		StopMovement();
		ClearFocus(EAIFocusPriority::Gameplay);
		break;
	}
}

bool AOORRobotAIController::CanSeePlayer(APawn* Player, float& OutDist) const
{
	if (!Robot || !Player) return false;
	const FVector Eye = Robot->GetEyeLocation();
	const FVector Target = Player->GetActorLocation() + FVector(0, 0, 50.f);
	OutDist = FVector::Dist(Eye, Target);
	const float Range = Robot->Tuning.RobotSightRange * (State == EOORRobotState::Combat ? 1.25f : 1.f);
	if (OutDist > Range) return false;

	// Peripheral vision only matters while unaware; very close always counts.
	if (State != EOORRobotState::Combat && OutDist > 350.f)
	{
		const FVector Fwd = Robot->GetActorForwardVector();
		const float CosHalf = FMath::Cos(FMath::DegreesToRadians(Robot->FieldOfViewDeg * 0.5f));
		if (FVector::DotProduct(Fwd, (Target - Eye).GetSafeNormal()) < CosHalf) return false;
	}

	FCollisionQueryParams Params(SCENE_QUERY_STAT(OORRobotSight), false, Robot);
	Params.AddIgnoredActor(Player);
	FHitResult Hit;
	return !GetWorld()->LineTraceSingleByChannel(Hit, Eye, Target, ECC_Visibility, Params);
}

void AOORRobotAIController::GoTo(const FVector& Dest, float Acceptance)
{
	MoveGoal = Dest;
	bHasMoveGoal = true;
	const EPathFollowingRequestResult::Type R = MoveToLocation(Dest, Acceptance, true, true, true, true);
	bDirectSteer = (R == EPathFollowingRequestResult::Failed);
}

void AOORRobotAIController::CallSquad(const FVector& Where)
{
	if (!Robot) return;
	for (TActorIterator<AOORRobot> It(GetWorld()); It; ++It)
	{
		AOORRobot* Other = *It;
		if (Other == Robot || Other->IsDead()) continue;
		if (FVector::DistSquared(Other->GetActorLocation(), Robot->GetActorLocation()) < FMath::Square(2400.f))
		{
			if (AOORRobotAIController* AIC = Cast<AOORRobotAIController>(Other->GetController()))
			{
				AIC->HearNoise(Where, true);
			}
		}
	}
}

void AOORRobotAIController::HearNoise(const FVector& Location, bool bFromSquad)
{
	if (State == EOORRobotState::Dead || State == EOORRobotState::Combat) return;
	LastKnownPlayer = Location;
	Awareness = FMath::Max(Awareness, bFromSquad ? 0.7f : 0.5f);
	SetState(EOORRobotState::Investigate);
	GoTo(Location + FMath::VRand().GetSafeNormal2D() * FMath::FRandRange(100.f, 400.f), 150.f);
}

void AOORRobotAIController::OnHurt(AActor* Shooter)
{
	if (State == EOORRobotState::Dead) return;
	if (Shooter) LastKnownPlayer = Shooter->GetActorLocation();
	Awareness = 1.f;
	TimeSinceSeen = 0.f;
	if (State != EOORRobotState::Combat) SetState(EOORRobotState::Combat);
	// Flinch: a short sidestep makes follow-up shots harder.
	StrafeTimer = 0.f;
}

void AOORRobotAIController::OnOwnerDied()
{
	SetState(EOORRobotState::Dead);
	SetActorTickEnabled(false);
}

void AOORRobotAIController::ResetToPatrol()
{
	Awareness = 0.f;
	TimeSinceSeen = 100.f;
	StopMovement();
	bHasMoveGoal = false;
	SetState(EOORRobotState::Patrol);
}

void AOORRobotAIController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Robot || State == EOORRobotState::Dead) return;
	AOORDirector* D = AOORDirector::Get(this);
	if (D && !D->IsGameplayActive()) return;

	StateTime += DeltaSeconds;
	APawn* Player = GetPlayer();

	// Sight is checked a few times per second, not every frame.
	SenseTimer -= DeltaSeconds;
	if (SenseTimer <= 0.f)
	{
		SenseTimer = 0.12f + FMath::FRand() * 0.06f;
		bCachedSees = CanSeePlayer(Player, CachedDist);
	}
	const bool bSees = Player && bCachedSees;
	if (bSees)
	{
		LastKnownPlayer = Player->GetActorLocation();
		TimeSinceSeen = 0.f;
	}
	else
	{
		TimeSinceSeen += DeltaSeconds;
	}

	// Simple steering fallback when there is no nav mesh under the robot.
	if (bHasMoveGoal && bDirectSteer)
	{
		FVector ToGoal = MoveGoal - Robot->GetActorLocation();
		ToGoal.Z = 0.f;
		if (ToGoal.SizeSquared() > FMath::Square(90.f)) Robot->AddMovementInput(ToGoal.GetSafeNormal());
		else { bHasMoveGoal = false; bDirectSteer = false; }
	}

	switch (State)
	{
	case EOORRobotState::Patrol: TickPatrol(DeltaSeconds, Player, bSees, CachedDist); break;
	case EOORRobotState::Investigate:
	case EOORRobotState::Search: TickSearch(DeltaSeconds, Player, bSees, CachedDist); break;
	case EOORRobotState::Combat: TickCombat(DeltaSeconds, Player, bSees, CachedDist); break;
	default: break;
	}
}

void AOORRobotAIController::TickPatrol(float Dt, APawn* Player, bool bSees, float Dist)
{
	if (bSees)
	{
		// Awareness fills faster the closer the player is.
		const float Range = FMath::Max(1.f, Robot->Tuning.RobotSightRange);
		const float Rate = FMath::Lerp(2.5f, 0.45f, FMath::Clamp(Dist / Range, 0.f, 1.f)) / FMath::Max(0.2f, Robot->Tuning.RobotReactionTime);
		Awareness = FMath::Min(1.f, Awareness + Rate * Dt);
		if (Awareness >= 1.f) { SetState(EOORRobotState::Combat); return; }
		if (Awareness > 0.35f) { SetFocalPoint(LastKnownPlayer); StopMovement(); return; }
	}
	else
	{
		Awareness = FMath::Max(0.f, Awareness - 0.25f * Dt);
		ClearFocus(EAIFocusPriority::Gameplay);
	}

	if (Robot->bStationary)
	{
		// Guards slowly scan left and right.
		const float Yaw = FMath::Sin(StateTime * 0.4f) * 60.f;
		const FVector Look = Robot->HomeLocation + FRotator(0.f, Robot->GetActorRotation().Yaw + Yaw * Dt, 0.f).Vector() * 500.f;
		if (FVector::Dist2D(Robot->GetActorLocation(), Robot->HomeLocation) > 150.f && GetMoveStatus() == EPathFollowingStatus::Idle) GoTo(Robot->HomeLocation);
		else if (Awareness < 0.35f) SetFocalPoint(Look);
		return;
	}

	if (GetMoveStatus() == EPathFollowingStatus::Idle && !(bHasMoveGoal && bDirectSteer))
	{
		WaitTimer -= Dt;
		if (WaitTimer <= 0.f)
		{
			WaitTimer = FMath::FRandRange(1.5f, 4.f);
			FNavLocation P;
			UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
			if (Nav && Nav->GetRandomReachablePointInRadius(Robot->HomeLocation, Robot->PatrolRadius, P)) GoTo(P.Location);
			else GoTo(Robot->HomeLocation + FMath::VRand().GetSafeNormal2D() * FMath::FRandRange(200.f, Robot->PatrolRadius * 0.5f));
		}
	}
}

void AOORRobotAIController::TickSearch(float Dt, APawn* Player, bool bSees, float Dist)
{
	if (bSees)
	{
		Awareness = FMath::Min(1.f, Awareness + 3.f * Dt / FMath::Max(0.2f, Robot->Tuning.RobotReactionTime));
		SetFocalPoint(LastKnownPlayer);
		if (Awareness >= 1.f) { SetState(EOORRobotState::Combat); return; }
	}
	if (State == EOORRobotState::Investigate && GetMoveStatus() == EPathFollowingStatus::Idle && StateTime > 0.5f)
	{
		SetState(EOORRobotState::Search);
		WaitTimer = 4.f;
	}
	if (State == EOORRobotState::Search)
	{
		if (StateTime < 0.1f) GoTo(LastKnownPlayer, 120.f);
		if (GetMoveStatus() == EPathFollowingStatus::Idle)
		{
			// Look around the last known spot.
			const float Yaw = StateTime * 70.f;
			SetFocalPoint(Robot->GetActorLocation() + FRotator(0.f, Yaw, 0.f).Vector() * 400.f);
			WaitTimer -= Dt;
			if (WaitTimer <= 0.f)
			{
				Awareness = 0.2f;
				SetState(EOORRobotState::Patrol);
				GoTo(Robot->HomeLocation);
			}
		}
	}
	if (StateTime > 20.f) SetState(EOORRobotState::Patrol);
}

void AOORRobotAIController::TickCombat(float Dt, APawn* Player, bool bSees, float Dist)
{
	if (!Player)
	{
		SetState(EOORRobotState::Search);
		return;
	}
	if (TimeSinceSeen > 3.f)
	{
		SetState(EOORRobotState::Search);
		WaitTimer = 5.f;
		return;
	}

	if (bSees) SetFocus(Player, EAIFocusPriority::Gameplay);
	else SetFocalPoint(LastKnownPlayer);

	// Movement: keep a preferred range, strafe between bursts.
	StrafeTimer -= Dt;
	if (StrafeTimer <= 0.f)
	{
		StrafeTimer = FMath::FRandRange(1.6f, 3.0f);
		const FVector Me = Robot->GetActorLocation();
		const FVector ToP = (LastKnownPlayer - Me).GetSafeNormal2D();
		const FVector Side = FVector::CrossProduct(ToP, FVector::UpVector) * (FMath::RandBool() ? 1.f : -1.f);
		FVector Dest;
		if (!bSees) Dest = LastKnownPlayer;                                   // push to regain sight
		else if (Dist > 1900.f) Dest = Me + ToP * 600.f + Side * 200.f;       // close in
		else if (Dist < 650.f) Dest = Me - ToP * 450.f + Side * 250.f;        // back off
		else Dest = Me + Side * FMath::FRandRange(250.f, 500.f);              // strafe
		FNavLocation P;
		UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
		if (Nav && Nav->ProjectPointToNavigation(Dest, P, FVector(300.f, 300.f, 300.f))) Dest = P.Location;
		GoTo(Dest, 60.f);
	}

	// Shooting in bursts once the reaction delay has passed.
	if (!bSees) return;
	if (ShotsLeftInBurst > 0)
	{
		ShotTimer -= Dt;
		if (ShotTimer <= 0.f)
		{
			Robot->FireAt(Player);
			--ShotsLeftInBurst;
			ShotTimer = 0.13f;
		}
		return;
	}
	BurstCooldown -= Dt;
	if (BurstCooldown <= 0.f)
	{
		ShotsLeftInBurst = Robot->Tuning.RobotBurstSize;
		ShotTimer = 0.f;
		BurstCooldown = Robot->Tuning.RobotBurstInterval * FMath::FRandRange(0.8f, 1.25f);
	}
}
