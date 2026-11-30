#include "Wrestler/WrestlerCharacter.h"

#include "Wrestler/WrestlerStatsComponent.h"
#include "Wrestler/WrestlerProfile.h"
#include "Combat/CombatComponent.h"
#include "Combat/CombatHitboxComponent.h"
#include "Combat/MoveData.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/SkeletalMesh.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputActionValue.h"
#include "TimerManager.h"

AWrestlerCharacter::AWrestlerCharacter()
{
	// We only tick while ragdolled (to keep the capsule following the body).
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	GetCapsuleComponent()->InitCapsuleSize(42.f, 96.f);

	// Character turns toward the direction it walks, not toward the camera.
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->bOrientRotationToMovement = true;
	Movement->RotationRate = FRotator(0.f, 720.f, 0.f);
	Movement->MaxWalkSpeed = BaseWalkSpeed;
	Movement->BrakingDecelerationWalking = 2000.f;

	// Standard UE5 mannequin offset.
	GetMesh()->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -96.f), FRotator(0.f, -90.f, 0.f));

	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->TargetArmLength = 500.f;
	CameraBoom->bUsePawnControlRotation = true;

	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	FollowCamera->bUsePawnControlRotation = false;

	Stats = CreateDefaultSubobject<UWrestlerStatsComponent>(TEXT("Stats"));
	Combat = CreateDefaultSubobject<UCombatComponent>(TEXT("Combat"));

	// Hurt boxes: where this wrestler can be hit.
	HurtHead  = CreateHitbox(TEXT("HurtHead"),  TEXT("head"),       EHitboxRole::Hurt, EBodyPart::Head,  FVector(13.f));
	HurtTorso = CreateHitbox(TEXT("HurtTorso"), TEXT("spine_03"),   EHitboxRole::Hurt, EBodyPart::Torso, FVector(22.f, 18.f, 18.f));
	HurtArmL  = CreateHitbox(TEXT("HurtArmL"),  TEXT("upperarm_l"), EHitboxRole::Hurt, EBodyPart::Arms,  FVector(15.f, 8.f, 8.f));
	HurtArmR  = CreateHitbox(TEXT("HurtArmR"),  TEXT("upperarm_r"), EHitboxRole::Hurt, EBodyPart::Arms,  FVector(15.f, 8.f, 8.f));
	HurtLegL  = CreateHitbox(TEXT("HurtLegL"),  TEXT("thigh_l"),    EHitboxRole::Hurt, EBodyPart::Legs,  FVector(22.f, 10.f, 10.f));
	HurtLegR  = CreateHitbox(TEXT("HurtLegR"),  TEXT("thigh_r"),    EHitboxRole::Hurt, EBodyPart::Legs,  FVector(22.f, 10.f, 10.f));

	// Attack boxes: what this wrestler hits with. Ids are referenced by "Hit Window" notifies.
	AttackHandL = CreateHitbox(TEXT("HandL"), TEXT("hand_l"), EHitboxRole::Attack, EBodyPart::Arms, FVector(9.f));
	AttackHandR = CreateHitbox(TEXT("HandR"), TEXT("hand_r"), EHitboxRole::Attack, EBodyPart::Arms, FVector(9.f));
	AttackFootL = CreateHitbox(TEXT("FootL"), TEXT("foot_l"), EHitboxRole::Attack, EBodyPart::Legs, FVector(12.f, 8.f, 8.f));
	AttackFootR = CreateHitbox(TEXT("FootR"), TEXT("foot_r"), EHitboxRole::Attack, EBodyPart::Legs, FVector(12.f, 8.f, 8.f));
}

UCombatHitboxComponent* AWrestlerCharacter::CreateHitbox(FName Name, FName Bone, EHitboxRole Role, EBodyPart Part, const FVector& Extent)
{
	UCombatHitboxComponent* Box = CreateDefaultSubobject<UCombatHitboxComponent>(Name);
	Box->SetupAttachment(GetMesh(), Bone);
	Box->Role = Role;
	Box->BodyPart = Part;
	Box->HitboxId = Name;
	Box->InitBoxExtent(Extent);
	return Box;
}

void AWrestlerCharacter::BeginPlay()
{
	Super::BeginPlay();

	MeshDefaultRelativeTransform = GetMesh()->GetRelativeTransform();
	MeshDefaultCollisionProfile = GetMesh()->GetCollisionProfileName();

	Stats->OnStaminaChanged.AddDynamic(this, &AWrestlerCharacter::HandleStaminaChanged);
	Stats->OnBodyPartDamaged.AddDynamic(this, &AWrestlerCharacter::HandleBodyPartDamaged);

	if (Profile)
	{
		ApplyProfile(Profile);
	}
	UpdateMovementSpeed();
}

void AWrestlerCharacter::ApplyProfile(UWrestlerProfile* NewProfile)
{
	if (!NewProfile)
	{
		return;
	}
	Profile = NewProfile;
	Stats->InitFromAttributes(Profile->Attributes);

	if (Profile->MoveSet)
	{
		MoveSet = Profile->MoveSet;
	}
	if (USkeletalMesh* NewMesh = Profile->Mesh.LoadSynchronous())
	{
		GetMesh()->SetSkeletalMeshAsset(NewMesh);
	}
	if (UClass* NewAnimClass = Profile->AnimClass.LoadSynchronous())
	{
		GetMesh()->SetAnimInstanceClass(NewAnimClass);
	}
	UpdateMovementSpeed();
}

// ============================================================ State

void AWrestlerCharacter::SetWrestlerState(EWrestlerState NewState)
{
	if (NewState == CurrentState)
	{
		return;
	}
	const EWrestlerState OldState = CurrentState;
	CurrentState = NewState;
	UpdateMovementSpeed();
	OnStateChanged.Broadcast(OldState, NewState);
}

bool AWrestlerCharacter::CanAct() const
{
	return CurrentState == EWrestlerState::Idle || CurrentState == EWrestlerState::Blocking;
}

bool AWrestlerCharacter::CanMove() const
{
	return CanAct();
}

bool AWrestlerCharacter::IsGrounded() const
{
	return CurrentState == EWrestlerState::Down
		|| CurrentState == EWrestlerState::GettingUp
		|| CurrentState == EWrestlerState::Ragdoll
		|| CurrentState == EWrestlerState::KnockedOut;
}

void AWrestlerCharacter::UpdateMovementSpeed()
{
	float Speed = BaseWalkSpeed * (Stats ? Stats->GetMoveSpeedMultiplier() : 1.f);
	if (CurrentState == EWrestlerState::Blocking)
	{
		Speed *= BlockingSpeedMultiplier;
	}
	GetCharacterMovement()->MaxWalkSpeed = Speed;
}

void AWrestlerCharacter::HandleStaminaChanged(float NewValue, float MaxValue)
{
	// Only recalculate speed when we cross the "exhausted" line.
	const bool bExhausted = Stats->IsExhausted();
	if (bExhausted != bWasExhausted)
	{
		bWasExhausted = bExhausted;
		UpdateMovementSpeed();
	}
}

void AWrestlerCharacter::HandleBodyPartDamaged(EBodyPart BodyPart, float NewDamage)
{
	if (BodyPart == EBodyPart::Legs)
	{
		UpdateMovementSpeed();
	}
}

// ============================================================ Reactions

float AWrestlerCharacter::PlayReactionMontage(UAnimMontage* Montage, float PlayRate)
{
	UAnimInstance* Anim = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (!Montage || !Anim || PlayRate <= 0.f)
	{
		return 0.f;
	}
	// Montage_Play returns the un-scaled length, so divide by the play rate.
	return Anim->Montage_Play(Montage, PlayRate) / PlayRate;
}

void AWrestlerCharacter::StopAllMontages(float BlendOutTime)
{
	if (UAnimInstance* Anim = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr)
	{
		Anim->StopAllMontages(BlendOutTime);
	}
}

void AWrestlerCharacter::ApplyStun(float Duration, UAnimMontage* ReactionMontage)
{
	if (CurrentState == EWrestlerState::KnockedOut || bIsRagdoll)
	{
		return;
	}
	SetWrestlerState(EWrestlerState::Stunned);
	PlayReactionMontage(ReactionMontage);
	GetWorldTimerManager().SetTimer(StateTimer, this, &AWrestlerCharacter::RecoverFromStun, FMath::Max(Duration, 0.05f), false);
}

void AWrestlerCharacter::RecoverFromStun()
{
	if (CurrentState == EWrestlerState::Stunned)
	{
		SetWrestlerState(EWrestlerState::Idle);
	}
}

void AWrestlerCharacter::KnockDown(bool bPlayFallAnimation)
{
	if (CurrentState == EWrestlerState::KnockedOut || bIsRagdoll)
	{
		return;
	}
	SetWrestlerState(EWrestlerState::Down);
	if (bPlayFallAnimation && MoveSet)
	{
		PlayReactionMontage(MoveSet->KnockdownMontage);
	}
	GetWorldTimerManager().SetTimer(StateTimer,
		FTimerDelegate::CreateUObject(this, &AWrestlerCharacter::BeginGetUp, true),
		Stats->GetDownDuration(), false);
}

void AWrestlerCharacter::BeginGetUp(bool bFaceUp)
{
	if (CurrentState == EWrestlerState::KnockedOut)
	{
		return;
	}
	SetWrestlerState(EWrestlerState::GettingUp);

	UAnimMontage* GetUpMontage = nullptr;
	if (MoveSet)
	{
		GetUpMontage = bFaceUp ? MoveSet->GetUpFaceUpMontage : MoveSet->GetUpFaceDownMontage;
	}
	const float Length = PlayReactionMontage(GetUpMontage);
	GetWorldTimerManager().SetTimer(StateTimer, this, &AWrestlerCharacter::FinishGetUp, Length > 0.f ? Length : FallbackGetUpTime, false);
}

void AWrestlerCharacter::FinishGetUp()
{
	if (CurrentState == EWrestlerState::GettingUp)
	{
		SetWrestlerState(EWrestlerState::Idle);
	}
}

// ============================================================ Ragdoll

void AWrestlerCharacter::EnableRagdoll(const FVector& Impulse, float RecoverAfter)
{
	GetWorldTimerManager().ClearTimer(StateTimer);
	USkeletalMeshComponent* MeshComp = GetMesh();

	if (!bIsRagdoll)
	{
		bIsRagdoll = true;
		StopAllMontages(0.f);

		UCharacterMovementComponent* Movement = GetCharacterMovement();
		Movement->StopMovementImmediately();
		Movement->DisableMovement();
		GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);

		// Detach so the body can fly freely; the capsule follows it in Tick.
		MeshComp->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
		MeshComp->SetCollisionProfileName(TEXT("Ragdoll"));
		MeshComp->SetSimulatePhysics(true);
		MeshComp->WakeAllRigidBodies();
		MeshComp->bBlendPhysics = true;

		SetActorTickEnabled(true);
		SetWrestlerState(EWrestlerState::Ragdoll);
	}

	if (!Impulse.IsNearlyZero())
	{
		MeshComp->AddImpulseToAllBodiesBelow(Impulse, PelvisBone, /*bVelChange*/ true, /*bIncludeSelf*/ true);
	}

	if (RecoverAfter > 0.f)
	{
		GetWorldTimerManager().SetTimer(StateTimer, this, &AWrestlerCharacter::RecoverFromRagdoll, RecoverAfter, false);
	}
}

void AWrestlerCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (bIsRagdoll)
	{
		// Keep the (collision-less) capsule on the pelvis so the camera and AI track the body.
		SetActorLocation(GetMesh()->GetSocketLocation(PelvisBone), false, nullptr, ETeleportType::TeleportPhysics);
	}
}

void AWrestlerCharacter::RecoverFromRagdoll()
{
	if (!bIsRagdoll || CurrentState == EWrestlerState::KnockedOut)
	{
		return;
	}
	USkeletalMeshComponent* MeshComp = GetMesh();

	// Work out if we landed on our back or our front.
	const FVector Pelvis = MeshComp->GetSocketLocation(PelvisBone);
	const FVector Head = MeshComp->GetSocketLocation(HeadBone);
	const FVector ShoulderLine = MeshComp->GetSocketLocation(RightShoulderBone) - MeshComp->GetSocketLocation(LeftShoulderBone);
	const FVector SpineDir = (Head - Pelvis).GetSafeNormal();
	const FVector ChestForward = FVector::CrossProduct(ShoulderLine, SpineDir);
	const bool bFaceUp = ChestForward.Z > 0.f;

	// Find the mat under the body.
	FVector Ground = Pelvis;
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(WrestlerRagdollGround), false, this);
	FCollisionObjectQueryParams ObjectParams;
	ObjectParams.AddObjectTypesToQuery(ECC_WorldStatic);
	ObjectParams.AddObjectTypesToQuery(ECC_WorldDynamic);
	if (GetWorld()->LineTraceSingleByObjectType(Hit, Pelvis + FVector(0.f, 0.f, 50.f), Pelvis - FVector(0.f, 0.f, 300.f), ObjectParams, Params))
	{
		Ground = Hit.ImpactPoint;
	}

	FRotator Facing = (Head - Pelvis).GetSafeNormal2D().Rotation();
	Facing.Pitch = 0.f;
	Facing.Roll = 0.f;

	// Hand the body back to animation.
	MeshComp->SetSimulatePhysics(false);
	MeshComp->bBlendPhysics = false;
	MeshComp->SetCollisionProfileName(MeshDefaultCollisionProfile);

	SetActorLocationAndRotation(Ground + FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight()), Facing, false, nullptr, ETeleportType::TeleportPhysics);
	MeshComp->AttachToComponent(GetCapsuleComponent(), FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	MeshComp->SetRelativeTransform(MeshDefaultRelativeTransform);

	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	GetCharacterMovement()->SetMovementMode(MOVE_Walking);

	bIsRagdoll = false;
	SetActorTickEnabled(false);
	BeginGetUp(bFaceUp);
}

void AWrestlerCharacter::EnterKnockedOutState(const FVector& Impulse)
{
	if (CurrentState == EWrestlerState::KnockedOut)
	{
		return;
	}
	if (Combat)
	{
		Combat->InterruptCurrentAction();
	}
	EnableRagdoll(Impulse, 0.f);
	SetWrestlerState(EWrestlerState::KnockedOut);
}

void AWrestlerCharacter::SetIgnoreCollisionWith(AActor* Other, bool bIgnore)
{
	if (!Other)
	{
		return;
	}
	GetCapsuleComponent()->IgnoreActorWhenMoving(Other, bIgnore);
	if (ACharacter* OtherCharacter = Cast<ACharacter>(Other))
	{
		OtherCharacter->GetCapsuleComponent()->IgnoreActorWhenMoving(this, bIgnore);
	}
}

// ============================================================ Player input

void AWrestlerCharacter::NotifyControllerChanged()
{
	Super::NotifyControllerChanged();

	if (APlayerController* PC = Cast<APlayerController>(Controller))
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
		{
			if (DefaultMappingContext)
			{
				Subsystem->AddMappingContext(DefaultMappingContext, 0);
			}
		}
	}
}

void AWrestlerCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!Input)
	{
		return;
	}
	if (MoveAction)        Input->BindAction(MoveAction,        ETriggerEvent::Triggered, this, &AWrestlerCharacter::Input_Move);
	if (LookAction)        Input->BindAction(LookAction,        ETriggerEvent::Triggered, this, &AWrestlerCharacter::Input_Look);
	if (LightStrikeAction) Input->BindAction(LightStrikeAction, ETriggerEvent::Started,   this, &AWrestlerCharacter::Input_LightStrike);
	if (HeavyStrikeAction) Input->BindAction(HeavyStrikeAction, ETriggerEvent::Started,   this, &AWrestlerCharacter::Input_HeavyStrike);
	if (GrappleAction)     Input->BindAction(GrappleAction,     ETriggerEvent::Started,   this, &AWrestlerCharacter::Input_Grapple);
	if (ReversalAction)    Input->BindAction(ReversalAction,    ETriggerEvent::Started,   this, &AWrestlerCharacter::Input_Reversal);
	if (FinisherAction)    Input->BindAction(FinisherAction,    ETriggerEvent::Started,   this, &AWrestlerCharacter::Input_Finisher);
	if (BlockAction)
	{
		Input->BindAction(BlockAction, ETriggerEvent::Started,   this, &AWrestlerCharacter::Input_BlockStarted);
		Input->BindAction(BlockAction, ETriggerEvent::Completed, this, &AWrestlerCharacter::Input_BlockReleased);
	}
}

void AWrestlerCharacter::Input_Move(const FInputActionValue& Value)
{
	const FVector2D Axis = Value.Get<FVector2D>();
	if (!Controller || !CanMove())
	{
		return;
	}
	const FRotator YawRotation(0.f, Controller->GetControlRotation().Yaw, 0.f);
	AddMovementInput(FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X), Axis.Y);
	AddMovementInput(FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y), Axis.X);
}

void AWrestlerCharacter::Input_Look(const FInputActionValue& Value)
{
	const FVector2D Axis = Value.Get<FVector2D>();
	AddControllerYawInput(Axis.X);
	AddControllerPitchInput(Axis.Y);
}

void AWrestlerCharacter::Input_LightStrike()   { Combat->HandleCombatInput(ECombatInput::LightStrike); }
void AWrestlerCharacter::Input_HeavyStrike()   { Combat->HandleCombatInput(ECombatInput::HeavyStrike); }
void AWrestlerCharacter::Input_Grapple()       { Combat->HandleCombatInput(ECombatInput::Grapple); }
void AWrestlerCharacter::Input_Reversal()      { Combat->HandleCombatInput(ECombatInput::Reversal); }
void AWrestlerCharacter::Input_Finisher()      { Combat->HandleCombatInput(ECombatInput::Finisher); }
void AWrestlerCharacter::Input_BlockStarted()  { Combat->SetBlocking(true); }
void AWrestlerCharacter::Input_BlockReleased() { Combat->SetBlocking(false); }
