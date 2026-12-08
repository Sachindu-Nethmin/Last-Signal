#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "OORPlayerCombatComponent.generated.h"

class UInputAction;
class USkeletalMesh;
class UAnimSequenceBase;
class UInputMappingContext;
class UStaticMeshComponent;
class USkeletalMeshComponent;
class UPoseableMeshComponent;
class UCameraComponent;
class USoundBase;
class UNiagaraSystem;
struct FInputActionValue;

/**
 * Added to the first-person character at runtime by AOORDirector.
 * Owns the M84 pistol view model, hitscan shooting, ammo, reload, aim,
 * and the mouse-look / pause input (so menu settings apply to look speed).
 */
UCLASS(ClassGroup = (OutOfRange), meta = (BlueprintSpawnableComponent))
class OUT_OF_RANGE_API UOORPlayerCombatComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UOORPlayerCombatComponent();

	// Weapon stats
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 MagazineSize = 12;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 AmmoInMag = 12;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 ReserveAmmo = 48;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Damage = 34.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float HeadshotMultiplier = 2.2f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float FireInterval = 0.19f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float ReloadTime = 1.45f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Range = 9000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float HipSpreadDeg = 1.1f;

	// View model
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TSoftObjectPtr<UObject> PistolMeshAsset;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FVector ViewOffset = FVector(38.f, 14.f, -16.f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FRotator ViewRotation = FRotator(0.f, -90.f, 0.f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FVector ViewScale = FVector(1.f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FVector MuzzleOffset = FVector(18.f, 0.f, 4.f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FVector AimOffset = FVector(30.f, 0.f, -9.5f);
	/** First-person arms that hold the pistol (mannequin body with head and legs hidden). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TSoftObjectPtr<USkeletalMesh> ArmsMeshAsset = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple")));
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TSoftObjectPtr<UAnimSequenceBase> ArmsIdleAnim = TSoftObjectPtr<UAnimSequenceBase>(FSoftObjectPath(TEXT("/Game/Characters/Mannequins/Anims/Pistol/MF_Pistol_Idle_ADS.MF_Pistol_Idle_ADS")));
	/** The player's MetaHuman body; follows the arms rig so the pilot's own hands hold the pistol. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TSoftObjectPtr<USkeletalMesh> BodyMeshAsset = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(TEXT("/Game/MetaHumans/pilot/Body/SKM_pilot_BodyMesh.SKM_pilot_BodyMesh")));
	/** Where the right hand grips the pistol, in the pistol mesh's own space. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FVector GripOffset = FVector(0.f, -2.5f, -6.5f);
	/** Camera position relative to the rig's head bone, in camera space (eyes are in front of the head bone). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FVector EyeFromHead = FVector(-2.f, -3.f, 1.f);
	/** Muzzle tip in the pistol mesh's own space (barrel runs along +Y). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FVector MuzzleInGun = FVector(0.f, 13.5f, 1.5f);
	/** Support (left) hand nudge from the animation's pose, in camera space (X forward, Y right, Z up), so it wraps the M84 grip. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FVector SupportOffsetCam = FVector(1.f, 5.f, 2.f);
	/** Support hand extra rotation, in camera space. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FRotator SupportRotCam = FRotator::ZeroRotator;
	/** Off: keep the animation's left hand. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bSupportHandIK = true;

	// FX
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TSoftObjectPtr<USoundBase> FireSound;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TSoftObjectPtr<USoundBase> DryFireSound;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TSoftObjectPtr<USoundBase> ReloadSound;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TSoftObjectPtr<UNiagaraSystem> MuzzleFlash;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TSoftObjectPtr<UNiagaraSystem> ImpactFX;

	// State the HUD reads
	UPROPERTY(BlueprintReadOnly) bool bReloading = false;
	UPROPERTY(BlueprintReadOnly) bool bAiming = false;
	UPROPERTY(BlueprintReadOnly) float LastHitMarkerTime = -10.f;
	UPROPERTY(BlueprintReadOnly) bool bLastHitWasKill = false;
	UPROPERTY(BlueprintReadOnly) float CrosshairBloom = 0.f;
	UPROPERTY(BlueprintReadOnly) int32 ShotsFired = 0;
	UPROPERTY(BlueprintReadOnly) int32 ShotsHit = 0;
	UPROPERTY(BlueprintReadOnly) int32 Kills = 0;
	UPROPERTY(BlueprintReadWrite) bool bWeaponEnabled = true;

	UFUNCTION(BlueprintCallable) void AddAmmo(int32 Amount) { ReserveAmmo += Amount; }
	UFUNCTION(BlueprintCallable) void SetupInput();
	/** For the -OORPlaytest bot: pull the trigger / reload exactly as the input would. */
	void BotFire() { Fire(); }
	void BotReload() { StartReload(); }
	void BotSetAiming(bool b) { bAiming = b; }

	/** Called by the director so the shot can also be heard by robots. */
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnShot, const FVector&);
	FOnShot OnShotFired;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	void Fire();
	void StartReload();
	void FinishReload();
	void OnFirePressed(const FInputActionValue& V);
	void OnFireReleased(const FInputActionValue& V);
	void OnReload(const FInputActionValue& V);
	void OnAimStart(const FInputActionValue& V);
	void OnAimStop(const FInputActionValue& V);
	void OnLook(const FInputActionValue& V);
	void OnPause(const FInputActionValue& V);
	void OnPing(const FInputActionValue& V);
	void OnUse(const FInputActionValue& V);
	void BuildViewModel();
	UCameraComponent* FindCamera() const;
	FVector GetMuzzleWorld() const;

	UPROPERTY() TObjectPtr<UInputMappingContext> Context;
	UPROPERTY() TObjectPtr<UInputAction> IA_Fire;
	UPROPERTY() TObjectPtr<UInputAction> IA_Reload;
	UPROPERTY() TObjectPtr<UInputAction> IA_Aim;
	UPROPERTY() TObjectPtr<UInputAction> IA_Look;
	UPROPERTY() TObjectPtr<UInputAction> IA_Pause;

	UPROPERTY() TObjectPtr<USceneComponent> ViewRoot;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> PistolStatic;
	UPROPERTY() TObjectPtr<USkeletalMeshComponent> PistolSkeletal;
	UPROPERTY() TObjectPtr<USkeletalMeshComponent> Arms;
	UPROPERTY() TObjectPtr<USkeletalMeshComponent> Body;
	/** Copy of the rig's pose with the left arm bent onto the gun; the body follows this. */
	UPROPERTY() TObjectPtr<UPoseableMeshComponent> Pose;
	/** The pilot's outfit on the view rig's torso. */
	UPROPERTY() TObjectPtr<USkeletalMeshComponent> ViewOutfit;
	bool bSupportTargetSet = false;
	FTransform SupportAnimRel;
	void UpdateSupportHand();
	void HideOwnerMeshes();
	int32 ArmsSolveFrames = 0;
	bool bGunInHand = false;
	void SolveArms();
	UPROPERTY() TObjectPtr<UCameraComponent> Camera;

	float LastFireTime = -10.f;
	float RecoilKick = 0.f;
	float AimAlpha = 0.f;
	float DefaultFOV = 90.f;
	bool bInputBound = false;
	FTimerHandle ReloadTimer;
};
