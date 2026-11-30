#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Core/WrestlingTypes.h"
#include "WrestlerStatsComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnWrestlerStatChanged, float, NewValue, float, MaxValue);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnBodyPartDamaged, EBodyPart, BodyPart, float, NewDamage);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnWrestlerKnockedOut);

/**
 * Holds every number that describes a wrestler's condition:
 * health, stamina, momentum (finisher meter) and per-body-part damage.
 * It also turns ratings + damage into multipliers that combat uses.
 */
UCLASS(ClassGroup = (Wrestling), meta = (BlueprintSpawnableComponent))
class STEELCROWN_API UWrestlerStatsComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWrestlerStatsComponent();

	/** Resets all values from a set of ratings (called when a profile is applied / a match starts). */
	UFUNCTION(BlueprintCallable, Category = "Stats")
	void InitFromAttributes(const FWrestlerAttributes& InAttributes);

	// ---------- Health ----------
	/** Applies incoming damage after toughness and limb-damage modifiers. Returns damage actually dealt. */
	UFUNCTION(BlueprintCallable, Category = "Stats|Health")
	float ApplyDamage(float Damage, EBodyPart BodyPart, float LimbDamage);

	UFUNCTION(BlueprintPure, Category = "Stats|Health") float GetHealth() const { return Health; }
	UFUNCTION(BlueprintPure, Category = "Stats|Health") float GetMaxHealth() const { return Attributes.MaxHealth; }
	UFUNCTION(BlueprintPure, Category = "Stats|Health") float GetHealthPercent() const;
	UFUNCTION(BlueprintPure, Category = "Stats|Health") bool IsKnockedOut() const { return Health <= 0.f; }

	// ---------- Stamina ----------
	/** Spends stamina only if there is enough. */
	UFUNCTION(BlueprintCallable, Category = "Stats|Stamina")
	bool TryConsumeStamina(float Amount);

	/** Removes stamina even if it goes to zero (blocking, taking hits). */
	UFUNCTION(BlueprintCallable, Category = "Stats|Stamina")
	void DrainStamina(float Amount);

	UFUNCTION(BlueprintPure, Category = "Stats|Stamina") float GetStamina() const { return Stamina; }
	UFUNCTION(BlueprintPure, Category = "Stats|Stamina") float GetMaxStamina() const { return Attributes.MaxStamina; }
	UFUNCTION(BlueprintPure, Category = "Stats|Stamina") float GetStaminaPercent() const;
	UFUNCTION(BlueprintPure, Category = "Stats|Stamina") bool IsExhausted() const;

	// ---------- Momentum ----------
	UFUNCTION(BlueprintCallable, Category = "Stats|Momentum")
	void AddMomentum(float Amount);

	UFUNCTION(BlueprintCallable, Category = "Stats|Momentum")
	bool TrySpendMomentum(float Amount);

	UFUNCTION(BlueprintPure, Category = "Stats|Momentum") float GetMomentum() const { return Momentum; }
	UFUNCTION(BlueprintPure, Category = "Stats|Momentum") float GetMaxMomentum() const { return MaxMomentum; }

	// ---------- Body parts ----------
	/** 0 = healthy, 100 = badly hurt. */
	UFUNCTION(BlueprintPure, Category = "Stats|BodyParts")
	float GetBodyPartDamage(EBodyPart BodyPart) const;

	// ---------- Derived multipliers used by combat ----------
	UFUNCTION(BlueprintPure, Category = "Stats|Derived") float GetStrikeDamageMultiplier() const;
	UFUNCTION(BlueprintPure, Category = "Stats|Derived") float GetGrappleDamageMultiplier() const;
	UFUNCTION(BlueprintPure, Category = "Stats|Derived") float GetMoveSpeedMultiplier() const;
	UFUNCTION(BlueprintPure, Category = "Stats|Derived") float GetAnimPlayRateMultiplier() const;
	UFUNCTION(BlueprintPure, Category = "Stats|Derived") float GetReversalWindowMultiplier() const;
	/** Seconds to stay on the mat after a knockdown. Longer when hurt. */
	UFUNCTION(BlueprintPure, Category = "Stats|Derived") float GetDownDuration() const;

	UFUNCTION(BlueprintPure, Category = "Stats")
	const FWrestlerAttributes& GetAttributes() const { return Attributes; }

	// ---------- Events (UI and game mode listen to these) ----------
	UPROPERTY(BlueprintAssignable, Category = "Stats|Events") FOnWrestlerStatChanged OnHealthChanged;
	UPROPERTY(BlueprintAssignable, Category = "Stats|Events") FOnWrestlerStatChanged OnStaminaChanged;
	UPROPERTY(BlueprintAssignable, Category = "Stats|Events") FOnWrestlerStatChanged OnMomentumChanged;
	UPROPERTY(BlueprintAssignable, Category = "Stats|Events") FOnBodyPartDamaged OnBodyPartDamaged;
	UPROPERTY(BlueprintAssignable, Category = "Stats|Events") FOnWrestlerKnockedOut OnKnockedOut;

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Default ratings (overridden by a Wrestler Profile). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stats")
	FWrestlerAttributes Attributes;

	UPROPERTY(EditAnywhere, Category = "Stats|Tuning")
	float BaseStaminaRegenPerSecond = 14.f;

	/** Seconds after spending stamina before it starts refilling. */
	UPROPERTY(EditAnywhere, Category = "Stats|Tuning")
	float StaminaRegenDelay = 0.9f;

	/** Below this fraction of stamina the wrestler is "exhausted" (slower). */
	UPROPERTY(EditAnywhere, Category = "Stats|Tuning", meta = (ClampMin = "0", ClampMax = "1"))
	float ExhaustedThreshold = 0.15f;

	UPROPERTY(EditAnywhere, Category = "Stats|Tuning")
	float MaxMomentum = 100.f;

	UPROPERTY(EditAnywhere, Category = "Stats|Tuning")
	float MaxBodyPartDamage = 100.f;

private:
	UPROPERTY(VisibleInstanceOnly, Category = "Stats|Runtime") float Health = 100.f;
	UPROPERTY(VisibleInstanceOnly, Category = "Stats|Runtime") float Stamina = 100.f;
	UPROPERTY(VisibleInstanceOnly, Category = "Stats|Runtime") float Momentum = 0.f;
	UPROPERTY(VisibleInstanceOnly, Category = "Stats|Runtime") TMap<EBodyPart, float> BodyPartDamage;

	float LastStaminaUseTime = -100.f;
	bool bKnockoutBroadcast = false;

	float BodyPartFraction(EBodyPart Part) const { return GetBodyPartDamage(Part) / MaxBodyPartDamage; }
};
