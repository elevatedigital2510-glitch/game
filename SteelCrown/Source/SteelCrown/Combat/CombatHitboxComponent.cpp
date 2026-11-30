#include "Combat/CombatHitboxComponent.h"

UCombatHitboxComponent::UCombatHitboxComponent()
{
	PrimaryComponentTick.bCanEverTick = false;

	// Hitboxes never physically block anything and are invisible in game.
	SetCanEverAffectNavigation(false);
	CanCharacterStepUpOn = ECB_No;
	SetGenerateOverlapEvents(false);
	bHiddenInGame = true;
	InitBoxExtent(FVector(10.f));
}

void UCombatHitboxComponent::OnRegister()
{
	Super::OnRegister();
	RefreshCollision();
}

void UCombatHitboxComponent::RefreshCollision()
{
	if (Role == EHitboxRole::Hurt)
	{
		// Visible to queries on the Hitbox channel only.
		SetCollisionObjectType(ECC_Hitbox);
		SetCollisionResponseToAllChannels(ECR_Ignore);
		SetCollisionResponseToChannel(ECC_Hitbox, ECR_Overlap);
		SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		ShapeColor = FColor::Green;
	}
	else
	{
		// Attack boxes are just shapes we sweep with; they need no collision of their own.
		SetCollisionEnabled(ECollisionEnabled::NoCollision);
		ShapeColor = FColor::Red;
	}
}
