#include "Wrestler/WrestlerStatsComponent.h"

using WrestlingMath::RatingToMultiplier;

UWrestlerStatsComponent::UWrestlerStatsComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UWrestlerStatsComponent::BeginPlay()
{
	Super::BeginPlay();
	InitFromAttributes(Attributes);
}

void UWrestlerStatsComponent::InitFromAttributes(const FWrestlerAttributes& InAttributes)
{
	Attributes = InAttributes;
	Health = Attributes.MaxHealth;
	Stamina = Attributes.MaxStamina;
	Momentum = 0.f;
	bKnockoutBroadcast = false;

	BodyPartDamage.Reset();
	for (EBodyPart Part : { EBodyPart::Head, EBodyPart::Torso, EBodyPart::Arms, EBodyPart::Legs })
	{
		BodyPartDamage.Add(Part, 0.f);
		OnBodyPartDamaged.Broadcast(Part, 0.f);
	}

	OnHealthChanged.Broadcast(Health, Attributes.MaxHealth);
	OnStaminaChanged.Broadcast(Stamina, Attributes.MaxStamina);
	OnMomentumChanged.Broadcast(Momentum, MaxMomentum);
}

void UWrestlerStatsComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// Stamina refills after a short pause. Endurance speeds it up, torso damage slows it down.
	const float Now = GetWorld()->GetTimeSeconds();
	if (Stamina < Attributes.MaxStamina && Now - LastStaminaUseTime >= StaminaRegenDelay && !IsKnockedOut())
	{
		const float Rate = BaseStaminaRegenPerSecond
			* RatingToMultiplier(Attributes.Endurance, 0.7f, 1.3f)
			* (1.f - 0.4f * BodyPartFraction(EBodyPart::Torso));

		Stamina = FMath::Min(Attributes.MaxStamina, Stamina + Rate * DeltaTime);
		OnStaminaChanged.Broadcast(Stamina, Attributes.MaxStamina);
	}
}

// ---------------- Health ----------------

float UWrestlerStatsComponent::ApplyDamage(float Damage, EBodyPart BodyPart, float LimbDamage)
{
	if (IsKnockedOut() || Damage <= 0.f)
	{
		return 0.f;
	}

	// Tough wrestlers take less damage. An already-hurt body part takes extra damage.
	const float ToughnessMult = RatingToMultiplier(Attributes.Toughness, 1.2f, 0.8f);
	const float WeakSpotMult = 1.f + 0.5f * BodyPartFraction(BodyPart);
	const float FinalDamage = Damage * ToughnessMult * WeakSpotMult;

	Health = FMath::Max(0.f, Health - FinalDamage);
	OnHealthChanged.Broadcast(Health, Attributes.MaxHealth);

	if (LimbDamage > 0.f)
	{
		float& Part = BodyPartDamage.FindOrAdd(BodyPart);
		Part = FMath::Min(MaxBodyPartDamage, Part + LimbDamage * ToughnessMult);
		OnBodyPartDamaged.Broadcast(BodyPart, Part);
	}

	// Taking hits also costs a little stamina.
	DrainStamina(FinalDamage * 0.3f);

	if (IsKnockedOut() && !bKnockoutBroadcast)
	{
		bKnockoutBroadcast = true;
		OnKnockedOut.Broadcast();
	}
	return FinalDamage;
}

float UWrestlerStatsComponent::GetHealthPercent() const
{
	return Attributes.MaxHealth > 0.f ? Health / Attributes.MaxHealth : 0.f;
}

// ---------------- Stamina ----------------

bool UWrestlerStatsComponent::TryConsumeStamina(float Amount)
{
	if (Amount <= 0.f)
	{
		return true;
	}
	if (Stamina < Amount)
	{
		return false;
	}
	DrainStamina(Amount);
	return true;
}

void UWrestlerStatsComponent::DrainStamina(float Amount)
{
	if (Amount <= 0.f)
	{
		return;
	}
	Stamina = FMath::Max(0.f, Stamina - Amount);
	LastStaminaUseTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	OnStaminaChanged.Broadcast(Stamina, Attributes.MaxStamina);
}

float UWrestlerStatsComponent::GetStaminaPercent() const
{
	return Attributes.MaxStamina > 0.f ? Stamina / Attributes.MaxStamina : 0.f;
}

bool UWrestlerStatsComponent::IsExhausted() const
{
	return GetStaminaPercent() < ExhaustedThreshold;
}

// ---------------- Momentum ----------------

void UWrestlerStatsComponent::AddMomentum(float Amount)
{
	Momentum = FMath::Clamp(Momentum + Amount, 0.f, MaxMomentum);
	OnMomentumChanged.Broadcast(Momentum, MaxMomentum);
}

bool UWrestlerStatsComponent::TrySpendMomentum(float Amount)
{
	if (Amount <= 0.f)
	{
		return true;
	}
	if (Momentum < Amount)
	{
		return false;
	}
	AddMomentum(-Amount);
	return true;
}

// ---------------- Body parts ----------------

float UWrestlerStatsComponent::GetBodyPartDamage(EBodyPart BodyPart) const
{
	const float* Found = BodyPartDamage.Find(BodyPart);
	return Found ? *Found : 0.f;
}

// ---------------- Derived multipliers ----------------

float UWrestlerStatsComponent::GetStrikeDamageMultiplier() const
{
	// Strong = harder hits. Hurt arms = weaker strikes.
	return RatingToMultiplier(Attributes.Strength, 0.75f, 1.35f) * (1.f - 0.3f * BodyPartFraction(EBodyPart::Arms));
}

float UWrestlerStatsComponent::GetGrappleDamageMultiplier() const
{
	return RatingToMultiplier(Attributes.Strength, 0.8f, 1.4f) * (1.f - 0.15f * BodyPartFraction(EBodyPart::Arms));
}

float UWrestlerStatsComponent::GetMoveSpeedMultiplier() const
{
	// Fast = quicker. Hurt legs or no stamina = slower.
	const float Exhaust = IsExhausted() ? 0.7f : 1.f;
	return RatingToMultiplier(Attributes.Speed, 0.85f, 1.15f) * (1.f - 0.35f * BodyPartFraction(EBodyPart::Legs)) * Exhaust;
}

float UWrestlerStatsComponent::GetAnimPlayRateMultiplier() const
{
	const float Exhaust = IsExhausted() ? 0.85f : 1.f;
	return RatingToMultiplier(Attributes.Speed, 0.9f, 1.1f) * Exhaust;
}

float UWrestlerStatsComponent::GetReversalWindowMultiplier() const
{
	// Technical wrestlers have more time to counter. A rattled head makes it harder.
	return RatingToMultiplier(Attributes.Technique, 0.7f, 1.4f) * (1.f - 0.3f * BodyPartFraction(EBodyPart::Head));
}

float UWrestlerStatsComponent::GetDownDuration() const
{
	const float Base = FMath::Lerp(1.2f, 4.5f, 1.f - GetHealthPercent());
	return Base * (1.f + 0.5f * BodyPartFraction(EBodyPart::Head));
}
