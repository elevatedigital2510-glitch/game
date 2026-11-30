#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Core/WrestlingTypes.h"
#include "CombatComponent.generated.h"

class AWrestlerCharacter;
class UWrestlerStatsComponent;
class UCombatHitboxComponent;
class UMoveData;
class UAnimMontage;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnMoveStarted, UMoveData*, Move, AWrestlerCharacter*, Target);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnHitLanded, AWrestlerCharacter*, Victim, UMoveData*, Move, float, Damage);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnReversal, AWrestlerCharacter*, Reverser, AWrestlerCharacter*, Attacker);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnFinisher, AWrestlerCharacter*, Attacker, AWrestlerCharacter*, Victim, UMoveData*, Move);

/**
 * The fighting brain of a wrestler. Players and AI both drive it through HandleCombatInput().
 *
 *  Strikes   - montage + "Hit Window" notify -> attack boxes are swept -> victim hurt boxes are hit.
 *  Combos    - pressing an input during a "Combo Window" chains into Move->ComboFollowUps.
 *  Grapples  - both wrestlers are snapped together and play paired montages; "Move Impact" applies damage.
 *  Reversals - press Reversal just before a strike lands, or early in a grapple, to counter it.
 *  Finishers - cost full momentum, trigger slow motion on impact.
 */
UCLASS(ClassGroup = (Wrestling), meta = (BlueprintSpawnableComponent))
class STEELCROWN_API UCombatComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UCombatComponent();

	// ================= Commands (player controller / AI) =================
	UFUNCTION(BlueprintCallable, Category = "Combat")
	bool HandleCombatInput(ECombatInput Input);

	UFUNCTION(BlueprintCallable, Category = "Combat")
	void SetBlocking(bool bWantsToBlock);

	/** Cancel whatever we are doing (used when hit, knocked out, or a match ends). */
	UFUNCTION(BlueprintCallable, Category = "Combat")
	void InterruptCurrentAction();

	// ================= Called by animation notifies =================
	void BeginHitWindow(FName HitboxId);
	void EndHitWindow(FName HitboxId);
	void OpenComboWindow();
	void CloseComboWindow();
	void OnMoveImpact();

	// ================= Called by another wrestler's CombatComponent =================
	EStrikeResult ReceiveStrike(AWrestlerCharacter* Attacker, UMoveData* Move, EBodyPart HitPart, float Damage);
	void BeginBeingGrappled(AWrestlerCharacter* Attacker, UMoveData* Move, float PlayRate);
	void ReceiveGrappleImpact(AWrestlerCharacter* Attacker, UMoveData* Move, float Damage);
	void EndBeingGrappled(AWrestlerCharacter* Attacker, UMoveData* Move);
	void ReleaseFromGrapple();
	void ApplyHitReaction(EHitReaction Reaction, float StunDuration, AActor* Source, float Knockback, EBodyPart HitPart);

	// ================= Queries (UI / AI) =================
	/** Best opponent in front of us within range (skips teammates and knocked-out wrestlers). */
	UFUNCTION(BlueprintPure, Category = "Combat")
	AWrestlerCharacter* FindBestTarget(float MaxRange) const;

	UFUNCTION(BlueprintPure, Category = "Combat") UMoveData* GetCurrentMove() const { return CurrentMove; }
	UFUNCTION(BlueprintPure, Category = "Combat") int32 GetComboCount() const { return ComboCount; }
	UFUNCTION(BlueprintPure, Category = "Combat") bool IsComboWindowOpen() const { return bComboWindowOpen; }
	UFUNCTION(BlueprintPure, Category = "Combat") bool CanReverseGrappleNow() const { return bGrappleReversalOpen; }
	UFUNCTION(BlueprintPure, Category = "Combat") bool IsStrikeReversalArmed() const;

	AWrestlerCharacter* GetGrappleAttacker() const { return GrappleAttacker.Get(); }

	// ================= Events =================
	UPROPERTY(BlueprintAssignable, Category = "Combat|Events") FOnMoveStarted OnMoveStarted;
	UPROPERTY(BlueprintAssignable, Category = "Combat|Events") FOnHitLanded OnHitLanded;
	UPROPERTY(BlueprintAssignable, Category = "Combat|Events") FOnReversal OnReversal;
	UPROPERTY(BlueprintAssignable, Category = "Combat|Events") FOnFinisher OnFinisherStarted;
	UPROPERTY(BlueprintAssignable, Category = "Combat|Events") FOnFinisher OnFinisherImpact;

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// ================= Tuning =================
	/** How far we look for an opponent when pressing an attack. */
	UPROPERTY(EditAnywhere, Category = "Combat|Tuning")
	float TargetSearchRadius = 450.f;

	/** We auto-turn to face targets closer than this. */
	UPROPERTY(EditAnywhere, Category = "Combat|Tuning")
	float AutoFaceDistance = 350.f;

	/** Seconds a strike reversal stays "armed" after pressing Reversal (scaled by Technique). */
	UPROPERTY(EditAnywhere, Category = "Combat|Tuning")
	float StrikeReversalWindow = 0.3f;

	/** Seconds you cannot try another reversal after pressing it (stops button mashing). */
	UPROPERTY(EditAnywhere, Category = "Combat|Tuning")
	float ReversalLockout = 0.8f;

	/** Attacker stun time after their strike gets reversed. */
	UPROPERTY(EditAnywhere, Category = "Combat|Tuning")
	float ReversedStrikeStun = 0.6f;

	UPROPERTY(EditAnywhere, Category = "Combat|Tuning")
	float ReversalMomentumGain = 8.f;

	UPROPERTY(EditAnywhere, Category = "Combat|Tuning", meta = (ClampMin = "0", ClampMax = "1"))
	float BlockDamageMultiplier = 0.2f;

	UPROPERTY(EditAnywhere, Category = "Combat|Tuning")
	float BlockStaminaCost = 6.f;

	/** Inputs pressed this long before we become free are still executed. */
	UPROPERTY(EditAnywhere, Category = "Combat|Tuning")
	float InputBufferTime = 0.25f;

	/** Head damage above this turns flinches into staggers. */
	UPROPERTY(EditAnywhere, Category = "Combat|Tuning")
	float DazedHeadDamageThreshold = 70.f;

	UPROPERTY(EditAnywhere, Category = "Combat|Debug")
	bool bDrawDebugHitboxes = false;

private:
	UMoveData* SelectMoveForInput(ECombatInput Input, AWrestlerCharacter* Target) const;
	bool TryPerformMove(UMoveData* Move, AWrestlerCharacter* Target);
	bool CanGrappleTarget(const UMoveData* Move, const AWrestlerCharacter* Target) const;
	void StartStrike(UMoveData* Move, AWrestlerCharacter* Target);
	void StartGrapple(UMoveData* Move, AWrestlerCharacter* Target);

	void AttemptReversal();
	void PerformStrikeReversal(AWrestlerCharacter* Attacker);
	void PerformGrappleReversal(AWrestlerCharacter* Attacker);
	void CloseGrappleReversalWindow();

	void DetectHits();
	void ResolveStrikeHit(AWrestlerCharacter* Victim, EBodyPart HitPart);
	void ApplyGrappleImpact();

	float PlayActionMontage(UAnimMontage* Montage, float PlayRate);
	void HandleActionMontageEnded(UAnimMontage* Montage, bool bInterrupted, int32 InstanceId);
	void FinishCurrentAction();
	void ClearMoveState();
	void ClearGrappledState();

	void FaceTarget(const AActor* Target);
	void TriggerSlowMotion(float Scale, float RealSeconds);
	void ClearSlowMotion();
	float Now() const;

	UPROPERTY() TObjectPtr<AWrestlerCharacter> OwnerWrestler;
	UPROPERTY() TObjectPtr<UWrestlerStatsComponent> Stats;
	UPROPERTY() TArray<TObjectPtr<UCombatHitboxComponent>> AttackHitboxes;
	UPROPERTY() TObjectPtr<UMoveData> CurrentMove;

	TWeakObjectPtr<AWrestlerCharacter> CurrentTarget;
	TWeakObjectPtr<AWrestlerCharacter> GrappleAttacker;

	/** Increases every time a new action starts, so stale montage callbacks are ignored. */
	int32 MoveInstanceId = 0;

	// Strikes
	TArray<FName> ActiveHitboxIds;
	TMap<FName, FVector> PreviousHitboxLocations;
	TArray<TWeakObjectPtr<AActor>> ActorsHitThisMove;
	bool bComboWindowOpen = false;
	int32 ComboCount = 0;

	// Grapples
	bool bImpactApplied = false;
	bool bGrappleReversalOpen = false;
	FTimerHandle GrappleReversalTimer;

	// Reversals
	float StrikeReversalArmedUntil = -1.f;
	float ReversalLockedUntil = -1.f;

	// Blocking
	bool bBlockHeld = false;

	// Input buffer
	ECombatInput BufferedInput = ECombatInput::None;
	float BufferedInputTime = -1.f;

	FTimerHandle SlowMotionTimer;
};
