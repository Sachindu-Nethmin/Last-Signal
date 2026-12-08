#include "OORPlayerCombatComponent.h"
#include "OORCompanionDrone.h"
#include "OORDirector.h"
#include "OORRobot.h"
#include "OORTracer.h"
#include "OORGameInstance.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "TwoBoneIK.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/AnimSequenceBase.h"
#include "Engine/World.h"
#include "TimerManager.h"

UOORPlayerCombatComponent::UOORPlayerCombatComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bTickEvenWhenPaused = false;
}

void UOORPlayerCombatComponent::BeginPlay()
{
	Super::BeginPlay();
	Camera = FindCamera();
	if (Camera) DefaultFOV = Camera->FieldOfView;
	BuildViewModel();
	SetupInput();
}

void UOORPlayerCombatComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (APawn* Pawn = Cast<APawn>(GetOwner()))
	{
		if (APlayerController* PC = Cast<APlayerController>(Pawn->GetController()))
		{
			if (ULocalPlayer* LP = PC->GetLocalPlayer())
			{
				if (UEnhancedInputLocalPlayerSubsystem* Sub = LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
				{
					if (Context) Sub->RemoveMappingContext(Context);
				}
			}
		}
	}
	Super::EndPlay(Reason);
}

UCameraComponent* UOORPlayerCombatComponent::FindCamera() const
{
	return GetOwner() ? GetOwner()->FindComponentByClass<UCameraComponent>() : nullptr;
}

void UOORPlayerCombatComponent::BuildViewModel()
{
	if (!Camera || ViewRoot) return;
	ViewRoot = NewObject<USceneComponent>(GetOwner(), TEXT("OOR_ViewModelRoot"));
	ViewRoot->SetupAttachment(Camera);
	ViewRoot->RegisterComponent();
	ViewRoot->SetRelativeLocation(ViewOffset);

	UObject* Asset = PistolMeshAsset.LoadSynchronous();
	if (UStaticMesh* SM = Cast<UStaticMesh>(Asset))
	{
		PistolStatic = NewObject<UStaticMeshComponent>(GetOwner(), TEXT("OOR_Pistol"));
		PistolStatic->SetStaticMesh(SM);
		PistolStatic->SetupAttachment(ViewRoot);
		PistolStatic->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		PistolStatic->SetCastShadow(false);
		PistolStatic->SetOnlyOwnerSee(true);
		PistolStatic->RegisterComponent();
		PistolStatic->SetRelativeRotation(ViewRotation);
		PistolStatic->SetRelativeScale3D(ViewScale);
	}
	else if (USkeletalMesh* SK = Cast<USkeletalMesh>(Asset))
	{
		PistolSkeletal = NewObject<USkeletalMeshComponent>(GetOwner(), TEXT("OOR_Pistol"));
		PistolSkeletal->SetSkeletalMesh(SK);
		PistolSkeletal->SetupAttachment(ViewRoot);
		PistolSkeletal->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		PistolSkeletal->SetCastShadow(false);
		PistolSkeletal->SetOnlyOwnerSee(true);
		PistolSkeletal->RegisterComponent();
		PistolSkeletal->SetRelativeRotation(ViewRotation);
		PistolSkeletal->SetRelativeScale3D(ViewScale);
	}

	if (USkeletalMesh* AM = ArmsMeshAsset.LoadSynchronous())
	{
		Arms = NewObject<USkeletalMeshComponent>(GetOwner(), TEXT("OOR_Arms"));
		Arms->SetSkeletalMesh(AM);
		Arms->SetupAttachment(ViewRoot);
		Arms->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Arms->SetCastShadow(false);
		Arms->SetOnlyOwnerSee(true);
		Arms->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		Arms->RegisterComponent();
		// Mannequin faces +Y; turn it to face along the camera.
		Arms->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
		if (UAnimSequenceBase* Anim = ArmsIdleAnim.LoadSynchronous()) Arms->PlayAnimation(Anim, true);
		for (const TCHAR* Bone : {TEXT("neck_01"), TEXT("thigh_l"), TEXT("thigh_r")})
		{
			if (Arms->GetBoneIndex(Bone) != INDEX_NONE) Arms->HideBoneByName(Bone, PBO_None);
		}
		Arms->SetVisibility(false);
		ArmsSolveFrames = 3;

		// Poseable copy of the rig: the left arm gets IK'd onto the gun here before the body reads it.
		Pose = NewObject<UPoseableMeshComponent>(GetOwner(), TEXT("OOR_Pose"));
		Pose->SetSkinnedAssetAndUpdate(AM);
		Pose->SetupAttachment(Arms);
		Pose->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Pose->SetCastShadow(false);
		Pose->SetOnlyOwnerSee(true);
		Pose->RegisterComponent();
		Pose->SetRenderInMainPass(false);
		Pose->SetRenderInDepthPass(false);
		PrimaryComponentTick.AddPrerequisite(Arms, Arms->PrimaryComponentTick);

		// the pilot's body copies the rig's pose bone-for-bone, so her hands are the ones on the gun.
		if (USkeletalMesh* BM = BodyMeshAsset.LoadSynchronous())
		{
			Body = NewObject<USkeletalMeshComponent>(GetOwner(), TEXT("OOR_Body"));
			Body->SetSkeletalMesh(BM);
			Body->SetupAttachment(Arms);
			Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Body->SetCastShadow(false);
			Body->SetOnlyOwnerSee(true);
			Body->RegisterComponent();
			Body->SetLeaderPoseComponent(Pose ? static_cast<USkinnedMeshComponent*>(Pose) : static_cast<USkinnedMeshComponent*>(Arms), true);
			for (const TCHAR* Bone : {TEXT("neck_01"), TEXT("thigh_l"), TEXT("thigh_r")})
			{
				if (Body->GetBoneIndex(Bone) != INDEX_NONE) Body->HideBoneByName(Bone, PBO_None);
			}
			Body->SetVisibility(false);
		}
	}
}

void UOORPlayerCombatComponent::SolveArms()
{
	USceneComponent* Gun = PistolSkeletal ? static_cast<USceneComponent*>(PistolSkeletal) : static_cast<USceneComponent*>(PistolStatic);
	if (!Arms || !Gun || !ViewRoot) return;
	const FName Socket = Arms->DoesSocketExist(TEXT("HandGrip_R")) ? FName(TEXT("HandGrip_R")) : FName(TEXT("hand_r"));
	if (!Camera) return;

	// The view-model root sits at the rest pose the tick will use with arms (no hip offset).
	bGunInHand = true;
	ViewRoot->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);

	// 1) Eyes at the camera: put the rig's head bone just behind the camera, like the template's
	//    first-person body. The first-person pistol animation then places the hands on screen.
	const FTransform CamT = Camera->GetComponentTransform();
	const FVector Eye = CamT.TransformPosition(EyeFromHead);
	const FVector Delta = ViewRoot->GetComponentTransform().InverseTransformVector(Eye - Arms->GetSocketLocation(TEXT("head")));
	Arms->SetRelativeLocation(Arms->GetRelativeLocation() + Delta);
	Arms->UpdateComponentToWorld();
	if (Body) Body->UpdateComponentToWorld();

	// 2) Pistol into the right palm, barrel along the aim, then parented to the hand so it moves with it.
	const FTransform Palm = Arms->GetSocketTransform(Socket);
	const FQuat GunRot = CamT.GetRotation() * ViewRotation.Quaternion();
	const FVector GunLoc = Palm.GetLocation() - GunRot.RotateVector(GripOffset * ViewScale);
	Gun->SetWorldLocationAndRotation(GunLoc, GunRot);
	Gun->AttachToComponent(Arms, FAttachmentTransformRules::KeepWorldTransform, Socket);
	bGunInHand = true;
	UE_LOG(LogTemp, Display, TEXT("OORDIR arms solved socket=%s offset=%s body=%s"), *Socket.ToString(), *Arms->GetRelativeLocation().ToString(), Body ? *Body->GetSkeletalMeshAsset()->GetName() : TEXT("none"));
	HideOwnerMeshes();
	if (Body)
	{
		// The mannequin rig only drives the pose; the pilot is what the player sees.
		Body->SetVisibility(true);
		Arms->SetVisibility(true);
		Arms->SetRenderInMainPass(false);
		Arms->SetRenderInDepthPass(false);
	}
	else
	{
		Arms->SetVisibility(true);
	}
}

void UOORPlayerCombatComponent::HideOwnerMeshes()
{
	// The pawn carries the pilot's MetaHuman body + outfit driven by the walking mannequin. Keep it for the
	// hips and legs, but drop everything above the pelvis: its free arms were the third hand, and the
	// gun-holding view rig supplies the torso and arms instead.
	TArray<AActor*> Owners{GetOwner()};
	GetOwner()->GetAttachedActors(Owners, false, true);
	for (AActor* A : Owners)
	{
		TArray<USkinnedMeshComponent*> Meshes;
		A->GetComponents(Meshes);
		for (USkinnedMeshComponent* M : Meshes)
		{
			if (M == Arms || M == Body || M == Pose || M == PistolSkeletal || M == ViewOutfit) continue;
			const bool bMetaHumanPart = M->bOnlyOwnerSee && M->LeaderPoseComponent.IsValid() && M->IsVisible();
			if (bMetaHumanPart)
			{
				// Followers take bone visibility from their leader, so hide the upper body there.
				USkinnedMeshComponent* Lead = M->LeaderPoseComponent.Get();
				if (Lead && Lead->GetBoneIndex(TEXT("spine_01")) != INDEX_NONE) Lead->HideBoneByName(TEXT("spine_01"), PBO_None);
				// The view rig wears the same outfit so the torso matches the legs.
				if (!ViewOutfit && M != nullptr && M->GetSkinnedAsset() && M->GetSkinnedAsset()->GetName().Contains(TEXT("Outfit")) && Arms)
				{
					ViewOutfit = NewObject<USkeletalMeshComponent>(GetOwner(), TEXT("OOR_ViewOutfit"));
					ViewOutfit->SetSkinnedAssetAndUpdate(M->GetSkinnedAsset());
					ViewOutfit->SetupAttachment(Arms);
					ViewOutfit->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					ViewOutfit->SetCastShadow(false);
					ViewOutfit->SetOnlyOwnerSee(true);
					ViewOutfit->RegisterComponent();
					ViewOutfit->SetLeaderPoseComponent(Pose ? static_cast<USkinnedMeshComponent*>(Pose) : static_cast<USkinnedMeshComponent*>(Arms), true);
					for (const TCHAR* Bone : {TEXT("neck_01"), TEXT("thigh_l"), TEXT("thigh_r")})
					{
						if (ViewOutfit->GetBoneIndex(Bone) != INDEX_NONE) ViewOutfit->HideBoneByName(Bone, PBO_None);
					}
				}
				UE_LOG(LogTemp, Display, TEXT("OORDIR kept legs of %s (%s)"), *M->GetName(), M->GetSkinnedAsset() ? *M->GetSkinnedAsset()->GetName() : TEXT("none"));
				continue;
			}
			M->SetOwnerNoSee(true);
		}
	}
}

void UOORPlayerCombatComponent::UpdateSupportHand()
{
	if (!Pose || !Arms || !bGunInHand) return;
	Pose->CopyPoseFromSkeletalComponent(Arms);
	if (!bSupportHandIK) return;
	static const FName UpperL(TEXT("upperarm_l")), LowerL(TEXT("lowerarm_l")), HandL(TEXT("hand_l")), HandR(TEXT("hand_r"));
	FTransform Up = Pose->GetBoneTransformByName(UpperL, EBoneSpaces::WorldSpace);
	FTransform Lo = Pose->GetBoneTransformByName(LowerL, EBoneSpaces::WorldSpace);
	FTransform Ha = Pose->GetBoneTransformByName(HandL, EBoneSpaces::WorldSpace);
	const FTransform R = Pose->GetBoneTransformByName(HandR, EBoneSpaces::WorldSpace);
	if (!bSupportTargetSet)
	{
		// Test override: -OORSupport=fx,ry,uz,pitch,yaw,roll (camera space).
		FString Arg;
		if (FParse::Value(FCommandLine::Get(), TEXT("OORSupport="), Arg, false))
		{
			TArray<FString> P; Arg.ParseIntoArray(P, TEXT(","));
			if (P.Num() >= 3) SupportOffsetCam = FVector(FCString::Atof(*P[0]), FCString::Atof(*P[1]), FCString::Atof(*P[2]));
			if (P.Num() >= 6) SupportRotCam = FRotator(FCString::Atof(*P[3]), FCString::Atof(*P[4]), FCString::Atof(*P[5]));
		}
		UE_LOG(LogTemp, Display, TEXT("OORDIR support offset=%s rot=%s"), *SupportOffsetCam.ToString(), *SupportRotCam.ToString());
		bSupportTargetSet = true;
	}
	const FQuat CamQ = Camera ? Camera->GetComponentQuat() : FQuat::Identity;
	const FVector Target = Ha.GetLocation() + CamQ.RotateVector(SupportOffsetCam);
	const FQuat TargetRot = CamQ * SupportRotCam.Quaternion() * CamQ.Inverse() * Ha.GetRotation();
	const FVector Pole = Lo.GetLocation() + (Lo.GetLocation() - (Up.GetLocation() + Ha.GetLocation()) * 0.5f).GetSafeNormal() * 20.f;
	AnimationCore::SolveTwoBoneIK(Up, Lo, Ha, Pole, Target, false, 1.0, 1.2);
	Ha.SetRotation(TargetRot);
	Pose->SetBoneTransformByName(UpperL, Up, EBoneSpaces::WorldSpace);
	Pose->SetBoneTransformByName(LowerL, Lo, EBoneSpaces::WorldSpace);
	Pose->SetBoneTransformByName(HandL, Ha, EBoneSpaces::WorldSpace);
}

void UOORPlayerCombatComponent::SetupInput()
{
	if (bInputBound) return;
	APawn* Pawn = Cast<APawn>(GetOwner());
	APlayerController* PC = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	if (!PC || !PC->InputComponent) return;
	UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(PC->InputComponent);
	ULocalPlayer* LP = PC->GetLocalPlayer();
	UEnhancedInputLocalPlayerSubsystem* Sub = LP ? LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	if (!EIC || !Sub) return;

	auto MakeAction = [this](const TCHAR* Name, EInputActionValueType Type, bool bWhenPaused = false)
	{
		UInputAction* A = NewObject<UInputAction>(this, Name);
		A->ValueType = Type;
		A->bConsumeInput = true;
		A->bTriggerWhenPaused = bWhenPaused;
		return A;
	};
	IA_Fire = MakeAction(TEXT("IA_OOR_Fire"), EInputActionValueType::Boolean);
	IA_Reload = MakeAction(TEXT("IA_OOR_Reload"), EInputActionValueType::Boolean);
	IA_Aim = MakeAction(TEXT("IA_OOR_Aim"), EInputActionValueType::Boolean);
	IA_Look = MakeAction(TEXT("IA_OOR_Look"), EInputActionValueType::Axis2D);
	IA_Pause = MakeAction(TEXT("IA_OOR_Pause"), EInputActionValueType::Boolean, true);
	UInputAction* IA_Ping = MakeAction(TEXT("IA_OOR_Ping"), EInputActionValueType::Boolean);
	UInputAction* IA_Use = MakeAction(TEXT("IA_OOR_Use"), EInputActionValueType::Boolean);

	Context = NewObject<UInputMappingContext>(this, TEXT("IMC_OOR_Combat"));
	Context->MapKey(IA_Fire, EKeys::LeftMouseButton);
	Context->MapKey(IA_Fire, EKeys::Gamepad_RightTrigger);
	Context->MapKey(IA_Reload, EKeys::R);
	Context->MapKey(IA_Reload, EKeys::Gamepad_FaceButton_Left);
	Context->MapKey(IA_Aim, EKeys::RightMouseButton);
	Context->MapKey(IA_Aim, EKeys::Gamepad_LeftTrigger);
	Context->MapKey(IA_Look, EKeys::Mouse2D);
	Context->MapKey(IA_Ping, EKeys::F);
	Context->MapKey(IA_Use, EKeys::E);
	Context->MapKey(IA_Ping, EKeys::Gamepad_FaceButton_Top);
	Context->MapKey(IA_Pause, EKeys::Escape);
	Context->MapKey(IA_Pause, EKeys::P);
	Context->MapKey(IA_Pause, EKeys::Gamepad_Special_Right);
	Sub->AddMappingContext(Context, 50);

	EIC->BindAction(IA_Fire, ETriggerEvent::Started, this, &UOORPlayerCombatComponent::OnFirePressed);
	EIC->BindAction(IA_Fire, ETriggerEvent::Completed, this, &UOORPlayerCombatComponent::OnFireReleased);
	EIC->BindAction(IA_Reload, ETriggerEvent::Started, this, &UOORPlayerCombatComponent::OnReload);
	EIC->BindAction(IA_Aim, ETriggerEvent::Started, this, &UOORPlayerCombatComponent::OnAimStart);
	EIC->BindAction(IA_Aim, ETriggerEvent::Completed, this, &UOORPlayerCombatComponent::OnAimStop);
	EIC->BindAction(IA_Look, ETriggerEvent::Triggered, this, &UOORPlayerCombatComponent::OnLook);
	EIC->BindAction(IA_Pause, ETriggerEvent::Started, this, &UOORPlayerCombatComponent::OnPause);
	EIC->BindAction(IA_Ping, ETriggerEvent::Started, this, &UOORPlayerCombatComponent::OnPing);
	EIC->BindAction(IA_Use, ETriggerEvent::Started, this, &UOORPlayerCombatComponent::OnUse);
	bInputBound = true;
}

void UOORPlayerCombatComponent::OnLook(const FInputActionValue& V)
{
	APawn* Pawn = Cast<APawn>(GetOwner());
	if (!Pawn) return;
	float Sens = 1.f;
	bool bInvert = false;
	if (UOORGameInstance* GI = Cast<UOORGameInstance>(GetWorld()->GetGameInstance()))
	{
		if (UOORSaveGame* S = GI->GetSave()) { Sens = S->MouseSensitivity; bInvert = S->bInvertY; }
	}
	if (bAiming) Sens *= 0.6f;
	const FVector2D Axis = V.Get<FVector2D>();
	Pawn->AddControllerYawInput(Axis.X * Sens);
	Pawn->AddControllerPitchInput((bInvert ? Axis.Y : -Axis.Y) * Sens);
}

void UOORPlayerCombatComponent::OnPause(const FInputActionValue& V)
{
	if (AOORDirector* D = AOORDirector::Get(this)) D->TogglePause();
}

void UOORPlayerCombatComponent::OnPing(const FInputActionValue& V)
{
	AOORDirector* D = AOORDirector::Get(this);
	if (D && D->TryUseDoor()) return;   // at a door, F opens it; anywhere else it pings
	if (D && D->IsGameplayActive() && D->GetDrone()) D->GetDrone()->Ping();
}

void UOORPlayerCombatComponent::OnUse(const FInputActionValue& V)
{
	if (AOORDirector* D = AOORDirector::Get(this)) D->TryUseDoor();
}

void UOORPlayerCombatComponent::OnFirePressed(const FInputActionValue& V) { Fire(); }
void UOORPlayerCombatComponent::OnFireReleased(const FInputActionValue& V) {}
void UOORPlayerCombatComponent::OnReload(const FInputActionValue& V) { StartReload(); }
void UOORPlayerCombatComponent::OnAimStart(const FInputActionValue& V) { bAiming = true; }
void UOORPlayerCombatComponent::OnAimStop(const FInputActionValue& V) { bAiming = false; }

FVector UOORPlayerCombatComponent::GetMuzzleWorld() const
{
	if (bGunInHand)
	{
		USceneComponent* Gun = PistolSkeletal ? static_cast<USceneComponent*>(PistolSkeletal) : static_cast<USceneComponent*>(PistolStatic);
		if (Gun) return Gun->GetComponentTransform().TransformPosition(MuzzleInGun);
	}
	if (ViewRoot) return ViewRoot->GetComponentTransform().TransformPosition(MuzzleOffset);
	return Camera ? Camera->GetComponentLocation() : GetOwner()->GetActorLocation();
}

void UOORPlayerCombatComponent::Fire()
{
	UWorld* World = GetWorld();
	if (!World || !bWeaponEnabled || bReloading || !Camera) return;
	const float Now = World->GetTimeSeconds();
	if (Now - LastFireTime < FireInterval) return;
	LastFireTime = Now;

	if (AmmoInMag <= 0)
	{
		if (USoundBase* S = DryFireSound.LoadSynchronous()) UGameplayStatics::PlaySound2D(this, S);
		StartReload();
		return;
	}
	--AmmoInMag;
	++ShotsFired;

	const FVector Start = Camera->GetComponentLocation();
	const float Spread = bAiming ? HipSpreadDeg * 0.25f : HipSpreadDeg + CrosshairBloom * 2.f;
	const FVector Dir = FMath::VRandCone(Camera->GetForwardVector(), FMath::DegreesToRadians(Spread));
	const FVector End = Start + Dir * Range;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(OORPlayerShot), false, GetOwner());
	FHitResult Hit;
	const bool bHit = World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params);
	const FVector ImpactPoint = bHit ? Hit.ImpactPoint : End;

	if (bHit)
	{
		if (AOORRobot* Robot = Cast<AOORRobot>(Hit.GetActor()))
		{
			const bool bHead = Hit.BoneName.ToString().Contains(TEXT("head")) || Hit.BoneName.ToString().Contains(TEXT("neck"));
			const bool bWasAlive = !Robot->IsDead();
			Robot->TakeShot(Damage * (bHead ? HeadshotMultiplier : 1.f), GetOwner(), Hit.ImpactPoint, Dir);
			++ShotsHit;
			LastHitMarkerTime = Now;
			bLastHitWasKill = bWasAlive && Robot->IsDead();
			if (bLastHitWasKill) ++Kills;
		}
		else if (Hit.GetActor())
		{
			UGameplayStatics::ApplyPointDamage(Hit.GetActor(), Damage, Dir, Hit, nullptr, GetOwner(), nullptr);
			if (UPrimitiveComponent* Comp = Hit.GetComponent())
			{
				if (Comp->IsSimulatingPhysics()) Comp->AddImpulseAtLocation(Dir * 6000.f, Hit.ImpactPoint);
			}
		}
		if (UNiagaraSystem* FX = ImpactFX.LoadSynchronous())
		{
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, FX, Hit.ImpactPoint, Hit.ImpactNormal.Rotation());
		}
	}

	const FVector Muzzle = GetMuzzleWorld();
	AOORTracer::SpawnTracer(World, Muzzle, ImpactPoint, FLinearColor(1.f, 0.75f, 0.35f), 0.6f);
	if (UNiagaraSystem* FX = MuzzleFlash.LoadSynchronous())
	{
		USceneComponent* Gun = PistolSkeletal ? static_cast<USceneComponent*>(PistolSkeletal) : static_cast<USceneComponent*>(PistolStatic);
		if (bGunInHand && Gun)
			UNiagaraFunctionLibrary::SpawnSystemAttached(FX, Gun, NAME_None, MuzzleInGun, FRotator(0.f, 90.f, 0.f), EAttachLocation::KeepRelativeOffset, true);
		else
			UNiagaraFunctionLibrary::SpawnSystemAttached(FX, ViewRoot ? ViewRoot.Get() : Camera.Get(), NAME_None, MuzzleOffset, FRotator::ZeroRotator, EAttachLocation::KeepRelativeOffset, true);
	}
	if (USoundBase* S = FireSound.LoadSynchronous()) UGameplayStatics::PlaySound2D(this, S, 0.8f, FMath::FRandRange(0.95f, 1.05f));

	// Recoil: kick the view and the gun.
	if (APawn* Pawn = Cast<APawn>(GetOwner()))
	{
		Pawn->AddControllerPitchInput(-FMath::FRandRange(0.35f, 0.6f) * (bAiming ? 0.5f : 1.f));
		Pawn->AddControllerYawInput(FMath::FRandRange(-0.15f, 0.15f));
	}
	RecoilKick = 1.f;
	CrosshairBloom = FMath::Min(1.f, CrosshairBloom + 0.35f);

	OnShotFired.Broadcast(GetOwner()->GetActorLocation());
	if (AOORDirector* D = AOORDirector::Get(this)) D->ReportNoise(GetOwner()->GetActorLocation(), 2800.f);

	if (AmmoInMag == 0 && ReserveAmmo > 0) StartReload();
}

void UOORPlayerCombatComponent::StartReload()
{
	if (bReloading || AmmoInMag >= MagazineSize || ReserveAmmo <= 0) return;
	bReloading = true;
	if (USoundBase* S = ReloadSound.LoadSynchronous()) UGameplayStatics::PlaySound2D(this, S);
	GetWorld()->GetTimerManager().SetTimer(ReloadTimer, this, &UOORPlayerCombatComponent::FinishReload, ReloadTime, false);
}

void UOORPlayerCombatComponent::FinishReload()
{
	const int32 Need = MagazineSize - AmmoInMag;
	const int32 Take = FMath::Min(Need, ReserveAmmo);
	AmmoInMag += Take;
	ReserveAmmo -= Take;
	bReloading = false;
}

void UOORPlayerCombatComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!bInputBound) SetupInput();
	if (ArmsSolveFrames > 0 && --ArmsSolveFrames == 0) SolveArms();
	UpdateSupportHand();

	RecoilKick = FMath::FInterpTo(RecoilKick, 0.f, DeltaTime, 14.f);
	CrosshairBloom = FMath::FInterpTo(CrosshairBloom, 0.f, DeltaTime, 4.f);
	AimAlpha = FMath::FInterpTo(AimAlpha, bAiming ? 1.f : 0.f, DeltaTime, 12.f);

	if (Camera) Camera->SetFieldOfView(FMath::Lerp(DefaultFOV, DefaultFOV * 0.72f, AimAlpha));

	if (ViewRoot)
	{
		const float T = GetWorld()->GetTimeSeconds();
		APawn* Pawn = Cast<APawn>(GetOwner());
		const float Speed = Pawn ? Pawn->GetVelocity().Size2D() : 0.f;
		const float BobAmt = FMath::Clamp(Speed / 600.f, 0.f, 1.f) * (1.f - AimAlpha * 0.8f);
		const FVector Bob(0.f, FMath::Sin(T * 9.f) * 0.9f * BobAmt, FMath::Abs(FMath::Cos(T * 9.f)) * -0.8f * BobAmt);
		// With arms the hands are placed by the animation, so the view model only bobs and kicks.
		const FVector Base = bGunInHand ? FVector(0.f, 0.f, 1.5f * AimAlpha) : FMath::Lerp(ViewOffset, AimOffset, AimAlpha);
		FVector Loc = Base + Bob + FVector(-4.f * RecoilKick, 0.f, 0.6f * RecoilKick);
		if (bReloading) Loc += FVector(0.f, 0.f, -9.f);
		ViewRoot->SetRelativeLocation(Loc);
		ViewRoot->SetRelativeRotation(FRotator(7.f * RecoilKick + (bReloading ? -25.f : 0.f), 0.f, bReloading ? 18.f : 0.f));
	}
}
