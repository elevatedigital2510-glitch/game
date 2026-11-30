#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Core/WrestlingTypes.h"
#include "MoveData.generated.h"

class UAnimMontage;

/**
 * One wrestling move (a jab, a suplex, a finisher...).
 * Create in the editor: Content Browser > right-click > Miscellaneous > Data Asset > MoveData.
 */
UCLASS(BlueprintType)
class STEELCROWN_API UMoveData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	// ---------------- Identity ----------------
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Move")
	FText DisplayName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Move")
	EMoveCategory Category = EMoveCategory::LightStrike;

	// ---------------- Animation ----------------
	/** Montage the attacker plays. Add "Hit Window" / "Combo Window" / "Move Impact" notifies to it. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Animation")
	TObjectPtr<UAnimMontage> AttackerMontage;

	/** True for throws/slams: both wrestlers play synced (paired) animations. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Animation|Paired")
	bool bIsPairedMove = false;

	/** Montage the victim plays during a paired move. Must be authored to sync with AttackerMontage. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Animation|Paired", meta = (EditCondition = "bIsPairedMove"))
	TObjectPtr<UAnimMontage> VictimMontage;

	/** Where the victim is snapped to, in the attacker's local space (X = forward). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Animation|Paired", meta = (EditCondition = "bIsPairedMove"))
	FVector VictimOffset = FVector(70.f, 0.f, 0.f);

	/** Victim yaw relative to attacker. 180 = face to face, 0 = victim facing away (rear grapple). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Animation|Paired", meta = (EditCondition = "bIsPairedMove"))
	float VictimYawOffset = 180.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Animation", meta = (ClampMin = "0.1"))
	float PlayRate = 1.f;

	// ---------------- Requirements ----------------
	/** Max distance to the target to start the move (paired moves) or to land it (fallback hit check). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Requirements")
	float Range = 160.f;

	/** Only usable on an opponent lying on the mat. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Requirements")
	bool bRequiresDownedTarget = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Requirements")
	float StaminaCost = 5.f;

	/** Momentum spent to perform (signatures ~50, finishers 100). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Requirements")
	float MomentumCost = 0.f;

	// ---------------- Damage ----------------
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Damage")
	float Damage = 5.f;

	/** Body part that takes limb damage (paired moves). Strikes use the hurt box that was actually hit. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Damage")
	EBodyPart TargetBodyPart = EBodyPart::Torso;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Damage")
	float BodyPartDamage = 4.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Damage")
	EHitReaction HitReaction = EHitReaction::Flinch;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Damage")
	float StunDuration = 0.45f;

	/** Physics push used when HitReaction is Ragdoll or the hit causes a knockout. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Damage")
	float KnockbackImpulse = 400.f;

	/** Momentum gained by the attacker when the move lands. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Damage")
	float MomentumGain = 6.f;

	// ---------------- Defence ----------------
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Defence")
	bool bCanBeBlocked = true;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Defence")
	bool bCanBeReversed = true;

	/** Paired moves: seconds after the grab during which the victim can press Reversal. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Defence", meta = (EditCondition = "bIsPairedMove"))
	float ReversalWindow = 0.45f;

	// ---------------- Combos ----------------
	/** Press this input during the move's Combo Window to chain into the next move. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combo")
	TMap<ECombatInput, TObjectPtr<UMoveData>> ComboFollowUps;

	// ---------------- Cinematic ----------------
	/** Slow motion on impact (finishers). The Camera system (Part 7) also listens for this. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cinematic")
	bool bTriggerSlowMotion = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cinematic", meta = (EditCondition = "bTriggerSlowMotion", ClampMin = "0.05", ClampMax = "1"))
	float SlowMotionScale = 0.3f;

	/** Real-world seconds the slow motion lasts. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cinematic", meta = (EditCondition = "bTriggerSlowMotion"))
	float SlowMotionDuration = 1.5f;
};

/**
 * A wrestler's full arsenal plus their reaction animations.
 * Each wrestler profile points at one MoveSet.
 */
UCLASS(BlueprintType)
class STEELCROWN_API UMoveSet : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	// ---- Offence ----
	/** First hit of the light-strike combo chain. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Strikes")
	TObjectPtr<UMoveData> LightStrike;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Strikes")
	TObjectPtr<UMoveData> HeavyStrike;

	/** Strike used when the opponent is on the mat (stomp, elbow drop). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Strikes")
	TObjectPtr<UMoveData> GroundStrike;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Grapples")
	TObjectPtr<UMoveData> FrontGrapple;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Grapples")
	TObjectPtr<UMoveData> RearGrapple;

	/** Grapple on a downed opponent (submission hold, etc.). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Grapples")
	TObjectPtr<UMoveData> GroundGrapple;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Specials")
	TObjectPtr<UMoveData> Signature;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Specials")
	TObjectPtr<UMoveData> Finisher;

	// ---- Defence ----
	/** Paired move performed when this wrestler reverses a grapple. Set bCanBeReversed = false on it. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Reversals")
	TObjectPtr<UMoveData> GrappleReversal;

	/** Catch/parry animation when reversing a strike. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Reversals")
	TObjectPtr<UAnimMontage> StrikeReversalMontage;

	// ---- Reactions ----
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Reactions")
	TMap<EBodyPart, TObjectPtr<UAnimMontage>> HitReactions;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Reactions")
	TObjectPtr<UAnimMontage> StaggerMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Reactions")
	TObjectPtr<UAnimMontage> BlockImpactMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Reactions")
	TObjectPtr<UAnimMontage> KnockdownMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Reactions")
	TObjectPtr<UAnimMontage> GetUpFaceUpMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Reactions")
	TObjectPtr<UAnimMontage> GetUpFaceDownMontage;
};
