#pragma once

#include "CoreMinimal.h"
#include "WrestlingTypes.generated.h"

// Custom collision channel defined in Config/DefaultEngine.ini ("Hitbox").
#define ECC_Hitbox ECC_GameTraceChannel1

/** Body regions that can take limb damage. Damaged parts weaken the wrestler. */
UENUM(BlueprintType)
enum class EBodyPart : uint8
{
	Head,
	Torso,
	Arms,
	Legs
};

/** What the wrestler is doing right now. Drives the animation state machine (Part 4). */
UENUM(BlueprintType)
enum class EWrestlerState : uint8
{
	Idle,           // free to move and act
	Blocking,       // holding guard
	Attacking,      // performing a strike
	Grappling,      // performing a throw / slam on someone
	BeingGrappled,  // being thrown by someone
	Reversing,      // playing a counter animation
	Stunned,        // dazed after being hit
	Down,           // lying on the mat
	GettingUp,      // playing a get-up animation
	Ragdoll,        // physics-driven body
	KnockedOut      // out cold: match-ending
};

/** Type of move: used for move selection, AI and UI. */
UENUM(BlueprintType)
enum class EMoveCategory : uint8
{
	LightStrike,
	HeavyStrike,
	GroundAttack,
	Grapple,
	Submission,
	Signature,
	Finisher,
	Reversal
};

/** Abstract fighting inputs. Player controls and AI both send these. */
UENUM(BlueprintType)
enum class ECombatInput : uint8
{
	None,
	LightStrike,
	HeavyStrike,
	Grapple,
	Reversal,
	Finisher
};

/** Attack boxes deal damage (fists, feet). Hurt boxes receive it (head, torso...). */
UENUM(BlueprintType)
enum class EHitboxRole : uint8
{
	Attack,
	Hurt
};

/** How strongly the victim reacts to a move. */
UENUM(BlueprintType)
enum class EHitReaction : uint8
{
	Flinch,     // short stun
	Stagger,    // long stun
	Knockdown,  // falls to the mat
	Ragdoll     // physics knock-back
};

/** Result of a strike reaching a victim. */
UENUM(BlueprintType)
enum class EStrikeResult : uint8
{
	Ignored,
	Hit,
	Blocked,
	Reversed
};

/** A wrestler's core ratings, all on a 1-100 scale. */
USTRUCT(BlueprintType)
struct FWrestlerAttributes
{
	GENERATED_BODY()

	/** Base health pool. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attributes", meta = (ClampMin = "50", ClampMax = "300"))
	float MaxHealth = 100.f;

	/** Base stamina pool. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attributes", meta = (ClampMin = "50", ClampMax = "300"))
	float MaxStamina = 100.f;

	/** Damage dealt by strikes and grapples. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attributes", meta = (ClampMin = "1", ClampMax = "100"))
	float Strength = 50.f;

	/** Walk speed and animation speed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attributes", meta = (ClampMin = "1", ClampMax = "100"))
	float Speed = 50.f;

	/** Reduces incoming damage. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attributes", meta = (ClampMin = "1", ClampMax = "100"))
	float Toughness = 50.f;

	/** Stamina recovery speed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attributes", meta = (ClampMin = "1", ClampMax = "100"))
	float Endurance = 50.f;

	/** Widens the reversal timing window. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attributes", meta = (ClampMin = "1", ClampMax = "100"))
	float Technique = 50.f;
};

namespace WrestlingMath
{
	/** Maps a 1-100 rating onto a [Min, Max] multiplier. */
	FORCEINLINE float RatingToMultiplier(float Rating, float Min, float Max)
	{
		return FMath::Lerp(Min, Max, FMath::Clamp(Rating / 100.f, 0.f, 1.f));
	}
}
