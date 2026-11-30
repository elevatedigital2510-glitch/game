#pragma once

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "Core/WrestlingTypes.h"
#include "CombatHitboxComponent.generated.h"

/**
 * A box attached to a bone.
 *  - Attack boxes (fists, feet) are only shapes: the CombatComponent sweeps them during a Hit Window.
 *  - Hurt boxes (head, torso, arms, legs) live on the "Hitbox" collision channel so sweeps can find them.
 */
UCLASS(ClassGroup = (Wrestling), meta = (BlueprintSpawnableComponent))
class STEELCROWN_API UCombatHitboxComponent : public UBoxComponent
{
	GENERATED_BODY()

public:
	UCombatHitboxComponent();

	/** Attack = deals damage, Hurt = receives damage. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hitbox")
	EHitboxRole Role = EHitboxRole::Hurt;

	/** Which body part this box represents (hurt boxes). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hitbox")
	EBodyPart BodyPart = EBodyPart::Torso;

	/** Name used by "Hit Window" anim notifies to pick which attack box is live, e.g. "HandR". */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hitbox")
	FName HitboxId = NAME_None;

	/** Call after changing Role at runtime to refresh collision settings. */
	void RefreshCollision();

protected:
	virtual void OnRegister() override;
};
