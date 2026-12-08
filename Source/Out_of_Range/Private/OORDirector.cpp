#include "OORDirector.h"
#include <atomic>
extern std::atomic<double> GOORAudioFlowingFor;
#include "AudioMixerBlueprintLibrary.h"
#include "Misc/PackageName.h"
#include "OORCompanionDrone.h"
#include "OORGameInstance.h"
#include "OORRobot.h"
#include "OORRobotAIController.h"
#include "OORHealthComponent.h"
#include "OORPlayerCombatComponent.h"
#include "OORMenuWidget.h"
#include "LevelSequenceActor.h"
#include "RHI.h"
#include "Scalability.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "OORLoadingScreen.h"
#include "LevelSequencePlayer.h"
#include "LevelSequence.h"
#include "Camera/CameraActor.h"
#include "Components/AudioComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Engine/Font.h"
#include "Engine/FontFace.h"
#include "Misc/Paths.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "Containers/Ticker.h"
#include "Sound/SoundBase.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "GameFramework/HUD.h"
#include "Camera/CameraComponent.h"
#include "Framework/Application/SlateApplication.h"

static TWeakObjectPtr<AOORDirector> GOORDirector;

AOORDirector::AOORDirector()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	RadioPartNames = { TEXT("Fuse"), TEXT("Power Cable"), TEXT("Battery") };
	FontRegular = TSoftObjectPtr<UObject>(FSoftObjectPath(TEXT("/Game/LastSignal/UI/Fonts/Rajdhani-SemiBold.Rajdhani-SemiBold")));
	FontBold = TSoftObjectPtr<UObject>(FSoftObjectPath(TEXT("/Game/LastSignal/UI/Fonts/Rajdhani-Bold.Rajdhani-Bold")));
}

AOORDirector* AOORDirector::Get(const UObject* WorldContext)
{
	UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	if (!World) return nullptr;
	if (GOORDirector.IsValid() && GOORDirector->GetWorld() == World) return GOORDirector.Get();
	TActorIterator<AOORDirector> It(World);
	if (!It) return nullptr;
	GOORDirector = *It;
	return *It;
}

void AOORDirector::BeginPlay()
{
	// -OORRecord: stream the game mix to disk from the first rendered buffer (see OORPlaytestBot.cpp).
	if (FParse::Param(FCommandLine::Get(), TEXT("OORRecord"))) StartPlaytestAudio();
	Super::BeginPlay();
	GOORDirector = this;

	UOORGameInstance* GI = Cast<UOORGameInstance>(GetGameInstance());
	if (GI) GI->ApplySettings();

	TrySetupPlayer();
	FactoryRobotsTotal = GetHostilesNearFactory();

	UE_LOG(LogTemp, Display, TEXT("OORDIR begin: robots near factory %d"), FactoryRobotsTotal);
	if (FParse::Param(FCommandLine::Get(), TEXT("OORTestNewGame")))
	{
		// Debug: press New Game from the main menu, then report the camera's view target for a while.
		TWeakObjectPtr<AOORDirector> Self(this);
		TSharedRef<int32> Count = MakeShared<int32>(0);
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Self, Count](float)
		{
			if (!Self.IsValid()) return false;
			if ((*Count)++ == 0) { Self->StartNewGame(EOORDifficulty::Normal); return true; }
			APlayerController* PC = UGameplayStatics::GetPlayerController(Self.Get(), 0);
			AActor* VT = PC ? PC->GetViewTarget() : nullptr;
			UE_LOG(LogTemp, Display, TEXT("OORVIEW t=%d target=%s pawn=%s"), (*Count - 1) * 2, VT ? *VT->GetName() : TEXT("none"), PC && PC->GetPawn() ? *PC->GetPawn()->GetName() : TEXT("none"));
			return *Count < 30;
		}), 2.f);
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("OORTopShot")) || FParse::Param(FCommandLine::Get(), TEXT("OORSeqShot")) || FCString::Strifind(FCommandLine::Get(), TEXT("OORSeqShot="))
		|| FCString::Strifind(FCommandLine::Get(), TEXT("OORCamShot=")))
	{
		// Real-time ticker: the main menu pauses the world, which would hold a world timer.
		TWeakObjectPtr<AOORDirector> Self(this);
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Self](float)
		{
			if (!Self.IsValid()) return false;
			// Wait out the loading screen: its hitches would otherwise eat a running cutscene.
			UGameInstance* G = Self->GetGameInstance();
			UOORLoadingScreen* LS = G ? G->GetSubsystem<UOORLoadingScreen>() : nullptr;
			if (LS && LS->IsShowing()) return true;
			Self->DebugCapture();
			return false;
		}), 1.f);
	}
	if ((GI && GI->bSkipMainMenuOnce) || FParse::Param(FCommandLine::Get(), TEXT("OORAutoStart")))
	{
		if (GI) GI->bSkipMainMenuOnce = false;
		BeginGameplay();
	}
	else
	{
		ShowMenu(EOORMenuPage::Main);
		if (MenuCamera)
		{
			if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0)) PC->SetViewTarget(MenuCamera);
		}
		if (USoundBase* M = MenuMusic.LoadSynchronous())
		{
			MusicComp = UGameplayStatics::SpawnSound2D(this, M, 0.6f, 1.f, 0.f, nullptr, true);
		}
	}
}

void AOORDirector::DebugCapture()
{
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	if (!PC) return;
	UGameplayStatics::SetGamePaused(this, false);
	UWidgetLayoutLibrary::RemoveAllWidgets(this);
	if (AHUD* H = PC->GetHUD()) H->bShowHUD = false;
	if (GEngine) GEngine->bEnableOnScreenDebugMessages = false;
	PC->ConsoleCommand(TEXT("DisableAllScreenMessages"));
	if (MusicComp) MusicComp->Stop();

	float SeqTime = -1.f;
	if (FParse::Value(FCommandLine::Get(), TEXT("OORSeqShot="), SeqTime))
	{
		for (TActorIterator<ALevelSequenceActor> It(GetWorld()); It; ++It)
		{
			ULevelSequence* Seq = It->GetSequence();
			if (!Seq || !Seq->GetName().Contains(TEXT("Arrival"))) continue;
			if (ULevelSequencePlayer* P = It->GetSequencePlayer())
			{
				P->Play();
				FMovieSceneSequencePlaybackParams At(SeqTime, EUpdatePositionMethod::Jump);
				P->SetPlaybackPosition(At);
				if (!FParse::Param(FCommandLine::Get(), TEXT("OORSeqPlay"))) P->Pause();  // -OORSeqPlay: keep running (particles)
				UE_LOG(LogTemp, Display, TEXT("OORDIR seq shot %s at %.2f"), *Seq->GetName(), SeqTime);
				TWeakObjectPtr<APlayerController> WPC = PC;
				FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WPC](float)
				{
					if (WPC.IsValid() && WPC->PlayerCameraManager)
					{
						UE_LOG(LogTemp, Display, TEXT("OORDIR seq cam %s %s target=%s"), *WPC->PlayerCameraManager->GetCameraLocation().ToString(),
							*WPC->PlayerCameraManager->GetCameraRotation().ToString(), *GetNameSafe(WPC->GetViewTarget()));
					}
					return false;
				}), 2.f);
			}
			break;
		}
		return;
	}

	// -OORCamShot="X,Y,Z,Pitch,Yaw;X,Y,Z,Pitch,Yaw;..." photographs the level from each camera in turn
	// (Saved/CamShots/cam_N.png), 4 s apart so streaming and lighting settle.
	FString CamList;
	if (FParse::Value(FCommandLine::Get(), TEXT("OORCamShot="), CamList, false))
	{
		CamList.TrimQuotesInline();
		TArray<FString> Specs;
		CamList.ParseIntoArray(Specs, TEXT(";"));
		TSharedRef<int32> Index = MakeShared<int32>(-1);
		TWeakObjectPtr<APlayerController> WPC = PC;
		TWeakObjectPtr<UWorld> WW = GetWorld();
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Specs, Index, WPC, WW](float)
		{
			if (!WPC.IsValid() || !WW.IsValid()) return false;
			if (*Index >= 0)
				FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("%s/CamShots/cam_%d.png"), *FPaths::ProjectSavedDir(), *Index), false, false);
			if (++(*Index) >= Specs.Num()) { UE_LOG(LogTemp, Display, TEXT("OORDIR cam shots done")); return false; }
			TArray<FString> V;
			Specs[*Index].ParseIntoArray(V, TEXT(","));
			if (V.Num() < 5) return true;
			const FVector L(FCString::Atof(*V[0]), FCString::Atof(*V[1]), FCString::Atof(*V[2]));
			const FRotator R(FCString::Atof(*V[3]), FCString::Atof(*V[4]), 0.f);
			if (ACameraActor* Cam = WW->SpawnActor<ACameraActor>(L, R))
			{
				Cam->GetCameraComponent()->SetFieldOfView(80.f);
				Cam->GetCameraComponent()->bConstrainAspectRatio = false;
				WPC->SetViewTarget(Cam);
				WPC->ConsoleCommand(TEXT("r.MotionBlurQuality 0"));
			}
			return true;
		}), 4.f);
		return;
	}

	// Top view over the island and the bay factory, wide side across the screen.
	const FVector Center(2000.f, -5000.f, 0.f);
	ACameraActor* Cam = GetWorld()->SpawnActor<ACameraActor>(Center + FVector(0.f, 0.f, 34000.f), FRotator(-90.f, -90.f, 0.f));
	if (Cam)
	{
		Cam->GetCameraComponent()->SetFieldOfView(60.f);
		Cam->GetCameraComponent()->bConstrainAspectRatio = false;
		PC->SetViewTarget(Cam);
		PC->ConsoleCommand(TEXT("showflag.fog 0"));
		PC->ConsoleCommand(TEXT("showflag.volumetricfog 0"));
		UE_LOG(LogTemp, Display, TEXT("OORDIR top shot"));
	}
}

void AOORDirector::EndPlay(const EEndPlayReason::Type Reason)
{
	SavePlaytestAudio(TEXT("game closing"));
	if (GOORDirector.Get() == this) GOORDirector.Reset();
	Super::EndPlay(Reason);
}

EOORDifficulty AOORDirector::GetDifficulty() const
{
	if (UOORGameInstance* GI = Cast<UOORGameInstance>(GetGameInstance()))
	{
		if (UOORSaveGame* S = GI->GetSave()) return S->Difficulty;
	}
	return EOORDifficulty::Normal;
}

UFont* AOORDirector::GetHudFont(bool bBold)
{
	TObjectPtr<UFont>& Cached = bBold ? RuntimeFontBold : RuntimeFontRegular;
	if (Cached) return Cached;
	const TSoftObjectPtr<UObject>& Soft = bBold ? FontBold : FontRegular;
	UObject* Asset = (!Soft.IsNull() && FPackageName::DoesPackageExist(Soft.ToSoftObjectPath().GetLongPackageName())) ? Soft.LoadSynchronous() : nullptr;
	if (UFont* F = Cast<UFont>(Asset))
	{
		Cached = F;
	}
	else if (UFontFace* Face = Cast<UFontFace>(Asset))
	{
		UFont* NewFont = NewObject<UFont>(this);
		NewFont->FontCacheType = EFontCacheType::Runtime;
		NewFont->LegacyFontSize = 24;
		FTypefaceEntry& Entry = NewFont->GetMutableInternalCompositeFont().DefaultTypeface.Fonts.AddDefaulted_GetRef();
		Entry.Name = TEXT("Regular");
		Entry.Font = FFontData(Face);
		Cached = NewFont;
	}
	else
	{
		// Rajdhani ships as plain .ttf files (non-asset directory) and is loaded from disk.
		const FString File = FPaths::ProjectContentDir() / (bBold ? TEXT("LastSignal/UI/Fonts/Rajdhani-Bold.ttf") : TEXT("LastSignal/UI/Fonts/Rajdhani-SemiBold.ttf"));
		if (FPaths::FileExists(File))
		{
			UFont* NewFont = NewObject<UFont>(this);
			NewFont->FontCacheType = EFontCacheType::Runtime;
			NewFont->LegacyFontSize = 24;
			FTypefaceEntry& Entry = NewFont->GetMutableInternalCompositeFont().DefaultTypeface.Fonts.AddDefaulted_GetRef();
			Entry.Name = TEXT("Regular");
			Entry.Font = FFontData(File, EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
			Cached = NewFont;
		}
		else
		{
			Cached = GEngine ? GEngine->GetLargeFont() : nullptr;
		}
	}
	return Cached;
}

// ---------------------------------------------------------------- player

UOORHealthComponent* AOORDirector::GetPlayerHealth() const { return PlayerHealth; }
UOORPlayerCombatComponent* AOORDirector::GetPlayerCombat() const { return PlayerCombat; }

void AOORDirector::TrySetupPlayer()
{
	if (bPlayerReady) return;
	APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Pawn || !Pawn->GetController()) return;

	const FOORDifficultyTuning T = FOORDifficultyTuning::For(GetDifficulty());

	PlayerHealth = Pawn->FindComponentByClass<UOORHealthComponent>();
	if (!PlayerHealth)
	{
		PlayerHealth = NewObject<UOORHealthComponent>(Pawn, TEXT("OOR_Health"));
		PlayerHealth->RegisterComponent();
	}
	PlayerHealth->ResetHealth(T.PlayerMaxHealth);
	PlayerHealth->RegenPerSec = T.PlayerRegenPerSec;
	PlayerHealth->OnDeath.AddUniqueDynamic(this, &AOORDirector::HandlePlayerDeath);
	PlayerHealth->OnDamaged.AddUniqueDynamic(this, &AOORDirector::HandlePlayerDamaged);

	PlayerCombat = Pawn->FindComponentByClass<UOORPlayerCombatComponent>();
	if (!PlayerCombat)
	{
		PlayerCombat = NewObject<UOORPlayerCombatComponent>(Pawn, TEXT("OOR_Combat"));
		PlayerCombat->PistolMeshAsset = PistolMesh;
		PlayerCombat->ViewOffset = PistolViewOffset;
		PlayerCombat->ViewRotation = PistolViewRotation;
		PlayerCombat->ViewScale = PistolViewScale;
		PlayerCombat->MuzzleOffset = PistolMuzzleOffset;
		PlayerCombat->AimOffset = PistolAimOffset;
		PlayerCombat->FireSound = PistolFireSound;
		PlayerCombat->ReloadSound = PistolReloadSound;
		PlayerCombat->MuzzleFlash = PistolMuzzleFlash;
		PlayerCombat->ImpactFX = ImpactFX;
		PlayerCombat->RegisterComponent();
	}
	PlayerCombat->ReserveAmmo = T.StartReserveAmmo;
	PlayerCombat->AmmoInMag = PlayerCombat->MagazineSize;

	CheckpointLocation = Pawn->GetActorLocation();
	CheckpointRotation = Pawn->GetControlRotation();
	bPlayerReady = true;
}

void AOORDirector::HandlePlayerDamaged(float Damage, AActor* DamageCauser)
{
	if (FParse::Param(FCommandLine::Get(), TEXT("OORTestFactory"))) UE_LOG(LogTemp, Display, TEXT("OORDIR player hit %.0f by %s, hp %.0f"), Damage, DamageCauser ? *DamageCauser->GetName() : TEXT("?"), PlayerHealth ? PlayerHealth->Health : -1.f);
	LastHurtTime = GetWorld()->GetTimeSeconds();
	if (DamageCauser) LastHurtFrom = DamageCauser->GetActorLocation();
	if (PlayerHealth && !bSaidLowHealth && PlayerHealth->GetFraction() < 0.35f)
	{
		bSaidLowHealth = true;
		Say(TEXT("KITE"), TEXT("Your vitals are dropping. Break line of sight and let me patch you up."));
	}
}

void AOORDirector::NotifyPlayerHitFrom(const FVector& From)
{
	LastHurtTime = GetWorld()->GetTimeSeconds();
	LastHurtFrom = From;
}

void AOORDirector::HandlePlayerDeath(AActor* Killer)
{
	UE_LOG(LogTemp, Display, TEXT("OORDIR player died"));
	bPlayerDead = true;
	++Deaths;
	if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0)) Pawn->DisableInput(nullptr);
	FTimerHandle H;
	GetWorldTimerManager().SetTimer(H, [this]() { ShowMenu(EOORMenuPage::Dead); }, 1.6f, false);
}

void AOORDirector::RetryFromCheckpoint()
{
	APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	HideMenu();
	if (!Pawn) return;
	Pawn->EnableInput(nullptr);
	Pawn->TeleportTo(CheckpointLocation, Pawn->GetActorRotation());
	if (AController* C = Pawn->GetController()) C->SetControlRotation(CheckpointRotation);
	const FOORDifficultyTuning T = FOORDifficultyTuning::For(GetDifficulty());
	if (PlayerHealth) PlayerHealth->ResetHealth(T.PlayerMaxHealth);
	if (PlayerCombat)
	{
		PlayerCombat->AmmoInMag = PlayerCombat->MagazineSize;
		PlayerCombat->ReserveAmmo = FMath::Max(PlayerCombat->ReserveAmmo, 24);
	}
	for (TActorIterator<AOORRobot> It(GetWorld()); It; ++It) It->ReviveForRetry();
	bPlayerDead = false;
	bSaidLowHealth = false;
	Say(TEXT("KITE"), TEXT("You went down. I got your heart going again. Let's try that again, quieter."));
}

// ---------------------------------------------------------------- menus

bool AOORDirector::IsMenuOpen() const { return Menu && Menu->IsInViewport() && Menu->GetPage() != EOORMenuPage::None; }
EOORMenuPage AOORDirector::GetMenuPage() const { return Menu ? Menu->GetPage() : EOORMenuPage::None; }

void AOORDirector::ShowMenu(EOORMenuPage Page)
{
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	if (!PC) return;
	if (!Menu)
	{
		Menu = CreateWidget<UOORMenuWidget>(PC, UOORMenuWidget::StaticClass());
		Menu->Director = this;
	}
	if (!Menu->IsInViewport()) Menu->AddToViewport(100);
	Menu->SetPage(Page);
	UGameplayStatics::SetGamePaused(this, Page != EOORMenuPage::Victory || true);
	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(Menu->TakeWidget());
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	PC->SetInputMode(Mode);
	PC->SetShowMouseCursor(true);
}

void AOORDirector::HideMenu()
{
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	if (Menu)
	{
		Menu->SetPage(EOORMenuPage::None);
		Menu->RemoveFromParent();
	}
	UGameplayStatics::SetGamePaused(this, false);
	if (PC)
	{
		PC->SetInputMode(FInputModeGameOnly());
		PC->SetShowMouseCursor(false);
	}
}

void AOORDirector::TogglePause()
{
	if (!bStarted || bVictory || bPlayerDead) return;
	if (IsMenuOpen()) HideMenu();
	else ShowMenu(EOORMenuPage::Pause);
}

void AOORDirector::PlayClick()
{
	if (USoundBase* S = UIClickSound.LoadSynchronous()) UGameplayStatics::PlaySound2D(this, S, 0.6f);
}

void AOORDirector::StartNewGame(EOORDifficulty Difficulty)
{
	UOORGameInstance* GI = Cast<UOORGameInstance>(GetGameInstance());
	if (GI && GI->GetSave())
	{
		GI->GetSave()->Difficulty = Difficulty;
		GI->SaveNow();
	}
	if (bStarted)
	{
		// A game is already running: reload the level for a clean start.
		if (GI) GI->bSkipMainMenuOnce = true;
		UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this, true)));
		return;
	}
	BeginGameplay();
}

void AOORDirector::ContinueGame()
{
	if (bStarted) HideMenu();
}

void AOORDirector::ReturnToMainMenu()
{
	if (bVictory)
	{
		UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this, true)));
		return;
	}
	ShowMenu(EOORMenuPage::Main);
}

void AOORDirector::QuitGame()
{
	UKismetSystemLibrary::QuitGame(this, UGameplayStatics::GetPlayerController(this, 0), EQuitPreference::Quit, false);
}

// ---------------------------------------------------------------- gameplay

void AOORDirector::BeginGameplay()
{
	TrySetupPlayer();
	if (FParse::Param(FCommandLine::Get(), TEXT("OORTestFactory")))
	{
		// Debug: drop the player at the factory's west approach to exercise robot AI.
		if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
		{
			const FVector L = FactoryCenter + FVector(-3400.f, 0.f, 250.f);
			FRotator Face = FVector(FactoryCenter - L).GetSafeNormal2D().Rotation();
			Pawn->TeleportTo(L, Face);
			float TestPitch = 0.f;
			if (FParse::Value(FCommandLine::Get(), TEXT("OORTestPitch="), TestPitch)) Face.Pitch = TestPitch;
			if (AController* C = Pawn->GetController()) C->SetControlRotation(Face);
			UE_LOG(LogTemp, Display, TEXT("OORDIR test teleport to %s"), *L.ToString());
			if (FParse::Param(FCommandLine::Get(), TEXT("OORTestRobot")))
			{
				// Debug: stand 5 m in front of the nearest robot, facing it, to look at its weapon.
				AOORRobot* Best = nullptr;
				for (TActorIterator<AOORRobot> It(GetWorld()); It; ++It)
				{
					if (!It->IsDead() && (!Best || FVector::DistSquared(It->GetActorLocation(), L) < FVector::DistSquared(Best->GetActorLocation(), L))) Best = *It;
				}
				if (Best)
				{
					if (AController* RC = Best->GetController()) RC->UnPossess();  // hold still for the look
					const FVector P = Best->GetActorLocation() + Best->GetActorForwardVector() * 500.f + FVector(0.f, 0.f, 30.f);
					const FRotator Look = (Best->GetActorLocation() - P).Rotation();
					Pawn->TeleportTo(P, FRotator(0.f, Look.Yaw, 0.f));
					if (AController* C = Pawn->GetController()) C->SetControlRotation(Look);
					UE_LOG(LogTemp, Display, TEXT("OORDIR test robot view %s"), *Best->GetName());
				}
			}
		}
	}
	ApplyDifficultyToWorld();
	if (MusicComp) MusicComp->FadeOut(2.f, 0.f);
	HideMenu();
	if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
	{
		// Straight to the player: the intro cutscene takes the camera next and hands back whatever was the
		// view target when it started. A blend from the menu camera would still be pending then, so the
		// cutscene used to return to the menu camera instead of first person.
		if (APawn* Pawn = PC->GetPawn()) PC->SetViewTarget(Pawn);
	}
	bStarted = true;
	// With the opening cutscene to come, the story (KITE's first lines, the objective) waits for it to end.
	if (!ArrivalPlayer.IsValid())
	{
		for (TActorIterator<ALevelSequenceActor> It(GetWorld()); It; ++It)
		{
			if (It->GetSequence() && It->GetSequence()->GetName().Contains(TEXT("Arrival"))) { ArrivalPlayer = It->GetSequencePlayer(); break; }
		}
	}
	if (ArrivalPlayer.IsValid()) StoryStage = -1;
	else SetStage(0);
}

void AOORDirector::ApplyDifficultyToWorld()
{
	const EOORDifficulty D = GetDifficulty();
	const FOORDifficultyTuning T = FOORDifficultyTuning::For(D);
	TArray<AOORRobot*> ToRemove;
	for (TActorIterator<AOORRobot> It(GetWorld()); It; ++It)
	{
		if (It->bHardOnly && !T.bSpawnHardOnlyRobots) ToRemove.Add(*It);
		else It->ApplyTuning(T);
	}
	for (AOORRobot* R : ToRemove)
	{
		if (AController* C = R->GetController()) C->Destroy();
		R->Destroy();
	}
	FactoryRobotsTotal = GetHostilesNearFactory();
	if (PlayerHealth)
	{
		PlayerHealth->ResetHealth(T.PlayerMaxHealth);
		PlayerHealth->RegenPerSec = T.PlayerRegenPerSec;
	}
	if (PlayerCombat) PlayerCombat->ReserveAmmo = T.StartReserveAmmo;
}

void AOORDirector::SpawnDrone()
{
	if (Drone) return;
	APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Pawn) return;
	UClass* DC = DroneClass.LoadSynchronous();
	if (!DC || !DC->IsChildOf(AOORCompanionDrone::StaticClass())) DC = AOORCompanionDrone::StaticClass();
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	P.Owner = Pawn;
	const FVector Loc = Pawn->GetActorLocation() + Pawn->GetActorRotation().RotateVector(DroneSpawnOffset);
	Drone = GetWorld()->SpawnActor<AOORCompanionDrone>(DC, Loc, Pawn->GetActorRotation(), P);
}

bool AOORDirector::IsGameplayActive() const
{
	return bStarted && !bVictory && !UGameplayStatics::IsGamePaused(this);
}

bool AOORDirector::IsPlayerTargetable() const
{
	return IsGameplayActive() && !bPlayerDead && !bRescuePlaying;
}

void AOORDirector::ReportNoise(const FVector& Location, float Radius)
{
	for (TActorIterator<AOORRobot> It(GetWorld()); It; ++It)
	{
		if (It->IsDead()) continue;
		if (FVector::DistSquared(It->GetActorLocation(), Location) < Radius * Radius)
		{
			if (AOORRobotAIController* AIC = Cast<AOORRobotAIController>(It->GetController())) AIC->HearNoise(Location, false);
		}
	}
}

void AOORDirector::NotifyRobotEngaged(AOORRobot* Robot)
{
	if (!bSaidEngaged)
	{
		bSaidEngaged = true;
		Say(TEXT("KITE"), TEXT("They've seen us! Get behind something solid. Aim for the head."));
	}
}

void AOORDirector::NotifyRobotKilled(AOORRobot* Robot)
{
	++RobotsKilled;
	Toast(TEXT("HOSTILE NEUTRALIZED"));
	if (!bSaidAreaClear && bSaidFactoryIntro && GetHostilesNearFactory() == 0)
	{
		bSaidAreaClear = true;
		Say(TEXT("KITE"), TEXT("The factory is quiet. No more active robots on my scan."));
	}
}

int32 AOORDirector::GetHostilesNearFactory() const
{
	int32 N = 0;
	for (TActorIterator<AOORRobot> It(GetWorld()); It; ++It)
	{
		if (!It->IsDead() && FVector::Dist2D(It->GetActorLocation(), FactoryCenter) < FactoryRadius) ++N;
	}
	return N;
}

bool AOORDirector::IsPlayerInFactory() const
{
	APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	return Pawn && FVector::Dist2D(Pawn->GetActorLocation(), FactoryCenter) < FactoryRadius;
}

int32 AOORDirector::GetPartsCollected() const
{
	int32 Gone = 0;
	for (const TObjectPtr<AActor>& P : RadioParts)
	{
		if (!IsValid(P)) ++Gone;
	}
	return Gone;
}

bool AOORDirector::HasMarker(FVector& OutLocation, FString& OutLabel) const
{
	if (!bStarted || bVictory) return false;
	if (StoryStage == 1)
	{
		// Point at the nearest part still out there.
		APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
		if (!Pawn) return false;
		float Best = TNumericLimits<float>::Max();
		bool bFound = false;
		for (int32 i = 0; i < RadioParts.Num(); ++i)
		{
			if (!IsValid(RadioParts[i])) continue;
			const float D = FVector::DistSquared(RadioParts[i]->GetActorLocation(), Pawn->GetActorLocation());
			if (D < Best)
			{
				Best = D;
				OutLocation = RadioParts[i]->GetActorLocation();
				OutLabel = RadioPartNames.IsValidIndex(i) ? RadioPartNames[i].ToUpper() : TEXT("RADIO PART");
				bFound = true;
			}
		}
		// West of the gorge with the target across it: lead the player to the bridge first.
		if (bFound && BridgeActor && !bCrossedBridge)
		{
			FVector O, E;
			BridgeActor->GetActorBounds(true, O, E);
			if (Pawn->GetActorLocation().X < O.X - E.X + 150.f && OutLocation.X > O.X)
			{
				OutLocation = FVector(O.X - E.X + 60.f, O.Y, O.Z + E.Z * 0.3f);
				OutLabel = TEXT("BRIDGE");
			}
		}
		return bFound;
	}
	if (StoryStage == 2 && RadioActor)
	{
		OutLocation = RadioActor->GetActorLocation();
		OutLabel = TEXT("RADIO");
		return true;
	}
	return false;
}

void AOORDirector::SetObjective(const FString& Title, const FString& Text)
{
	ObjectiveTitle = Title;
	ObjectiveText = Text;
}

int32 AOORDirector::FindDoorInReach() const
{
	const APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Pawn) return INDEX_NONE;
	const FVector P = Pawn->GetActorLocation();
	int32 Best = INDEX_NONE;
	float BestD = 250.f;
	for (int32 i = 0; i < Doors.Num(); ++i)
	{
		if (!Doors[i].Actor.IsValid()) continue;
		const float D = FVector::Dist2D(P, Doors[i].Center);
		if (D < BestD && FMath::Abs(P.Z - Doors[i].Center.Z) < 220.f) { BestD = D; Best = i; }
	}
	return Best;
}

int32 AOORDirector::GetDoorPrompt() const
{
	if (!IsGameplayActive()) return 0;
	const int32 i = FindDoorInReach();
	return i == INDEX_NONE ? 0 : (FMath::IsNearlyZero(Doors[i].Target) ? 1 : 2);
}

bool AOORDirector::TryUseDoor()
{
	if (!IsGameplayActive()) return false;
	const int32 i = FindDoorInReach();
	if (i == INDEX_NONE) return false;
	FOORDoor& Door = Doors[i];
	if (!FMath::IsNearlyZero(Door.Target)) { Door.Target = 0.f; return true; }   // shut it
	// Swing away from the player: a positive yaw moves the free edge towards N (the panel's left normal).
	const FVector W = (Door.Center - Door.Hinge).GetSafeNormal2D();
	const FVector N(-W.Y, W.X, 0.f);
	const APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	const float Side = FVector::DotProduct(Pawn->GetActorLocation() - Door.Center, N) >= 0.f ? 1.f : -1.f;
	Door.Target = -Side * 100.f;
	UE_LOG(LogTemp, Display, TEXT("OORDIR door %d opening to %.0f"), i, Door.Target);
	return true;
}

void AOORDirector::Toast(const FString& Text)
{
	FOORToast T;
	T.Text = Text;
	T.Time = GetWorld()->GetRealTimeSeconds();
	Toasts.Add(T);
	if (Toasts.Num() > 4) Toasts.RemoveAt(0);
}

void AOORDirector::Say(const FString& Speaker, const FString& Text, float Duration)
{
	FOORSubtitle S;
	S.Speaker = Speaker;
	S.Text = Text;
	S.Duration = Duration;
	SubtitleQueue.Add(S);
}

// Voice clips: /Game/LastSignal/Voice/VO_<fnv1a32 of the line's UTF-8 text>, made by Tools/voice/make_voice.py.
USoundBase* AOORDirector::FindVoice(const FString& Text)
{
	uint32 H = 2166136261u;
	FTCHARToUTF8 Utf8(*Text);
	for (int32 i = 0; i < Utf8.Length(); ++i) { H ^= uint8(Utf8.Get()[i]); H *= 16777619u; }
	if (TObjectPtr<USoundBase>* Found = VoiceCache.Find(H)) return *Found;
	const FString Name = FString::Printf(TEXT("VO_%08x"), H);
	USoundBase* Sound = LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("/Game/LastSignal/Voice/%s.%s"), *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Sound) UE_LOG(LogTemp, Display, TEXT("OORDIR no voice for \"%s\" (%s)"), *Text, *Name);
	VoiceCache.Add(H, Sound);
	return Sound;
}

// KITE names the part just picked up (the one that disappeared since the last check).
void AOORDirector::SayPartFound()
{
	for (int32 i = 0; i < RadioParts.Num(); ++i)
	{
		if (IsValid(RadioParts[i]) || AnnouncedParts.Contains(i)) continue;
		AnnouncedParts.Add(i);
		const FString Name = RadioPartNames.IsValidIndex(i) ? RadioPartNames[i] : FString();
		if (Name == TEXT("Fuse")) Say(TEXT("KITE"), TEXT("That's the fuse. Still sealed. Good."), 3.f);
		else if (Name == TEXT("Power Cable")) Say(TEXT("KITE"), TEXT("Power cable. Long enough to reach the transmitter."), 3.5f);
		else if (Name == TEXT("Battery")) Say(TEXT("KITE"), TEXT("That's the battery. It still holds a charge."), 3.f);
	}
}

// KITE points the player at the nearest part still out there.
void AOORDirector::SayNextPartHint()
{
	APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	int32 Best = INDEX_NONE;
	float BestD = TNumericLimits<float>::Max();
	for (int32 i = 0; i < RadioParts.Num(); ++i)
	{
		if (!IsValid(RadioParts[i])) continue;
		const float D = Pawn ? FVector::DistSquared(Pawn->GetActorLocation(), RadioParts[i]->GetActorLocation()) : float(i);
		if (D < BestD) { BestD = D; Best = i; }
	}
	if (Best == INDEX_NONE) return;
	const FString Name = RadioPartNames.IsValidIndex(Best) ? RadioPartNames[Best] : FString();
	if (Name == TEXT("Fuse")) Say(TEXT("KITE"), TEXT("Closest signal is the fuse. It's packed in a supply crate. Follow my marker."), 4.5f);
	else if (Name == TEXT("Power Cable")) Say(TEXT("KITE"), TEXT("Next, the power cable. It's lying out in the open, near the old walls. Follow my marker."), 5.f);
	else if (Name == TEXT("Battery")) Say(TEXT("KITE"), TEXT("Last one, the battery. It's inside the old robot factory, and that place is still guarded."), 5.f);
}

void AOORDirector::SetCheckpoint()
{
	ACharacter* C = Cast<ACharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!C) return;
	if (C->GetCharacterMovement() && !C->GetCharacterMovement()->IsMovingOnGround()) return;
	CheckpointLocation = C->GetActorLocation();
	CheckpointRotation = C->GetControlRotation();
}

void AOORDirector::SetStage(int32 NewStage)
{
	UE_LOG(LogTemp, Display, TEXT("OORDIR stage %d"), NewStage);
	StoryStage = NewStage;
	StageTime = 0.f;
	switch (NewStage)
	{
	case 0:
		SetObjective(TEXT("SURVIVE THE CRASH"), TEXT("Get your bearings."));
		Say(TEXT("KITE"), TEXT("Pilot? Pilot, can you hear me? You ejected just before your jet went down."), 5.f);
		Say(TEXT("KITE"), TEXT("I'm KITE, your survival drone. I launched from your seat when you punched out."), 5.f);
		Say(TEXT("KITE"), TEXT("Your radio didn't survive the crash, and we're out of range of every tower I know. Nobody knows we're here."), 6.f);
		Say(TEXT("KITE"), TEXT("Scanning... There's an old military radio station on this island. If we repair it, we can call for help."), 6.f);
		Say(TEXT("KITE"), TEXT("It's missing three parts: a fuse, a power cable and a battery. I'll find them. You go and get them."), 5.5f);
		break;
	case 1:
		SetObjective(TEXT("RESTORE THE LAST SIGNAL"), TEXT("Find the radio parts"));
		SpawnDrone();
		Toast(TEXT("OBJECTIVE UPDATED"));
		Toast(TEXT("KITE ONLINE  \u00b7  [F] PING NEARBY HOSTILES"));
		Say(TEXT("KITE"), TEXT("I'm airborne. Follow my marker to each part, and press F if you want me to scan for hostiles."));
		SayNextPartHint();
		break;
	case 2:
		SetObjective(TEXT("RESTORE THE LAST SIGNAL"), TEXT("Take the parts to the radio and transmit (E)"));
		Say(TEXT("KITE"), TEXT("That's all three parts. Get back to the radio station and press E to repair it."));
		Toast(TEXT("ALL PARTS RECOVERED"));
		break;
	case 3:
		SetObjective(TEXT("RESCUE INBOUND"), TEXT("Signal received. Hold on."));
		Say(TEXT("KITE"), TEXT("Fuse in. Cable connected. Battery online. The transmitter is live. Call it in, pilot."), 5.f);
		Say(TEXT("PILOT"), TEXT("Mayday, mayday. This is Falcon One, down on an island with no name. Requesting rescue."), 5.f);
		Say(TEXT("RESCUE 2-1"), TEXT("Falcon One, this is Rescue 2-1. We have your signal, loud and clear. Inbound now."), 5.f);
		Say(TEXT("KITE"), TEXT("They heard us. I told you we'd make it."), 3.f);
		Say(TEXT("RESCUE 2-1"), TEXT("Falcon One, we have eyes on you. Setting down now. Get aboard."), 4.f);
		Say(TEXT("KITE"), TEXT("Go on, pilot. I'm right behind you."), 3.f);
		break;
	default:
		break;
	}
	SetCheckpoint();
}

void AOORDirector::UpdateStory(float Dt)
{
	StageTime += Dt;
	const int32 Parts = GetPartsCollected();

	if (StoryStage == 0 && ((StageTime > 6.f && !bHasSubtitle && SubtitleQueue.Num() == 0) || StageTime > 45.f)) SetStage(1);

	if (Parts != LastPartsCollected)
	{
		LastPartsCollected = Parts;
		Toast(FString::Printf(TEXT("RADIO PART RECOVERED  %d/%d"), Parts, RadioParts.Num()));
		SetCheckpoint();
		if (StoryStage < 1) SetStage(1);
		SayPartFound();
		if (Parts < RadioParts.Num()) SayNextPartHint();
	}
	if (StoryStage == 1)
	{
		ObjectiveText = FString::Printf(TEXT("Find the radio parts  (%d/%d)"), Parts, RadioParts.Num());
		if (RadioParts.Num() > 0 && Parts >= RadioParts.Num()) SetStage(2);
	}

	if (BridgeActor && StoryStage >= 1)
	{
		if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
		{
			FVector O, E;
			BridgeActor->GetActorBounds(true, O, E);
			const FVector P = Pawn->GetActorLocation();
			// The gorge current: standing in the river under the bridge hurts.
			if (PlayerHealth && !bPlayerDead && P.Z < O.Z - 900.f && FMath::Abs(P.Y - O.Y) < 900.f && FMath::Abs(P.X - O.X) < E.X + 200.f)
			{
				PlayerHealth->ApplyDamage(14.f * Dt, this);
				if (GetWorld()->GetTimeSeconds() - LastCurrentToast > 3.f)
				{
					LastCurrentToast = GetWorld()->GetTimeSeconds();
					Toast(TEXT("STRONG CURRENT  ·  GET OUT OF THE WATER"));
				}
			}
			if (!bSaidBridgeApproach && FVector::Dist2D(P, FVector(O.X - E.X, O.Y, 0.f)) < 1500.f)
			{
				bSaidBridgeApproach = true;
				Say(TEXT("KITE"), TEXT("River gorge ahead. That old bridge is the only dry way across. The current below would sweep you away."), 5.f);
			}
			if (bCrossedBridge) {}
			else if (P.X > O.X + E.X && FMath::Abs(P.Y - O.Y) < 2500.f)
			{
				bCrossedBridge = true;
				SetCheckpoint();
				Toast(TEXT("CHECKPOINT"));
				Say(TEXT("KITE"), TEXT("We're across. Keep moving, and stay low."), 3.5f);
			}
			else if (P.X > O.X + E.X + 2500.f)
			{
				bCrossedBridge = true; // found another way over: stop routing to the bridge
			}
		}
	}

	if (!bSaidFactoryIntro && StoryStage >= 1 && FactoryRadius > 0.f)
	{
		APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
		if (Pawn && FVector::Dist2D(Pawn->GetActorLocation(), FactoryCenter) < FactoryRadius * 1.35f)
		{
			bSaidFactoryIntro = true;
			SetCheckpoint();
			Say(TEXT("KITE"), TEXT("Heat signatures ahead. That's an old robot factory, half swallowed by the jungle."), 5.f);
			Say(TEXT("KITE"), TEXT("Its security robots are still running. Nobody told them the war ended. They'll shoot on sight."), 6.f);
			Say(TEXT("KITE"), TEXT("The battery is inside. Move slowly, use cover, and I'll mark targets for you."), 5.5f);
		}
	}

	// Debug: -OORPlayEnding skips the opening cutscene and plays the rescue ending straight away.
	if (FParse::Param(FCommandLine::Get(), TEXT("OORPlayEnding")) && bStarted && RescueSequence && RescueSequence->GetSequencePlayer() && !bRescuePlaying && !bVictory)
	{
		static bool bEndingRequested = false;
		if (ArrivalPlayer.IsValid() && ArrivalPlayer->IsPlaying()) ArrivalPlayer->GoToEndAndStop();
		else if (!bEndingRequested && bArrivalStarted)
		{
			bEndingRequested = true;
			UE_LOG(LogTemp, Display, TEXT("OORDIR playing the rescue ending"));
			RescueSequence->GetSequencePlayer()->Play();
		}
	}

	// Rescue cutscene started by the radio blueprint -> ending.
	if (RescueSequence && RescueSequence->GetSequencePlayer())
	{
		const bool bPlaying = RescueSequence->GetSequencePlayer()->IsPlaying();
		if (bPlaying && !bRescuePlaying)
		{
			bRescuePlaying = true;
			SetStage(3);
		}
		else if (!bPlaying && bRescuePlaying && !bVictory)
		{
			bVictory = true;
			if (UOORGameInstance* GI = Cast<UOORGameInstance>(GetGameInstance())) GI->SaveNow();
			ShowMenu(EOORMenuPage::Victory);
		}
	}
}

void AOORDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// Safety net: once playing (menu closed), the menu camera never keeps the view.
	if (bStarted && MenuCamera && !IsMenuOpen())
	{
		if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
		{
			if (PC->GetViewTarget() == MenuCamera && PC->GetPawn())
			{
				PC->SetViewTarget(PC->GetPawn());
				UE_LOG(LogTemp, Display, TEXT("OORDIR view back to the player"));
			}
		}
	}
	// The opening crash: keep the player's body out of shot until the cutscene ends.
	if (!ArrivalPlayer.IsValid())
	{
		for (TActorIterator<ALevelSequenceActor> It(GetWorld()); It; ++It)
		{
			if (It->GetSequence() && It->GetSequence()->GetName().Contains(TEXT("Arrival"))) { ArrivalPlayer = It->GetSequencePlayer(); break; }
		}
	}
	// The cutscene doesn't autoplay: it starts from its first frame once the game has begun and the
	// loading screen is gone, so none of it plays unseen behind the loading screen or the menu.
	if (bStarted && !bArrivalStarted && ArrivalPlayer.IsValid())
	{
		UOORLoadingScreen* LS = GetGameInstance() ? GetGameInstance()->GetSubsystem<UOORLoadingScreen>() : nullptr;
		// -OORRecord: the mixer renders nothing for the first seconds of a run; hold the intro until
		// game audio has been reaching the recorder without a break for a second.
		const bool bWaitForAudio = PlaytestAudioTap.IsValid() && GOORAudioFlowingFor.load() < 1.0 && GetWorld()->GetTimeSeconds() < 30.0;
		if (!(LS && LS->IsShowing()) && !bWaitForAudio)
		{
			ArrivalPlayer->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(FFrameTime(0), EUpdatePositionMethod::Jump));
			ArrivalPlayer->Play();
			bArrivalStarted = true;
			UE_LOG(LogTemp, Display, TEXT("OORDIR intro started"));
		}
	}
	// Debug: -OORIntroShots saves numbered screenshots through the opening cutscene for review.
	if (bArrivalStarted && ArrivalPlayer.IsValid() && FParse::Param(FCommandLine::Get(), TEXT("OORIntroShots")))
	{
		static double NextShot = 0.0;
		static int32 ShotIndex = 0;
		static double DoneAt = 0.0;
		const double Now = FPlatformTime::Seconds();
		if (ArrivalPlayer->IsPlaying()) DoneAt = 0.0;
		else if (DoneAt == 0.0) DoneAt = Now;
		const bool bWanted = ArrivalPlayer->IsPlaying() || Now - DoneAt < 4.0;   // and a few frames of gameplay after
		if (bWanted && Now >= NextShot)
		{
			NextShot = Now + 0.3;
			const FString Name = FString::Printf(TEXT("%s/IntroShots/intro_%02d_t%.1f.png"), *FPaths::ProjectSavedDir(), ShotIndex++, ArrivalPlayer->GetCurrentTime().AsSeconds());
			FScreenshotRequest::RequestScreenshot(Name, false, false);
		}
	}
	// Debug: -OORAutoPlay walks the whole story like a player would (after the intro): bridge, factory,
	// each radio part, the radio (presses E), the rescue and the victory screen. Each step is logged
	// as "OORPLAY" with a screenshot in Saved/AutoPlay. The player can't die while it runs.
	if (bStarted && FParse::Param(FCommandLine::Get(), TEXT("OORAutoPlay")))
	{
		static int32 Step = 0;
		static double StepStart = 0.0;
		static int32 ShotN = 0;
		static int32 PartsBefore = 0;
		static int32 PartIdx = INDEX_NONE;
		static TSet<int32> Skipped;
		const double Now = FPlatformTime::Seconds();
		ACharacter* C = Cast<ACharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
		auto Shot = [&](const TCHAR* Tag)
		{
			FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("%s/AutoPlay/%02d_%s.png"), *FPaths::ProjectSavedDir(), ShotN++, Tag), false, false);
		};
		auto Go = [&](const FVector& Where, const TCHAR* Tag, bool bToGround)
		{
			if (!C) return;
			FHitResult Hit;
			FVector Spot = Where;
			if (bToGround && GetWorld()->LineTraceSingleByChannel(Hit, Where + FVector(0, 0, 400), Where - FVector(0, 0, 3000), ECC_Visibility, FCollisionQueryParams(NAME_None, true, C)))
				Spot = Hit.ImpactPoint + FVector(0, 0, C->GetSimpleCollisionHalfHeight() + 5.f);
			C->TeleportTo(Spot, C->GetActorRotation());
			UE_LOG(LogTemp, Display, TEXT("OORPLAY step %d go %s %s"), Step, Tag, *Spot.ToCompactString());
		};
		if (PlayerHealth) { PlayerHealth->bInvulnerable = true; }
		const bool bIntroBusy = ArrivalPlayer.IsValid() && ArrivalPlayer->IsPlaying();
		const bool bQuiet = !bHasSubtitle && SubtitleQueue.Num() == 0;
		const double In = Now - StepStart;
		FVector BO = FVector::ZeroVector, BE = FVector::ZeroVector;
		if (BridgeActor) BridgeActor->GetActorBounds(true, BO, BE);
		auto Next = [&]() { ++Step; StepStart = Now; };
		if (C && !bIntroBusy && !IsMenuOpen())
		{
			switch (Step)
			{
			case 0: if (StoryStage >= 1 || In > 60.0) { UE_LOG(LogTemp, Display, TEXT("OORPLAY intro over, stage %d"), StoryStage); Shot(TEXT("start")); Next(); } break;
			case 1: if (BridgeActor) Go(FVector(BO.X - BE.X - 800.f, BO.Y, BO.Z), TEXT("bridge_west"), true); Next(); break;
			case 2: if (In > 8.0 && bQuiet) { Shot(TEXT("bridge_west")); Next(); } break;
			case 3: if (BridgeActor) Go(FVector(BO.X + BE.X + 400.f, BO.Y, BO.Z), TEXT("bridge_east"), true); Next(); break;
			case 4: if (In > 8.0 && bQuiet) { Shot(TEXT("bridge_east")); Next(); } break;
			case 5:
			{
				int32 Idx = INDEX_NONE;
				for (int32 i = 0; i < RadioParts.Num(); ++i) if (IsValid(RadioParts[i]) && !Skipped.Contains(i)) { Idx = i; break; }
				if (Idx == INDEX_NONE) { Step = 8; StepStart = Now; break; }
				PartIdx = Idx;
				PartsBefore = GetPartsCollected();
				Go(RadioParts[Idx]->GetActorLocation(), *(RadioPartNames.IsValidIndex(Idx) ? RadioPartNames[Idx] : FString(TEXT("part"))), false);
				Next();
				break;
			}
			case 6:
				if (In > 2.0) { Shot(TEXT("at_part")); Next(); }
				break;
			case 7:
				if (GetPartsCollected() > PartsBefore && In > 4.0 && bQuiet) { UE_LOG(LogTemp, Display, TEXT("OORPLAY parts %d/%d"), GetPartsCollected(), RadioParts.Num()); Step = 5; StepStart = Now; }
				else if (In >= 20.0) { UE_LOG(LogTemp, Warning, TEXT("OORPLAY ERROR part %d not collected after 20 s"), PartIdx); Shot(TEXT("part_stuck")); Skipped.Add(PartIdx); Step = 5; StepStart = Now; }
				break;
			case 8: if (In > 3.0 && bQuiet) { UE_LOG(LogTemp, Display, TEXT("OORPLAY all parts, stage %d"), StoryStage); if (RadioActor) Go(RadioActor->GetActorLocation() + FVector(150, 0, 0), TEXT("radio"), true); Next(); } break;
			case 9:
				if (In > 3.0)
				{
					Shot(TEXT("radio"));
					FSlateApplication::Get().ProcessKeyDownEvent(FKeyEvent(EKeys::E, FModifierKeysState(), 0, false, 0, 0));
					FSlateApplication::Get().ProcessKeyUpEvent(FKeyEvent(EKeys::E, FModifierKeysState(), 0, false, 0, 0));
					UE_LOG(LogTemp, Display, TEXT("OORPLAY pressed E at the radio"));
					Next();
				}
				break;
			case 10:
				if (bRescuePlaying) { UE_LOG(LogTemp, Display, TEXT("OORPLAY rescue playing")); Next(); }
				else if (In > 25.0) { UE_LOG(LogTemp, Warning, TEXT("OORPLAY ERROR radio did not start the rescue")); Shot(TEXT("radio_stuck")); Step = 12; }
				break;
			default: break;
			}
		}
		if (Step == 11 && bVictory) { UE_LOG(LogTemp, Display, TEXT("OORPLAY VICTORY after %.0f s of play"), PlayTime); Shot(TEXT("victory")); Step = 12; }
		if (Step == 11 && Now - StepStart > 4.0 && !bVictory && FMath::Fmod(Now - StepStart, 6.0) < 0.05) Shot(TEXT("rescue"));
	}
	// Debug: -OORRescueShots saves numbered screenshots through the rescue ending for review.
	if (RescueSequence && RescueSequence->GetSequencePlayer() && RescueSequence->GetSequencePlayer()->IsPlaying()
		&& FParse::Param(FCommandLine::Get(), TEXT("OORRescueShots")))
	{
		static double NextRescueShot = 0.0;
		static int32 RescueShotIndex = 0;
		const double Now = FPlatformTime::Seconds();
		if (Now >= NextRescueShot)
		{
			NextRescueShot = Now + 0.4;
			const FString Name = FString::Printf(TEXT("%s/RescueShots/rescue_%03d_t%.1f.png"), *FPaths::ProjectSavedDir(), RescueShotIndex++,
				RescueSequence->GetSequencePlayer()->GetCurrentTime().AsSeconds());
			FScreenshotRequest::RequestScreenshot(Name, false, false);
		}
	}
	// Frame-rate report for the opening cutscene (log only).
	if (bArrivalStarted && ArrivalPlayer.IsValid())
	{
		if (ArrivalPlayer->IsPlaying())
		{
			++IntroFrames; IntroSeconds += FApp::GetDeltaTime(); IntroWorst = FMath::Max(IntroWorst, (float)FApp::GetDeltaTime());
			IntroGameMs += FPlatformTime::ToMilliseconds(GGameThreadTime);
			IntroRenderMs += FPlatformTime::ToMilliseconds(GRenderThreadTime);
			IntroGpuMs += FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles());
		}
		else if (IntroFrames > 0)
		{
			UE_LOG(LogTemp, Display, TEXT("OORDIR intro perf: %d frames in %.1f s = %.1f fps avg, worst frame %.0f ms | game %.1f ms, render %.1f ms, gpu %.1f ms"),
				IntroFrames, IntroSeconds, IntroFrames / FMath::Max(IntroSeconds, 0.01f), IntroWorst * 1000.f,
				IntroGameMs / IntroFrames, IntroRenderMs / IntroFrames, IntroGpuMs / IntroFrames);
			IntroFrames = 0;
		}
	}
	// Doors: find them once, swing them towards their target angle, and prompt when one is in reach.
	if (!bDoorsFound)
	{
		bDoorsFound = true;
		for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
		{
			UStaticMeshComponent* C = It->GetStaticMeshComponent();
			if (!C || !C->GetStaticMesh() || !C->GetStaticMesh()->GetName().Contains(TEXT("DoorExit")) || C->GetStaticMesh()->GetName().Contains(TEXT("Frame"))) continue;
			C->SetMobility(EComponentMobility::Movable);
			FOORDoor Door;
			Door.Actor = *It;
			Door.Closed = It->GetActorRotation();
			Door.Hinge = It->GetActorLocation();
			Door.Center = It->GetComponentsBoundingBox().GetCenter();
			Doors.Add(Door);
			UE_LOG(LogTemp, Display, TEXT("OORDIR door %d %s hinge %s centre %s level %s"), Doors.Num() - 1, *It->GetName(), *Door.Hinge.ToString(), *Door.Center.ToString(), *It->GetLevel()->GetOuter()->GetName());
		}
		UE_LOG(LogTemp, Display, TEXT("OORDIR doors: %d"), Doors.Num());
	}
	for (FOORDoor& Door : Doors)
	{
		if (!Door.Actor.IsValid() || FMath::IsNearlyEqual(Door.Angle, Door.Target)) continue;
		Door.Angle = FMath::FInterpConstantTo(Door.Angle, Door.Target, DeltaSeconds, 180.f);
		Door.Actor->SetActorRotation(Door.Closed + FRotator(0.f, Door.Angle, 0.f));
	}
	// Debug: -OORDoorTest stands the player at the battery building's exit door after the intro, uses it,
	// and saves a screenshot before and after (Saved/DoorTest_*.png).
	if (FParse::Param(FCommandLine::Get(), TEXT("OORDoorTest")) && StoryStage >= 0 && Doors.Num() > 0)
	{
		static double T0 = 0.0;
		static int32 Step = 0;
		const double Now = FPlatformTime::Seconds();
		APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
		const FOORDoor* Door = Doors.FindByPredicate([](const FOORDoor& D) { return D.Actor.IsValid() && D.Hinge.X > 13000.f; });
		if (Pawn && Door)
		{
			const FVector W = (Door->Center - Door->Hinge).GetSafeNormal2D();
			const FVector N(-W.Y, W.X, 0.f);
			// Stand 2.5 m out on the dock side (the side away from the building's inside, +Y of the north wall).
			const FVector Out = N.Y > 0.f ? N : -N;
			const FVector Stand = Door->Center + Out * 150.f;
			auto Log = [&](const TCHAR* What) { UE_LOG(LogTemp, Display, TEXT("OORDIR door test %s: angle %.0f target %.0f rot %s pawn %s prompt %d"), What, Door->Angle, Door->Target, *Door->Actor->GetActorRotation().ToString(), *Pawn->GetActorLocation().ToString(), GetDoorPrompt()); };
			if (Step == 0) { Pawn->TeleportTo(FVector(Stand.X, Stand.Y, Door->Center.Z), (-Out).Rotation()); if (AController* C = Pawn->GetController()) C->SetControlRotation((-Out).Rotation()); T0 = Now; Step = 1; }
			else if (Step == 1 && Now - T0 > 8.0) { Log(TEXT("before")); FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("DoorTest_closed.png"), false, false); Step = 2; }
			else if (Step == 2 && Now - T0 > 9.0) { UE_LOG(LogTemp, Display, TEXT("OORDIR door test use=%d"), TryUseDoor() ? 1 : 0); Step = 3; }
			else if (Step == 3 && Now - T0 > 12.0 && (FMath::IsNearlyEqual(Door->Angle, Door->Target, 1.f) || Now - T0 > 40.0)) { Log(TEXT("after")); FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("DoorTest_open.png"), false, false); Step = 4; }
		}
	}
	// Pacing: the flight in runs fast, the crash and blast (from 8.7 s) at normal speed so they read.
	if (bArrivalStarted && ArrivalPlayer.IsValid() && ArrivalPlayer->IsPlaying())
	{
		const float Rate = ArrivalPlayer->GetCurrentTime().AsSeconds() < IntroBlastTime ? IntroFlightRate : 1.f;
		if (!FMath::IsNearlyEqual(ArrivalPlayer->GetPlayRate(), Rate)) ArrivalPlayer->SetPlayRate(Rate);
	}
	if (bStarted)
	{
		if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
		{
			const bool bIntro = ArrivalPlayer.IsValid() && (!bArrivalStarted || ArrivalPlayer->IsPlaying());
			if (bIntro != bPawnHiddenForIntro)
			{
				Pawn->SetActorHiddenInGame(bIntro);
				bPawnHiddenForIntro = bIntro;
				// The intro is a 20 km view over the whole forest and is GPU-bound: render it at lower
				// view-distance / foliage / shadow quality (not GI or
				// reflections: below 2 that switches Lumen off, recompiles shaders and flashes magenta), and give the player's settings back after.
				if (bIntro)
				{
					SavedQuality = Scalability::GetQualityLevels();
					Scalability::FQualityLevels Q = SavedQuality;
					Q.ViewDistanceQuality = FMath::Min(Q.ViewDistanceQuality, 1);
					Q.FoliageQuality = FMath::Min(Q.FoliageQuality, 1);
					Q.ShadowQuality = FMath::Min(Q.ShadowQuality, 1);
					Scalability::SetQualityLevels(Q);
					bIntroQualityLowered = true;
				}
				else if (bIntroQualityLowered)
				{
					Scalability::SetQualityLevels(SavedQuality);
					bIntroQualityLowered = false;
				}
				// No HUD over the cutscene.
				if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
				{
					if (AHUD* H = PC->GetHUD()) H->bShowHUD = !bIntro;
				}
				if (!bIntro && StoryStage < 0) SetStage(0);
				if (!bIntro)
				{
					// Hand the controls back: the cutscene player can leave look/move input switched off
					// (mouse and trackpad dead) when it finishes rather than stops.
					if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
					{
						PC->ResetIgnoreLookInput();
						PC->ResetIgnoreMoveInput();
						if (!IsMenuOpen())
						{
							PC->SetInputMode(FInputModeGameOnly());
							PC->SetShowMouseCursor(false);
						}
					}
					Pawn->EnableInput(nullptr);
				}
				if (!bIntro)
				{
					// Actors that only belong in the cutscene (the jet) go away when it ends, whatever
					// state the sequence leaves them in.
					for (TActorIterator<AActor> It(GetWorld()); It; ++It)
					{
						if (It->ActorHasTag(TEXT("OOR_IntroOnly")))
						{
							It->SetActorHiddenInGame(true);
							It->SetActorEnableCollision(false);
						}
					}
				}
				UE_LOG(LogTemp, Display, TEXT("OORDIR intro %s"), bIntro ? TEXT("playing, player hidden") : TEXT("done, player shown"));
			}
		}
	}
	if (!bPlayerReady) TrySetupPlayer();
	// Debug: -OORPlaytest plays the game like a person (see OORPlaytestBot.cpp); it also answers the death menu.
	static const bool bPlaytest = FParse::Param(FCommandLine::Get(), TEXT("OORPlaytest"));
	if (bPlaytest && bStarted) TickPlaytest(DeltaSeconds);
	if (UGameplayStatics::IsGamePaused(this)) return;

	if (bStarted && !bVictory)
	{
		PlayTime += DeltaSeconds;
		UpdateStory(DeltaSeconds);
	}

	// Subtitles
	if (bHasSubtitle)
	{
		SubtitleTime += DeltaSeconds;
		if (SubtitleTime > CurrentSubtitle.Duration) bHasSubtitle = false;
	}
	if (!bHasSubtitle && SubtitleQueue.Num() > 0)
	{
		CurrentSubtitle = SubtitleQueue[0];
		SubtitleQueue.RemoveAt(0);
		SubtitleTime = 0.f;
		bHasSubtitle = true;
		// Voiced line: play its clip and keep the subtitle up for as long as it speaks.
		if (USoundBase* Voice = FindVoice(CurrentSubtitle.Text))
		{
			if (VoiceComponent) VoiceComponent->Stop();
			VoiceComponent = UGameplayStatics::SpawnSound2D(this, Voice, 1.f, 1.f, 0.f, nullptr, false, false);
			CurrentSubtitle.Duration = FMath::Max(Voice->GetDuration() + 0.4f, 1.5f);
		}
	}

	// Never let the player fall forever under the island.
	if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		if (Pawn->GetActorLocation().Z < -20000.f && PlayerHealth && !PlayerHealth->bDead) PlayerHealth->ApplyDamage(10000.f, nullptr);
	}
}

