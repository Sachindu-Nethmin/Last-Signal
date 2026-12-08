#pragma once

#include "CoreMinimal.h"
#include "Scalability.h"
#include "GameFramework/Actor.h"
#include "OORTypes.h"
#include "OORDirector.generated.h"

class AOORRobot;
class UOORMenuWidget;
class UOORHealthComponent;
class UOORPlayerCombatComponent;
class ALevelSequenceActor;
class ACameraActor;
class USoundBase;
class UNiagaraSystem;
class UFont;

USTRUCT()
struct FOORSubtitle
{
	GENERATED_BODY()
	UPROPERTY() FString Speaker;
	UPROPERTY() FString Text;
	UPROPERTY() float Duration = 4.f;
};

USTRUCT()
struct FOORToast
{
	GENERATED_BODY()
	UPROPERTY() FString Text;
	UPROPERTY() float Time = 0.f;
};

/**
 * One per level. Runs the story of "Out of Range": menus, difficulty, objectives,
 * the companion drone's lines, checkpoints, death/retry and the ending.
 */
UCLASS()
class OUT_OF_RANGE_API AOORDirector : public AActor
{
	GENERATED_BODY()
public:
	AOORDirector();

	static AOORDirector* Get(const UObject* WorldContext);

	// ---- Level wiring (set in the editor) ----
	/** The three radio part pickups, in the order Fuse, Cable, Battery. */
	UPROPERTY(EditAnywhere, Category = "Story") TArray<TObjectPtr<AActor>> RadioParts;
	UPROPERTY(EditAnywhere, Category = "Story") TArray<FString> RadioPartNames;
	UPROPERTY(EditAnywhere, Category = "Story") TObjectPtr<AActor> RadioActor;
	UPROPERTY(EditAnywhere, Category = "Story") TObjectPtr<ALevelSequenceActor> RescueSequence;
	UPROPERTY(EditAnywhere, Category = "Story") TObjectPtr<ACameraActor> MenuCamera;
	/** Opening cutscene: speed of the flight in, and the sequence time where it drops to normal speed for the crash. */
	UPROPERTY(EditAnywhere, Category = "Story") float IntroFlightRate = 2.4f;
	UPROPERTY(EditAnywhere, Category = "Story") float IntroBlastTime = 8.7f;
	UPROPERTY(EditAnywhere, Category = "Story") FVector FactoryCenter = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, Category = "Story") float FactoryRadius = 6000.f;

	UPROPERTY(EditAnywhere, Category = "Player") TSoftObjectPtr<UObject> PistolMesh;
	UPROPERTY(EditAnywhere, Category = "Player") FVector PistolViewOffset = FVector(38.f, 14.f, -16.f);
	UPROPERTY(EditAnywhere, Category = "Player") FRotator PistolViewRotation = FRotator(0.f, -90.f, 0.f);
	UPROPERTY(EditAnywhere, Category = "Player") FVector PistolViewScale = FVector(1.f);
	UPROPERTY(EditAnywhere, Category = "Player") FVector PistolMuzzleOffset = FVector(18.f, 0.f, 4.f);
	UPROPERTY(EditAnywhere, Category = "Player") FVector PistolAimOffset = FVector(30.f, 0.f, -9.5f);
	UPROPERTY(EditAnywhere, Category = "Player") TSoftObjectPtr<USoundBase> PistolFireSound = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/LastSignal/Audio/FirstPersonTemplateWeaponFire02.FirstPersonTemplateWeaponFire02")));
	UPROPERTY(EditAnywhere, Category = "Player") TSoftObjectPtr<USoundBase> PistolReloadSound;
	UPROPERTY(EditAnywhere, Category = "Player") TSoftObjectPtr<UNiagaraSystem> PistolMuzzleFlash;
	UPROPERTY(EditAnywhere, Category = "Player") TSoftObjectPtr<UNiagaraSystem> ImpactFX;

	/** Official GAMORA Bridge spanning the river gorge on the route from the crash site. */
	UPROPERTY(EditAnywhere, Category = "Story") TObjectPtr<AActor> BridgeActor;

	UPROPERTY(EditAnywhere, Category = "Drone") TSoftClassPtr<AActor> DroneClass;
	UPROPERTY(EditAnywhere, Category = "Drone") FVector DroneSpawnOffset = FVector(-150.f, 120.f, 160.f);

	UPROPERTY(EditAnywhere, Category = "UI") TSoftObjectPtr<UObject> FontRegular;
	UPROPERTY(EditAnywhere, Category = "UI") TSoftObjectPtr<UObject> FontBold;
	UPROPERTY(EditAnywhere, Category = "UI") TSoftObjectPtr<USoundBase> UIClickSound;
	UPROPERTY(EditAnywhere, Category = "UI") TSoftObjectPtr<USoundBase> MenuMusic;

	// ---- State the HUD and menus read ----
	UPROPERTY(BlueprintReadOnly) int32 StoryStage = 0;
	UPROPERTY(BlueprintReadOnly) FString ObjectiveTitle;
	UPROPERTY(BlueprintReadOnly) FString ObjectiveText;
	UPROPERTY(BlueprintReadOnly) bool bStarted = false;
	UPROPERTY(BlueprintReadOnly) bool bVictory = false;
	UPROPERTY(BlueprintReadOnly) bool bPlayerDead = false;
	UPROPERTY(BlueprintReadOnly) float PlayTime = 0.f;
	UPROPERTY(BlueprintReadOnly) int32 Deaths = 0;
	UPROPERTY(BlueprintReadOnly) int32 RobotsKilled = 0;
	UPROPERTY(BlueprintReadOnly) float LastHurtTime = -10.f;
	UPROPERTY(BlueprintReadOnly) FVector LastHurtFrom = FVector::ZeroVector;
	UPROPERTY() TArray<FOORToast> Toasts;
	UPROPERTY() TArray<FOORSubtitle> SubtitleQueue;
	UPROPERTY() FOORSubtitle CurrentSubtitle;
	float SubtitleTime = 0.f;
	bool bHasSubtitle = false;

	// ---- API ----
	void TogglePause();
	void ShowMenu(EOORMenuPage Page);
	void HideMenu();
	void StartNewGame(EOORDifficulty Difficulty);
	void ContinueGame();
	void RetryFromCheckpoint();
	void ReturnToMainMenu();
	void QuitGame();
	void PlayClick();

	void ReportNoise(const FVector& Location, float Radius);
	void NotifyRobotEngaged(AOORRobot* Robot);
	void NotifyRobotKilled(AOORRobot* Robot);
	void NotifyPlayerHitFrom(const FVector& From);
	void Toast(const FString& Text);
	/** E / F at a door: swing the nearest door (within reach) open or shut. False if no door is in reach. */
	bool TryUseDoor();
	/** For the HUD prompt: 0 = no door in reach, 1 = a shut door (E to open), 2 = an open door (E to close). */
	int32 GetDoorPrompt() const;
	void Say(const FString& Speaker, const FString& Text, float Duration = 4.5f);

	bool IsGameplayActive() const;
	bool IsPlayerTargetable() const;
	bool HasMarker(FVector& OutLocation, FString& OutLabel) const;
	int32 GetPartsCollected() const;
	void SayPartFound();
	void SayNextPartHint();
	void TickPlaytest(float Dt);
	void StartPlaytestAudio();                 // -OORRecord: stream the game mix to Saved/Capture.nosync/audio.pcm
	void SavePlaytestAudio(const TCHAR* Why);   // close it
	TSharedPtr<class ISubmixBufferListener, ESPMode::ThreadSafe> PlaytestAudioTap;
	TSet<int32> AnnouncedParts;
	USoundBase* FindVoice(const FString& Text);
	UPROPERTY() TMap<uint32, TObjectPtr<USoundBase>> VoiceCache;
	UPROPERTY() TObjectPtr<class UAudioComponent> VoiceComponent;
	int32 GetHostilesNearFactory() const;
	bool IsPlayerInFactory() const;
	bool IsMenuOpen() const;
	EOORMenuPage GetMenuPage() const;
	EOORDifficulty GetDifficulty() const;
	UFont* GetHudFont(bool bBold);

	UOORHealthComponent* GetPlayerHealth() const;
	UOORPlayerCombatComponent* GetPlayerCombat() const;

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	/** Opening crash cutscene player, found on first use. The pawn stays hidden while it runs. */
	TWeakObjectPtr<class ULevelSequencePlayer> ArrivalPlayer;
	bool bPawnHiddenForIntro = false;
	bool bArrivalStarted = false;
	bool bIntroQualityLowered = false;
	// Openable doors: the factory's exit doors (SM_DoorExit_*), turned movable and swung on their hinge pivot.
	struct FOORDoor { TWeakObjectPtr<AActor> Actor; FRotator Closed; FVector Hinge; FVector Center; float Angle = 0.f; float Target = 0.f; };
	TArray<FOORDoor> Doors;
	bool bDoorsFound = false;
	int32 FindDoorInReach() const;
	Scalability::FQualityLevels SavedQuality;
	int32 IntroFrames = 0;
	float IntroSeconds = 0.f;
	float IntroWorst = 0.f;
	float IntroGameMs = 0.f, IntroRenderMs = 0.f, IntroGpuMs = 0.f;

	void TrySetupPlayer();
	/** Debug captures: -OORSeqShot=<sec> holds the arrival cutscene at that time; -OORTopShot frames the map from above. Both hide all UI. */
	void DebugCapture();
	void BeginGameplay();
	void ApplyDifficultyToWorld();
	void UpdateStory(float Dt);
	void SetObjective(const FString& Title, const FString& Text);
	void SetCheckpoint();
	void SpawnDrone();
public:
	class AOORCompanionDrone* GetDrone() const { return Drone; }
private:
	void SetStage(int32 NewStage);
	UFUNCTION() void HandlePlayerDeath(AActor* Killer);
	UFUNCTION() void HandlePlayerDamaged(float Damage, AActor* DamageCauser);

	UPROPERTY() TObjectPtr<UOORMenuWidget> Menu;
	UPROPERTY() TObjectPtr<UOORHealthComponent> PlayerHealth;
	UPROPERTY() TObjectPtr<UOORPlayerCombatComponent> PlayerCombat;
	UPROPERTY() TObjectPtr<class AOORCompanionDrone> Drone;
	UPROPERTY() TObjectPtr<UFont> RuntimeFontRegular;
	UPROPERTY() TObjectPtr<UFont> RuntimeFontBold;
	UPROPERTY() TObjectPtr<UAudioComponent> MusicComp;

	FVector CheckpointLocation = FVector::ZeroVector;
	FRotator CheckpointRotation = FRotator::ZeroRotator;
	int32 LastPartsCollected = 0;
	int32 FactoryRobotsTotal = 0;
	bool bSaidFactoryIntro = false;
	bool bSaidBridgeApproach = false;
	bool bCrossedBridge = false;
	float LastCurrentToast = -100.f;
	bool bSaidEngaged = false;
	bool bSaidLowHealth = false;
	bool bSaidAreaClear = false;
	bool bRescuePlaying = false;
	bool bPlayerReady = false;
	float StageTime = 0.f;
};
