#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Core/WrestlingTypes.h"
#include "WrestlerCharacter.generated.h"

class UWrestlerStatsComponent;
class UCombatComponent;
class UCombatHitboxComponent;
class UWrestlerProfile;
class UMoveSet;
class UAnimMontage;
class USpringArmComponent;
class UCameraComponent;
class UInputMappingContext;
class UInputAction;
struct FInputActionValue;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnWrestlerStateChanged, EWrestlerState, OldState, EWrestlerState, NewState);

/**
 * The base wrestler. Player-controlled and AI wrestlers both use this class.
 *  - "Body": movement, state, reactions (stun, knockdown, ragdoll, get-up).
 *  - Stats component: health, stamina, momentum, limb damage.
 *  - Combat component: strikes, grapples, combos, reversals, finishers.
 */
UCLASS()
class STEELCROWN_API AWrestlerCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	AWrestlerCharacter();

	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void NotifyControllerChanged() override;

	// ---------- Profile ----------
	/** Loads ratings, move set, mesh and anim class from a profile. */
	UFUNCTION(BlueprintCallable, Category = "Wrestler")
	void ApplyProfile(UWrestlerProfile* NewProfile);

	UFUNCTION(BlueprintPure, Category = "Wrestler") UWrestlerProfile* GetProfile() const { return Profile; }
	UFUNCTION(BlueprintPure, Category = "Wrestler") UMoveSet* GetMoveSet() const { return MoveSet; }
	UFUNCTION(BlueprintPure, Category = "Wrestler") UWrestlerStatsComponent* GetStatsComponent() const { return Stats; }
	UFUNCTION(BlueprintPure, Category = "Wrestler") UCombatComponent* GetCombatComponent() const { return Combat; }

	/** Wrestlers on the same team never hit each other (tag matches). -1 = no team, fights everyone. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wrestler")
	int32 TeamId = -1;

	// ---------- State ----------
	UFUNCTION(BlueprintPure, Category = "Wrestler|State")
	EWrestlerState GetWrestlerState() const { return CurrentState; }

	void SetWrestlerState(EWrestlerState NewState);

	/** Free to start a new action (Idle or Blocking). */
	UFUNCTION(BlueprintPure, Category = "Wrestler|State")
	bool CanAct() const;

	/** Allowed to walk around. */
	UFUNCTION(BlueprintPure, Category = "Wrestler|State")
	bool CanMove() const;

	/** On the mat (down, getting up or ragdolled). */
	UFUNCTION(BlueprintPure, Category = "Wrestler|State")
	bool IsGrounded() const;

	UPROPERTY(BlueprintAssignable, Category = "Wrestler|State")
	FOnWrestlerStateChanged OnStateChanged;

	// ---------- Reactions (called by the Combat component) ----------
	void ApplyStun(float Duration, UAnimMontage* ReactionMontage);
	void KnockDown(bool bPlayFallAnimation);
	/** Turn the body into a physics ragdoll. RecoverAfter <= 0 means stay ragdolled (knockout). */
	void EnableRagdoll(const FVector& Impulse, float RecoverAfter);
	void EnterKnockedOutState(const FVector& Impulse);

	float PlayReactionMontage(UAnimMontage* Montage, float PlayRate = 1.f);
	void StopAllMontages(float BlendOutTime);

	/** Let two wrestlers overlap while locked in a paired animation. */
	void SetIgnoreCollisionWith(AActor* Other, bool bIgnore);

protected:
	virtual void BeginPlay() override;

	// ---------- Components ----------
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UWrestlerStatsComponent> Stats;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UCombatComponent> Combat;

	/** Temporary follow camera. Part 7 replaces it with the dynamic match camera. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USpringArmComponent> CameraBoom;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UCameraComponent> FollowCamera;

	// Default hitboxes (bone names match the UE5 Manny/Quinn skeleton; move them in the Blueprint).
	UPROPERTY(VisibleAnywhere, Category = "Components|Hitboxes") TObjectPtr<UCombatHitboxComponent> HurtHead;
	UPROPERTY(VisibleAnywhere, Category = "Components|Hitboxes") TObjectPtr<UCombatHitboxComponent> HurtTorso;
	UPROPERTY(VisibleAnywhere, Category = "Components|Hitboxes") TObjectPtr<UCombatHitboxComponent> HurtArmL;
	UPROPERTY(VisibleAnywhere, Category = "Components|Hitboxes") TObjectPtr<UCombatHitboxComponent> HurtArmR;
	UPROPERTY(VisibleAnywhere, Category = "Components|Hitboxes") TObjectPtr<UCombatHitboxComponent> HurtLegL;
	UPROPERTY(VisibleAnywhere, Category = "Components|Hitboxes") TObjectPtr<UCombatHitboxComponent> HurtLegR;
	UPROPERTY(VisibleAnywhere, Category = "Components|Hitboxes") TObjectPtr<UCombatHitboxComponent> AttackHandL;
	UPROPERTY(VisibleAnywhere, Category = "Components|Hitboxes") TObjectPtr<UCombatHitboxComponent> AttackHandR;
	UPROPERTY(VisibleAnywhere, Category = "Components|Hitboxes") TObjectPtr<UCombatHitboxComponent> AttackFootL;
	UPROPERTY(VisibleAnywhere, Category = "Components|Hitboxes") TObjectPtr<UCombatHitboxComponent> AttackFootR;

	// ---------- Data ----------
	/** Optional: set this in the Blueprint/level to choose which wrestler this is. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wrestler")
	TObjectPtr<UWrestlerProfile> Profile;

	/** Used when there is no profile (quick testing). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wrestler")
	TObjectPtr<UMoveSet> MoveSet;

	UPROPERTY(EditAnywhere, Category = "Wrestler|Movement")
	float BaseWalkSpeed = 420.f;

	UPROPERTY(EditAnywhere, Category = "Wrestler|Movement", meta = (ClampMin = "0", ClampMax = "1"))
	float BlockingSpeedMultiplier = 0.35f;

	// ---------- Ragdoll ----------
	UPROPERTY(EditAnywhere, Category = "Wrestler|Ragdoll") FName PelvisBone = TEXT("pelvis");
	UPROPERTY(EditAnywhere, Category = "Wrestler|Ragdoll") FName HeadBone = TEXT("head");
	UPROPERTY(EditAnywhere, Category = "Wrestler|Ragdoll") FName LeftShoulderBone = TEXT("upperarm_l");
	UPROPERTY(EditAnywhere, Category = "Wrestler|Ragdoll") FName RightShoulderBone = TEXT("upperarm_r");

	/** Fallback get-up time when no get-up montage is assigned. */
	UPROPERTY(EditAnywhere, Category = "Wrestler|Ragdoll")
	float FallbackGetUpTime = 1.2f;

	// ---------- Input (assign the assets in the Blueprint) ----------
	UPROPERTY(EditAnywhere, Category = "Input") TObjectPtr<UInputMappingContext> DefaultMappingContext;
	UPROPERTY(EditAnywhere, Category = "Input") TObjectPtr<UInputAction> MoveAction;
	UPROPERTY(EditAnywhere, Category = "Input") TObjectPtr<UInputAction> LookAction;
	UPROPERTY(EditAnywhere, Category = "Input") TObjectPtr<UInputAction> LightStrikeAction;
	UPROPERTY(EditAnywhere, Category = "Input") TObjectPtr<UInputAction> HeavyStrikeAction;
	UPROPERTY(EditAnywhere, Category = "Input") TObjectPtr<UInputAction> GrappleAction;
	UPROPERTY(EditAnywhere, Category = "Input") TObjectPtr<UInputAction> ReversalAction;
	UPROPERTY(EditAnywhere, Category = "Input") TObjectPtr<UInputAction> FinisherAction;
	UPROPERTY(EditAnywhere, Category = "Input") TObjectPtr<UInputAction> BlockAction;

private:
	UCombatHitboxComponent* CreateHitbox(FName Name, FName Bone, EHitboxRole Role, EBodyPart Part, const FVector& Extent);

	void Input_Move(const FInputActionValue& Value);
	void Input_Look(const FInputActionValue& Value);
	void Input_LightStrike();
	void Input_HeavyStrike();
	void Input_Grapple();
	void Input_Reversal();
	void Input_Finisher();
	void Input_BlockStarted();
	void Input_BlockReleased();

	void RecoverFromStun();
	void BeginGetUp(bool bFaceUp);
	void FinishGetUp();
	void RecoverFromRagdoll();
	void UpdateMovementSpeed();

	UFUNCTION() void HandleStaminaChanged(float NewValue, float MaxValue);
	UFUNCTION() void HandleBodyPartDamaged(EBodyPart BodyPart, float NewDamage);

	UPROPERTY(VisibleInstanceOnly, Category = "Wrestler|State")
	EWrestlerState CurrentState = EWrestlerState::Idle;

	FTimerHandle StateTimer;
	FTransform MeshDefaultRelativeTransform;
	FName MeshDefaultCollisionProfile;
	bool bIsRagdoll = false;
	bool bWasExhausted = false;
};
