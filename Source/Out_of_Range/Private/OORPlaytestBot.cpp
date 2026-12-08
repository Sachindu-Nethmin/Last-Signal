// Debug playtest bot: -OORPlaytest plays the whole game the way a person would (-OORAimbot: perfect aim).
//
// It follows the HUD objective marker (the same guidance a player gets), walks there along the
// navmesh (or straight, jumping and side-stepping when blocked), stops to fight any robot it can
// see (turning at a human rate, aiming at the body, firing at the pistol's real rate, reloading),
// takes real damage, presses Retry when it dies, and presses E at the radio. No teleports, no god
// mode. Everything it does is logged as "OORBOT" with screenshots in Saved/Playtest; anything
// that would stop a real player (stuck, out of ammo, the radio not answering) is logged as
// "OORBOT PROBLEM". If it is stuck for a long time it is nudged forward (and that is a problem).

#include "OORDirector.h"
#include "OORRobot.h"
#include "OORHealthComponent.h"
#include "OORPlayerCombatComponent.h"
#include "OORCompanionDrone.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationSystem.h"
#include "NavigationPath.h"
#include "NavigationSystemTypes.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "AudioMixerDevice.h"
#include "AudioDevice.h"
#include "ISubmixBufferListener.h"
#include <atomic>
#include "AudioDeviceManager.h"
#include "UnrealClient.h"
#include "AudioMixerBlueprintLibrary.h"

namespace
{
	struct FBot
	{
		double Started = 0.0;
		double LastShot = -100.0;
		double LastLog = -100.0;
		double LastScreenshot = -100.0;
		double LastProgressTime = 0.0;
		double LastPathTime = -100.0;
		double StrafeUntil = -1.0;
		double LastUsePress = -100.0;
		double LastNoPathLog = -100.0;
		FString LastRouteLabel;
		FVector LastProgressSpot = FVector::ZeroVector;
		FVector PathGoal = FVector(1e9);
		FVector WalkTarget = FVector(1e9); // walkable spot the route ends at
		TArray<FVector> Path;
		int32 PathIndex = 0;
		float StrafeSign = 1.f;
		int32 Shot = 0;
		int32 Deaths = 0;
		int32 Kills = 0;
		int32 Stuck = 0;
		int32 LastParts = -1;
		int32 LastStage = -99;
		bool bWasDead = false;
		bool bInFight = false;
		bool bRescueSeen = false;
		bool bDone = false;
		TWeakObjectPtr<AOORRobot> Target;
		// human feel
		double TargetSince = 0.0;      // when the current enemy was first seen (reaction delay)
		FRotator AimError = FRotator::ZeroRotator;   // initial miss that settles while tracking
		double NextStrafeSwap = 0.0;
		float FightStrafe = 0.f;
		double NextGlance = 30.0;
		double GlanceUntil = -1.0;
		float GlanceYaw = 0.f;
		double LastPing = -100.0;
		// walking
		float AvoidSide = 1.f;         // which way to step round an obstacle (kept so it doesn't dither)
		double AvoidSideUntil = -1.0;
		double BackUpUntil = -1.0;
		double LastSmooth = -100.0;
		double LastAvoidLog = -100.0;
		int32 Avoids = 0;
		// doors: when there is no walking route, go to the door between here and the goal (stairs
		// included), open it, walk in, then plan again
		int32 DoorPlan = -1;
		int32 DoorPhase = 0;           // 1 walking to the door, 2 opening it, 3 walking through
		double DoorPhaseSince = 0.0;
		FVector DoorFront = FVector::ZeroVector, DoorBack = FVector::ZeroVector;
		TMap<int32, double> DoorUsedAt;
	};
	FBot B;
}

// -OORRecord audio: every buffer of the main mix is written to Saved/Capture.nosync/audio.pcm
// (s16le), placed by the mixer's audio clock (gaps become silence), and flushed every second so
// clips can be cut while the run is still going. "OORREC sync frame F clock C" lines map game frames
// (= -dumpmovie frame numbers) to the audio clock; audio.pcm sample 0 is at clock "first clock".
std::atomic<double> GOORAudioFlowingFor(0.0);   // seconds of unbroken game audio the tap has received

namespace
{
	class FOORAudioTap : public ISubmixBufferListener
	{
	public:
		FArchive* File = nullptr;
		double FirstClock = -1.0;
		double ContinuousSince = -1.0;
		int64 Written = 0;          // sample frames written
		int64 LastFlush = 0;
		int32 Rate = 48000, Channels = 2;
		FCriticalSection Lock;
		TArray<int16> Tmp;
		virtual void OnNewSubmixBuffer(const USoundSubmix*, float* Data, int32 NumSamples, int32 NumCh, const int32 SR, double Clock) override
		{
			FScopeLock L(&Lock);
			if (!File || NumCh <= 0) return;
			if (FirstClock < 0.0) { FirstClock = Clock; Rate = SR; Channels = NumCh; UE_LOG(LogTemp, Display, TEXT("OORREC audio first clock %.6f rate %d channels %d"), Clock, SR, NumCh); }
			const int64 At = FMath::RoundToInt64((Clock - FirstClock) * Rate);
			const double BufLen = (NumSamples / FMath::Max(1, NumCh)) / (double)Rate;
			if (At > Written + 64)  // missing audio: keep later sound in place
			{
				UE_LOG(LogTemp, Display, TEXT("OORREC audio gap of %.2f s at clock %.2f"), (At - Written) / (double)Rate, Clock);
				ContinuousSince = Clock;
				Tmp.SetNumZeroed((At - Written) * Channels);
				File->Serialize(Tmp.GetData(), Tmp.Num() * 2);
				Written = At;
			}
			Tmp.SetNumUninitialized(NumSamples);
			for (int32 i = 0; i < NumSamples; ++i) Tmp[i] = (int16)FMath::Clamp(FMath::RoundToInt(Data[i] * 32767.f), -32768, 32767);
			File->Serialize(Tmp.GetData(), NumSamples * 2);
			Written += NumSamples / Channels;
			if (Written - LastFlush > Rate) { File->Flush(); LastFlush = Written; }
			if (ContinuousSince < 0.0) ContinuousSince = Clock;
			GOORAudioFlowingFor = Clock + BufLen - ContinuousSince;
		}
		void Close() { FScopeLock L(&Lock); if (File) { File->Close(); delete File; File = nullptr; } }
		virtual const FString& GetListenerName() const override { static const FString N(TEXT("OORAudioTap")); return N; }
	};
}

void AOORDirector::StartPlaytestAudio()
{
	if (PlaytestAudioTap.IsValid() || !GetWorld()) return;
	FAudioDevice* AD = GetWorld()->GetAudioDeviceRaw();
	if (!AD) { UE_LOG(LogTemp, Warning, TEXT("OORREC no audio device")); return; }
	TSharedRef<FOORAudioTap, ESPMode::ThreadSafe> Tap = MakeShared<FOORAudioTap, ESPMode::ThreadSafe>();
	const FString Out = FPaths::ProjectSavedDir() / TEXT("Capture.nosync/audio.pcm");
	Tap->File = IFileManager::Get().CreateFileWriter(*Out);
	if (!Tap->File) { UE_LOG(LogTemp, Warning, TEXT("OORREC cannot write %s"), *Out); return; }
	PlaytestAudioTap = Tap;
	AD->RegisterSubmixBufferListener(Tap, AD->GetMainSubmixObject());
	UE_LOG(LogTemp, Display, TEXT("OORREC audio streaming to %s from frame %llu"), *Out, (unsigned long long)GFrameCounter);
}

void AOORDirector::SavePlaytestAudio(const TCHAR* Why)
{
	if (!PlaytestAudioTap.IsValid()) return;
	TSharedRef<FOORAudioTap, ESPMode::ThreadSafe> Tap = StaticCastSharedRef<FOORAudioTap>(PlaytestAudioTap.ToSharedRef());
	if (GetWorld()) if (FAudioDevice* AD = GetWorld()->GetAudioDeviceRaw()) AD->UnregisterSubmixBufferListener(Tap, AD->GetMainSubmixObject());
	Tap->Close();
	UE_LOG(LogTemp, Display, TEXT("OORREC audio closed (%s): %.1f s at frame %llu"), Why, Tap->Written / (double)FMath::Max(1, Tap->Rate), (unsigned long long)GFrameCounter);
	PlaytestAudioTap.Reset();
}

void AOORDirector::TickPlaytest(float Dt)
{
	UWorld* W = GetWorld();
	const double Now = W->GetTimeSeconds();

	// -OORRecord (with -benchmark -fps=30 -dumpmovie -deterministicaudio): record the game's mix in
	// step with the captured frames; stop a few seconds after the victory screen and quit.
	// A run can be ended early (audio kept) by creating Saved/Capture.nosync/STOP; the audio is
	// also written if the game closes any other graceful way (EndPlay).
	static const bool bRecord = FParse::Param(FCommandLine::Get(), TEXT("OORRecord"));
	if (bRecord)
	{
		static double RecStart = -1.0, RecEndAt = -1.0, LastStopCheck = -100.0;
		if (RecStart < 0.0) { RecStart = Now; UE_LOG(LogTemp, Display, TEXT("OORREC playtest starts at %.2f frame %llu"), Now, (unsigned long long)GFrameCounter); }
		// Real time: the victory screen pauses the game clock.
		const double Real = FPlatformTime::Seconds();
		if (bVictory && RecEndAt < 0.0) RecEndAt = Real + 40.0;   // ~8 s of video at capture speed
		static double LastClockLog = -100.0;
		if (Now - LastClockLog > 1.0)
		{
			LastClockLog = Now;
			if (FAudioDevice* AD = W->GetAudioDeviceRaw())
				UE_LOG(LogTemp, Display, TEXT("OORREC sync frame %llu clock %.6f"), (unsigned long long)GFrameCounter, AD->GetAudioClock());
		}
		bool bStop = (RecEndAt > 0.0 && Real > RecEndAt) || Now - RecStart > 3000.0;
		if (Real - LastStopCheck > 1.0)
		{
			LastStopCheck = Real;
			const FString StopFile = FPaths::ProjectSavedDir() / TEXT("Capture.nosync/STOP");
			if (IFileManager::Get().FileExists(*StopFile)) { IFileManager::Get().Delete(*StopFile); bStop = true; UE_LOG(LogTemp, Display, TEXT("OORREC stop requested")); }
		}
		if (bStop)
		{
			SavePlaytestAudio(TEXT("run over"));
			FGenericPlatformMisc::RequestExit(false);
		}
	}
	if (B.bDone) return;
	ACharacter* C = Cast<ACharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	if (!C || !PC) return;
	UOORPlayerCombatComponent* Gun = C->FindComponentByClass<UOORPlayerCombatComponent>();
	UOORHealthComponent* Hp = C->FindComponentByClass<UOORHealthComponent>();

	auto Shot = [&](const TCHAR* Tag)
	{
		FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("%s/Playtest/%03d_%s.png"), *FPaths::ProjectSavedDir(), B.Shot++, Tag), false, false);
		B.LastScreenshot = Now;
	};
	auto PressKey = [](const FKey& Key)
	{
		FSlateApplication::Get().ProcessKeyDownEvent(FKeyEvent(Key, FModifierKeysState(), 0, false, 0, 0));
		FSlateApplication::Get().ProcessKeyUpEvent(FKeyEvent(Key, FModifierKeysState(), 0, false, 0, 0));
	};

	if (B.Started == 0.0)
	{
		B.Started = Now;
		B.LastProgressTime = Now;
		B.LastProgressSpot = C->GetActorLocation();
		UE_LOG(LogTemp, Display, TEXT("OORBOT start"));
		// -OORNavCheck: log whether the navmesh has walking routes to every objective, then quit.
		if (FParse::Param(FCommandLine::Get(), TEXT("OORNavCheck")))
		{
			TArray<TPair<FString, FVector>> From = { {TEXT("start"), C->GetActorLocation()}, {TEXT("factory yard"), FVector(12000, -5600, 1588)},
				{TEXT("factory stairs top"), FVector(13563, -7178, 1822)}, {TEXT("east of radio"), FVector(3023, -428, 1438)} };
			TArray<TPair<FString, FVector>> To;
			for (AActor* Part : RadioParts) if (Part) To.Add({ Part->GetName(), Part->GetActorLocation() });
			To.Add({ TEXT("radio floor"), FVector(200, -67, 1530) });
			UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(W);
			for (const auto& F : From) for (const auto& T : To)
			{
				FNavLocation A, Z;
				const bool bA = Nav && Nav->ProjectPointToNavigation(F.Value, A, FVector(200, 200, 300));
				const bool bZ = Nav && Nav->ProjectPointToNavigation(T.Value, Z, FVector(200, 200, 300));
				UNavigationPath* P = (bA && bZ) ? UNavigationSystemV1::FindPathToLocationSynchronously(W, A.Location, Z.Location) : nullptr;
				float Len = 0.f;
				if (P) for (int32 i = 1; i < P->PathPoints.Num(); ++i) Len += FVector::Dist(P->PathPoints[i - 1], P->PathPoints[i]);
				UE_LOG(LogTemp, Display, TEXT("OORNAV %-18s -> %-22s %s  %.0f m  (on navmesh: from %d to %d)"), *F.Key, *T.Key,
					!P || !P->IsValid() ? TEXT("NO ROUTE") : (P->IsPartial() ? TEXT("PARTIAL ") : TEXT("ok      ")), Len / 100.f, bA, bZ);
			}
			FGenericPlatformMisc::RequestExit(false);
		}
	}

	// The ending: watch the rescue and wait for the victory screen.
	if (bVictory)
	{
		UE_LOG(LogTemp, Display, TEXT("OORBOT VICTORY  time %.0f s  deaths %d  kills %d  stuck %d  detours %d  shots %d hits %d"),
			Now - B.Started, B.Deaths, B.Kills, B.Stuck, B.Avoids, Gun ? Gun->ShotsFired : 0, Gun ? Gun->ShotsHit : 0);
		Shot(TEXT("victory"));
		B.bDone = true;
		return;
	}
	if (bRescuePlaying)
	{
		if (!B.bRescueSeen) { B.bRescueSeen = true; UE_LOG(LogTemp, Display, TEXT("OORBOT rescue cutscene playing")); }
		if (Now - B.LastScreenshot > 5.0) Shot(TEXT("rescue"));
		return;
	}

	// Dead: wait for the menu, then press Retry like a player.
	if (bPlayerDead || (Hp && Hp->bDead))
	{
		if (!B.bWasDead)
		{
			B.bWasDead = true;
			++B.Deaths;
			UE_LOG(LogTemp, Warning, TEXT("OORBOT died (%d) at %s, stage %d"), B.Deaths, *C->GetActorLocation().ToCompactString(), StoryStage);
			Shot(TEXT("died"));
		}
		if (GetMenuPage() == EOORMenuPage::Dead) { UE_LOG(LogTemp, Display, TEXT("OORBOT retry from checkpoint")); RetryFromCheckpoint(); }
		return;
	}
	B.bWasDead = false;
	// A pause menu (a key press or click in the window, focus lost) would freeze an unattended run.
	if (GetMenuPage() == EOORMenuPage::Pause) { UE_LOG(LogTemp, Warning, TEXT("OORBOT closing the pause menu")); HideMenu(); return; }
	if (IsMenuOpen() || (ArrivalPlayer.IsValid() && ArrivalPlayer->IsPlaying()))   // menu / intro cutscene
	{
		B.LastProgressTime = Now;
		return;
	}

	const FVector Eye = C->GetPawnViewLocation();
	FRotator Ctrl = PC->GetControlRotation();
	// Eased like a hand on a mouse: fast for big turns, slowing as it closes in, capped in speed.
	auto TurnToward = [&](const FRotator& Want, float DegPerSec)
	{
		const FRotator Delta = (Want - Ctrl).GetNormalized();
		const float Step = DegPerSec * Dt;
		const float Ease = 1.f - FMath::Exp(-9.f * Dt);
		Ctrl.Yaw += FMath::Clamp(Delta.Yaw * Ease, -Step, Step);
		Ctrl.Pitch += FMath::Clamp(Delta.Pitch * Ease, -Step, Step);
		Ctrl.Pitch = FMath::ClampAngle(Ctrl.Pitch, -60.f, 60.f);
		PC->SetControlRotation(Ctrl);
		return FMath::Max(FMath::Abs(Delta.Yaw), FMath::Abs(Delta.Pitch));
	};

	// Story events worth noting.
	if (StoryStage != B.LastStage) { B.LastStage = StoryStage; UE_LOG(LogTemp, Display, TEXT("OORBOT stage %d (%s)"), StoryStage, *ObjectiveText); Shot(TEXT("stage")); }
	if (GetPartsCollected() != B.LastParts)
	{
		if (B.LastParts >= 0) { UE_LOG(LogTemp, Display, TEXT("OORBOT picked up a part: %d/%d"), GetPartsCollected(), RadioParts.Num()); Shot(TEXT("part")); }
		B.LastParts = GetPartsCollected();
	}

	// ---- fight: nearest living robot in sight within pistol-friendly range
	AOORRobot* Enemy = B.Target.Get();
	auto Visible = [&](AOORRobot* R)
	{
		FHitResult H;
		FCollisionQueryParams Q(NAME_None, false, C);
		const FVector Aim = R->GetActorLocation() + FVector(0, 0, 40);
		return !W->LineTraceSingleByChannel(H, Eye, Aim, ECC_Visibility, Q) || H.GetActor() == R;
	};
	if (!Enemy || Enemy->IsDead() || FVector::Dist(Enemy->GetActorLocation(), Eye) > 3200.f || !Visible(Enemy))
	{
		Enemy = nullptr;
		float Best = 3200.f;
		for (TActorIterator<AOORRobot> It(W); It; ++It)
		{
			const float D = FVector::Dist(It->GetActorLocation(), Eye);
			if (!It->IsDead() && D < Best && Visible(*It)) { Best = D; Enemy = *It; }
		}
		B.Target = Enemy;
	}
	if (Enemy)
	{
		const float EnemyDist = FVector::Dist(Enemy->GetActorLocation(), Eye);
		if (!B.bInFight)
		{
			B.bInFight = true;
			B.TargetSince = Now;
			B.AimError = FRotator(FMath::FRandRange(-3.f, 3.f), FMath::FRandRange(-7.f, 7.f), 0.f);
			UE_LOG(LogTemp, Display, TEXT("OORBOT engaging %s at %.0f m"), *Enemy->GetName(), EnemyDist / 100.f);
			Shot(TEXT("fight"));
			// Ask KITE to mark them, as a player would.
			if (AOORCompanionDrone* K = GetDrone()) if (K->GetPingCooldownLeft() <= 0.f && Now - B.LastPing > 20.0) { K->Ping(); B.LastPing = Now; }
		}
		// -OORAimbot: no reaction time, no aim error or sway, locks on almost instantly.
		static const bool bAimbot = FParse::Param(FCommandLine::Get(), TEXT("OORAimbot"));
		if (bAimbot) B.AimError = FRotator::ZeroRotator;
		const bool bReacting = !bAimbot && Now - B.TargetSince < 0.3;     // a moment to react
		B.AimError = FMath::RInterpTo(B.AimError, FRotator::ZeroRotator, Dt, 2.2f);   // settle onto the target
		const float Sway = bAimbot ? 0.f : 0.35f;
		const FRotator Wobble(FMath::Sin(Now * 1.7) * Sway, FMath::Sin(Now * 1.1 + 1.0) * Sway, 0.f);
		const FRotator Want = (Enemy->GetActorLocation() + FVector(0, 0, 40) - Eye).Rotation() + B.AimError + Wobble;
		float Err = 99.f;
		if (bAimbot)
		{
			// Fast but not a one-frame snap, so the footage still reads.
			const FRotator Delta = (Want - Ctrl).GetNormalized();
			Ctrl = (Ctrl + Delta * FMath::Min(1.f, 25.f * Dt)).GetNormalized();
			Ctrl.Pitch = FMath::ClampAngle(Ctrl.Pitch, -60.f, 60.f);
			PC->SetControlRotation(Ctrl);
			Err = FMath::Max(FMath::Abs(Delta.Yaw), FMath::Abs(Delta.Pitch));
		}
		else if (!bReacting) Err = TurnToward(Want, 260.f);
		if (Gun)
		{
			Gun->BotSetAiming(EnemyDist > 700.f && !Gun->bReloading);
			if (Gun->AmmoInMag <= 0 && Gun->ReserveAmmo <= 0 && Now - B.LastLog > 5.0) { UE_LOG(LogTemp, Warning, TEXT("OORBOT PROBLEM out of ammo in a fight")); B.LastLog = Now; }
			if (Gun->AmmoInMag <= 0 && Gun->ReserveAmmo > 0 && !Gun->bReloading) Gun->BotReload();
			else if (Err < (bAimbot ? 4.f : 2.5f) && Now - B.LastShot > Gun->FireInterval + (bAimbot ? 0.f : FMath::FRandRange(0.06f, 0.22f))) { Gun->BotFire(); B.LastShot = Now; if (bRecord) UE_LOG(LogTemp, Display, TEXT("OORREC shot frame %llu"), (unsigned long long)GFrameCounter); }
		}
		// Side-step between shots instead of standing still.
		if (Now > B.NextStrafeSwap)
		{
			B.NextStrafeSwap = Now + FMath::FRandRange(0.9f, 2.2f);
			const float R = FMath::FRand();
			B.FightStrafe = R < 0.25f ? 0.f : (R < 0.62f ? 0.7f : -0.7f);
		}
		if (B.FightStrafe != 0.f) C->AddMovementInput(FRotationMatrix(FRotator(0, Ctrl.Yaw, 0)).GetUnitAxis(EAxis::Y), B.FightStrafe);
		B.LastProgressTime = Now;    // fighting is not being stuck
		const int32 KillsNow = Gun ? Gun->Kills : 0;
		if (KillsNow != B.Kills) { B.Kills = KillsNow; UE_LOG(LogTemp, Display, TEXT("OORBOT killed a robot (%d)"), B.Kills); }
		return;
	}
	if (Gun && Gun->bAiming) Gun->BotSetAiming(false);
	if (B.bInFight) { B.bInFight = false; UE_LOG(LogTemp, Display, TEXT("OORBOT fight over (kills %d, health %.0f)"), Gun ? Gun->Kills : 0, Hp ? Hp->Health : 0.f); if (Gun && Gun->AmmoInMag < Gun->MagazineSize && Gun->ReserveAmmo > 0) Gun->BotReload(); }

	// ---- travel: follow the objective marker
	FVector Goal;
	FString Label;
	if (!HasMarker(Goal, Label))
	{
		if (Now - B.LastLog > 10.0) { UE_LOG(LogTemp, Display, TEXT("OORBOT no marker (stage %d)"), StoryStage); B.LastLog = Now; }
		B.LastProgressTime = Now;   // waiting for the story is not being stuck
		B.LastProgressSpot = C->GetActorLocation();
		return;
	}
	const FVector Me = C->GetActorLocation();
	const float GoalDist = FVector::Dist2D(Me, Goal);

	// At the radio: press E like a player until the rescue starts.
	// Must be standing on the radio room floor (reached by the stone stair), not under or beside it.
	if (Label == TEXT("RADIO") && GoalDist < 260.f && FVector::Dist(Me, B.WalkTarget) < 250.f)
	{
		TurnToward((Goal - Eye).Rotation(), 150.f);
		if (Now - B.LastUsePress > 4.0)
		{
			B.LastUsePress = Now;
			UE_LOG(LogTemp, Display, TEXT("OORBOT pressing E at the radio"));
			Shot(TEXT("radio"));
			PressKey(EKeys::E);
		}
		if (Now - B.LastProgressTime > 30.0) { UE_LOG(LogTemp, Warning, TEXT("OORBOT PROBLEM the radio does not start the rescue")); B.LastProgressTime = Now; }
		return;
	}

	// Plan a walking route along the navmesh to the marker (re-planned every few seconds or when the
	// goal moves). Markers can sit on an object (the radio, a part on a shelf): aim for the nearest
	// walkable spot instead.
	if (B.DoorPhase == 1 && Now - B.LastPathTime > 4.0)
	{
		B.LastPathTime = Now;
		UNavigationPath* P = UNavigationSystemV1::FindPathToLocationSynchronously(W, Me, B.DoorFront, C);
		B.Path.Reset();
		B.PathIndex = 0;
		if (P && P->IsValid() && P->PathPoints.Num() > 1 && !P->IsPartial()) B.Path = P->PathPoints; else B.Path = { Me, B.DoorFront };
		B.PathIndex = 1;
	}
	else if (B.DoorPhase == 0 && (Now - B.LastPathTime > 4.0 || FVector::Dist(Goal, B.PathGoal) > 200.f))
	{
		B.LastPathTime = Now;
		B.PathGoal = Goal;
		B.Path.Reset();
		B.PathIndex = 0;
		UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(W);
		// Try walkable spots from the marker's height downward (a roof above the radio room is
		// navmesh too) and keep the first one with a complete walking route, like a player who
		// looks for the way in (the radio room: up the stone stair and through the door).
		FVector Target = Goal;
		UNavigationPath* Best = nullptr;
		for (int32 k = 0; Nav && k <= 10 && !Best; ++k)
		{
			FNavLocation OnNav;
			const FVector Probe = Goal - FVector(0, 0, 100.f * k);
			if (!Nav->ProjectPointToNavigation(Probe, OnNav, FVector(250.f, 250.f, 60.f))) continue;
			UNavigationPath* P = UNavigationSystemV1::FindPathToLocationSynchronously(W, Me, OnNav.Location, C);
			if (P && P->IsValid() && P->PathPoints.Num() > 1 && !P->IsPartial()) { Best = P; Target = OnNav.Location; }
		}
		if (!Best && Nav)
		{
			FNavLocation OnNav;
			if (Nav->ProjectPointToNavigation(Goal, OnNav, FVector(500.f, 500.f, 900.f))) Target = OnNav.Location;
			Best = UNavigationSystemV1::FindPathToLocationSynchronously(W, Me, Target, C);
		}
		B.WalkTarget = Target;
		const bool bNoRoute = !Best || !Best->IsValid() || Best->PathPoints.Num() < 2 || Best->IsPartial();
		if (bNoRoute && Nav)
		{
			// The way in is through a door: pick the one that lies between here and the goal.
			const float Direct = FVector::Dist2D(Me, Goal);
			int32 Pick = INDEX_NONE;
			float PickCost = TNumericLimits<float>::Max();
			for (int32 i = 0; i < Doors.Num(); ++i)
			{
				if (!Doors[i].Actor.IsValid()) continue;
				if (const double* Used = B.DoorUsedAt.Find(i)) if (Now - *Used < 30.0) continue;
				const FVector Dc = Doors[i].Center;
				const float Via = FVector::Dist2D(Me, Dc) + FVector::Dist2D(Dc, Goal);
				if (FVector::Dist2D(Dc, Goal) < Direct + 300.f && Via < Direct * 1.6f + 2000.f && Via < PickCost) { PickCost = Via; Pick = i; }
			}
			if (Pick != INDEX_NONE)
			{
				const FOORDoor& Dr = Doors[Pick];
				const FVector Wd = (Dr.Center - Dr.Hinge).GetSafeNormal2D();
				const FVector N(-Wd.Y, Wd.X, 0.f);
				const float Side = FVector::DotProduct(Me - Dr.Center, N) >= 0.f ? 1.f : -1.f;
				FNavLocation Front;
				const FVector FrontWant = Dr.Center + N * Side * 160.f;
				if (!Nav->ProjectPointToNavigation(FrontWant, Front, FVector(120.f, 120.f, 300.f))) Front.Location = FrontWant - FVector(0, 0, 100.f);
				{
					UNavigationPath* P = UNavigationSystemV1::FindPathToLocationSynchronously(W, Me, Front.Location, C);
					const bool bRoute = P && P->IsValid() && P->PathPoints.Num() > 1 && !P->IsPartial();
					// Close to the door but no route to it (navmesh broken here): walk straight there.
					if (bRoute || FVector::Dist2D(Me, Front.Location) < 2000.f)
					{
						if (bRoute) B.Path = P->PathPoints; else B.Path = { Me, Front.Location };
						B.PathIndex = 1;
						B.DoorPlan = Pick;
						B.DoorPhase = 1;
						B.DoorFront = Front.Location;
						B.DoorBack = Dr.Center - N * Side * 170.f;
						B.DoorBack.Z = Front.Location.Z;
						UE_LOG(LogTemp, Display, TEXT("OORBOT no route to %s: going in by door %d (%s, %d points, climbs %.1f m)"),
							*Label, Pick, bRoute ? TEXT("route") : TEXT("straight"), B.Path.Num(), (Front.Location.Z - Me.Z) / 100.f);
					}
					else UE_LOG(LogTemp, Display, TEXT("OORBOT door %d is %.0f m away and has no route to it"), Pick, FVector::Dist2D(Me, Front.Location) / 100.f);
				}
			}
		}
		if (B.DoorPhase == 0 && Best && Best->IsValid() && Best->PathPoints.Num() > 1) { B.Path = Best->PathPoints; B.PathIndex = 1; }
		if (B.Path.Num() == 0 && Now - B.LastNoPathLog > 20.0)
		{
			B.LastNoPathLog = Now;
			UE_LOG(LogTemp, Warning, TEXT("OORBOT PROBLEM no walking route from %s to %s; walking straight"), *Me.ToCompactString(), *Label);
		}
		else if (B.Path.Num() > 0 && Label != B.LastRouteLabel)
		{
			B.LastRouteLabel = Label;
			float Len = 0.f;
			for (int32 i = 1; i < B.Path.Num(); ++i) Len += FVector::Dist(B.Path[i - 1], B.Path[i]);
			UE_LOG(LogTemp, Display, TEXT("OORBOT route to %s: %d points, %.0f m"), *Label, B.Path.Num(), Len / 100.f);
		}
	}

	// Door plan: at the door, face it and press E until it is open, then walk straight in.
	if (B.DoorPhase > 0)
	{
		if (!Doors.IsValidIndex(B.DoorPlan)) B.DoorPhase = 0;
		else
		{
			FOORDoor& Dr = Doors[B.DoorPlan];
			if (B.DoorPhase == 1 && FVector::Dist2D(Me, B.DoorFront) < 110.f && FMath::Abs(Me.Z - B.DoorFront.Z) < 150.f) { B.DoorPhase = 2; B.DoorPhaseSince = Now; }
			if (B.DoorPhase == 2)
			{
				TurnToward((Dr.Center - Eye).Rotation(), 180.f);
				if (FVector::Dist2D(Me, B.DoorFront) > 60.f) C->AddMovementInput((B.DoorFront - Me).GetSafeNormal2D(), 0.4f);
				if (FMath::IsNearlyZero(Dr.Target))
				{
					if (Now - B.LastUsePress > 2.0)
					{
						B.LastUsePress = Now;
						UE_LOG(LogTemp, Display, TEXT("OORBOT at door %d: opening it (E)"), B.DoorPlan);
						Shot(TEXT("door"));
						PressKey(EKeys::E);
					}
					if (Now - B.DoorPhaseSince > 12.0) { UE_LOG(LogTemp, Warning, TEXT("OORBOT PROBLEM door %d does not open"), B.DoorPlan); B.DoorUsedAt.Add(B.DoorPlan, Now); B.DoorPhase = 0; }
				}
				else if (FMath::Abs(Dr.Angle) > 80.f) { B.DoorPhase = 3; B.DoorPhaseSince = Now; UE_LOG(LogTemp, Display, TEXT("OORBOT door %d open: going in"), B.DoorPlan); }
				B.LastProgressTime = Now;
				return;
			}
			if (B.DoorPhase == 3)
			{
				const FVector In = (B.DoorBack - Me).GetSafeNormal2D();
				TurnToward(FRotator(-3.f, In.Rotation().Yaw, 0.f), 200.f);
				C->AddMovementInput(In, 1.f);
				if (FVector::Dist2D(Me, B.DoorBack) < 90.f || Now - B.DoorPhaseSince > 6.0)
				{
					UE_LOG(LogTemp, Display, TEXT("OORBOT through door %d at %s"), B.DoorPlan, *Me.ToCompactString());
					B.DoorUsedAt.Add(B.DoorPlan, Now);
					B.DoorPhase = 0;
					B.DoorPlan = -1;
					B.LastPathTime = -100.0;
				}
				B.LastProgressTime = Now;
				return;
			}
		}
	}

	// A closed door on the route: stop, face it and press E like a player.
	if (GetDoorPrompt() == 1)
	{
		const int32 D = FindDoorInReach();
		if (Doors.IsValidIndex(D))
		{
			const FVector DoorAt = Doors[D].Center;
			bool bOnRoute = FVector::Dist2D(Goal, DoorAt) < 1500.f;
			for (int32 i = B.PathIndex; i < B.Path.Num() && i < B.PathIndex + 3 && !bOnRoute; ++i)
			{
				const FVector A = i == B.PathIndex ? Me : B.Path[i - 1];
				bOnRoute = FMath::PointDistToSegment(DoorAt, A, B.Path[i]) < 220.f;
			}
			if (bOnRoute)
			{
				TurnToward((DoorAt - Eye).Rotation(), 180.f);
				if (Now - B.LastUsePress > 2.5)
				{
					B.LastUsePress = Now;
					UE_LOG(LogTemp, Display, TEXT("OORBOT opening a door (E) at %s"), *DoorAt.ToCompactString());
					Shot(TEXT("door"));
					PressKey(EKeys::E);
				}
				B.LastProgressTime = Now;
				return;
			}
		}
	}
	// ---- walking: follow the route and see obstacles (trees, rocks, walls, props) before touching them
	const UCapsuleComponent* Cap = C->GetCapsuleComponent();
	const float Radius = Cap->GetScaledCapsuleRadius();
	const float HalfH = Cap->GetScaledCapsuleHalfHeight();
	const float StepUp = C->GetCharacterMovement()->MaxStepHeight + 5.f;
	FCollisionQueryParams SweepQ(TEXT("OORBotSweep"), false, C);
	for (TActorIterator<AOORRobot> It(W); It; ++It) SweepQ.AddIgnoredActor(*It);   // robots move; the fight code handles them
	if (AOORCompanionDrone* K = GetDrone()) SweepQ.AddIgnoredActor(K);
	// The body, lifted by a step and shortened to match, so steps, kerbs and the ground itself don't count.
	const FCollisionShape Body = FCollisionShape::MakeCapsule(Radius + 8.f, FMath::Max(Radius + 8.f, HalfH - StepUp * 0.5f));
	const FVector Lift(0, 0, StepUp * 0.5f);
	auto OnGround = [&](const FVector& P)   // capsule centre standing on the ground at P (follows slopes)
	{
		FHitResult G;
		if (W->LineTraceSingleByChannel(G, P + FVector(0, 0, 120.f), P - FVector(0, 0, 400.f), ECC_Visibility, SweepQ) && G.ImpactNormal.Z > 0.7f)
			return G.ImpactPoint + FVector(0, 0, HalfH + 2.f);
		return P;
	};
	UNavigationSystemV1* WalkNav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(W);
	// Straight line stays on the walkable navmesh (no ledge, gorge or river on the way).
	auto StaysOnNav = [&](const FVector& From, const FVector& To)
	{
		if (!WalkNav) return true;
		FVector HitAt;
		return !UNavigationSystemV1::NavigationRaycast(W, From - FVector(0, 0, HalfH), To - FVector(0, 0, HalfH), HitAt, nullptr, C->GetController());
	};
	// A spot to step to: on the navmesh and not a drop.
	auto SafeStep = [&](const FVector& To)
	{
		if (!WalkNav) return true;
		FNavLocation N;
		if (!WalkNav->ProjectPointToNavigation(To - FVector(0, 0, HalfH), N, FVector(60.f, 60.f, 120.f))) return false;
		return N.Location.Z > Me.Z - HalfH - 90.f;
	};
	auto Blocked = [&](const FVector& From, const FVector& To, FHitResult* Out)
	{
		FHitResult H;
		if (!W->SweepSingleByChannel(H, From + Lift, To + Lift, FQuat::Identity, ECC_Pawn, Body, SweepQ)) return false;
		if (H.bStartPenetrating || H.ImpactNormal.Z > 0.7f) return false;   // already touching / walkable ground
		if (Out) *Out = H;
		return true;
	};

	// Route points are on the floor; head for the farthest of the next few that is in clear reach,
	// so the walk is a smooth line instead of point-to-point zig-zags.
	while (B.Path.IsValidIndex(B.PathIndex) && FVector::Dist2D(Me, B.Path[B.PathIndex]) < 120.f) ++B.PathIndex;
	if (Now - B.LastSmooth > 0.25)
	{
		B.LastSmooth = Now;
		for (int32 i = FMath::Min(B.PathIndex + 3, B.Path.Num() - 1); i > B.PathIndex; --i)
		{
			const FVector P = B.Path[i] + FVector(0, 0, HalfH);
			if (FVector::Dist2D(Me, P) < 2500.f && FMath::Abs(P.Z - Me.Z) < 250.f && StaysOnNav(Me, P) && !Blocked(Me, P, nullptr)) { B.PathIndex = i; break; }
		}
	}
	FVector Next = Goal;
	if (B.Path.IsValidIndex(B.PathIndex)) Next = B.Path[B.PathIndex];

	FVector Want = (Next - Me).GetSafeNormal2D();
	if (Want.IsNearlyZero()) Want = FRotator(0, Ctrl.Yaw, 0).Vector();
	// Feel ahead along the ground; if the way is blocked, take the nearest clear heading to the
	// route, keeping to one side of the obstacle until past it.
	const float Feel = FMath::Clamp(FVector::Dist2D(Me, Next) + Radius, 160.f, 380.f);
	FVector Dir = Want;
	FHitResult Hit;
	if (Now < B.BackUpUntil) Dir = -Want;
	else if (Blocked(Me, OnGround(Me + Want * Feel), &Hit))
	{
		if (Now > B.AvoidSideUntil)   // pass on the side of the obstacle nearer the route's next turn
		{
			const FVector ToHit = (Hit.ImpactPoint - Me).GetSafeNormal2D();
			B.AvoidSide = FVector::CrossProduct(Want, ToHit).Z > 0.f ? -1.f : 1.f;
		}
		B.AvoidSideUntil = Now + 1.5;
		bool bFound = false;
		for (const float Ang : { 15.f, 30.f, 45.f, 60.f, 75.f, 90.f, 115.f, 140.f })
		{
			for (int32 k = 0; k < 2 && !bFound; ++k)
			{
				const float Side = k == 0 ? B.AvoidSide : -B.AvoidSide;
				const FVector D = Want.RotateAngleAxis(Ang * Side, FVector::UpVector);
				const FVector To = OnGround(Me + D * Feel);
				if (SafeStep(To) && !Blocked(Me, To, nullptr)) { Dir = D; bFound = true; if (k == 1) B.AvoidSide = Side; }
			}
			if (bFound) break;
		}
		if (!bFound) { B.BackUpUntil = Now + 0.6; B.LastPathTime = -100.0; Dir = -Want; }
		if (Now - B.LastAvoidLog > 4.0)
		{
			B.LastAvoidLog = Now;
			++B.Avoids;
			UE_LOG(LogTemp, Display, TEXT("OORBOT walking round %s (%s)"), Hit.GetActor() ? *Hit.GetActor()->GetActorNameOrLabel() : TEXT("?"), bFound ? TEXT("detour") : TEXT("backing up"));
		}
	}
	if (Now < B.StrafeUntil) Dir = (Dir + FVector::CrossProduct(FVector::UpVector, Dir) * B.StrafeSign * 1.2f).GetSafeNormal2D();

	// Face the way it walks (not a point off the route), eyes a little down at the ground ahead.
	FRotator Look = Dir.Rotation();
	if (Now < B.BackUpUntil) Look = Want.Rotation();
	{
		const FVector Ahead = OnGround(Me + Dir * 600.f);
		Look.Pitch = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(Ahead.Z - Me.Z, 600.f)) - 5.f, -25.f, 20.f);
	}
	TurnToward(Look, 160.f);
	C->AddMovementInput(Dir, 1.f);

	// Ping now and then while exploring (KITE marks robots ahead).
	if (AOORCompanionDrone* K = GetDrone())
		if (StoryStage >= 1 && K->GetPingCooldownLeft() <= 0.f && Now - B.LastPing > 45.0) { K->Ping(); B.LastPing = Now; }

	// Stuck: no real progress for a while -> jump and side-step; much longer -> nudge (a problem).
	if (FVector::Dist2D(Me, B.LastProgressSpot) > 150.f) { B.LastProgressSpot = Me; B.LastProgressTime = Now; }
	const double Since = Now - B.LastProgressTime;
	if (Since > 2.0 && Now > B.BackUpUntil && Now > B.StrafeUntil && Since < 2.5)
	{
		B.BackUpUntil = Now + 0.5;      // back off, try the other side, plan again
		B.AvoidSide = -B.AvoidSide;
		B.AvoidSideUntil = Now + 2.0;
		B.LastPathTime = -100.0;
	}
	if (Since > 3.5 && Now > B.StrafeUntil)
	{
		C->Jump();
		B.StrafeSign = -B.StrafeSign;
		B.StrafeUntil = Now + 1.2;
	}
	if (Since > 30.0)
	{
		++B.Stuck;
		UE_LOG(LogTemp, Warning, TEXT("OORBOT PROBLEM stuck for 30 s at %s heading to %s (%.0f m away)"), *Me.ToCompactString(), *Label, GoalDist / 100.f);
		Shot(TEXT("stuck"));
		C->TeleportTo(Me + (Next - Me).GetSafeNormal() * 300.f + FVector(0, 0, 150), C->GetActorRotation());
		B.LastProgressTime = Now;
		B.LastProgressSpot = Me;
	}

	if (Now - B.LastLog > 10.0)
	{
		B.LastLog = Now;
		UE_LOG(LogTemp, Display, TEXT("OORBOT t=%.0f at %s -> %s %.0f m  hp %.0f  ammo %d/%d  path %d/%d"),
			Now - B.Started, *Me.ToCompactString(), *Label, GoalDist / 100.f, Hp ? Hp->Health : 0.f,
			Gun ? Gun->AmmoInMag : 0, Gun ? Gun->ReserveAmmo : 0, B.PathIndex, B.Path.Num());
	}
	if (Now - B.LastScreenshot > 15.0) Shot(TEXT("walk"));
}
