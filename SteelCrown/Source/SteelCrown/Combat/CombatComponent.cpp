#include "Combat/CombatComponent.h"

#include "Combat/CombatHitboxComponent.h"
#include "Combat/MoveData.h"
#include "Wrestler/WrestlerCharacter.h"
#include "Wrestler/WrestlerStatsComponent.h"
#include "SteelCrown.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

UCombatComponent::UCombatComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UCombatComponent::BeginPlay()
{
	Super::BeginPlay();

	OwnerWrestler = Cast<AWrestlerCharacter>(GetOwner());
	if (!OwnerWrestler)
	{
		UE_LOG(LogSteelCrown, Error, TEXT("CombatComponent must be on an AWrestlerCharacter (owner: %s)"), *GetNameSafe(GetOwner()));
		SetComponentTickEnabled(false);
		return;
	}
	Stats = OwnerWrestler->GetStatsComponent();

	// Collect every attack box on the wrestler (C++ defaults + any added in Blueprint).
	TArray<UCombatHitboxComponent*> Boxes;
	OwnerWrestler->GetComponents(Boxes);
	for (UCombatHitboxComponent* Box : Boxes)
	{
		if (Box && Box->Role == EHitboxRole::Attack)
		{
			AttackHitboxes.Add(Box);
		}
	}
}

float UCombatComponent::Now() const
{
	return GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
}

void UCombatComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!OwnerWrestler)
	{
		return;
	}

	if (CurrentMove && ActiveHitboxIds.Num() > 0)
	{
		DetectHits();
	}

	// Re-enter guard if the block button is still held after a stun / move.
	if (bBlockHeld && OwnerWrestler->GetWrestlerState() == EWrestlerState::Idle)
	{
		OwnerWrestler->SetWrestlerState(EWrestlerState::Blocking);
	}

	// Run an input that was pressed slightly too early.
	if (BufferedInput != ECombatInput::None && OwnerWrestler->CanAct())
	{
		const ECombatInput Input = BufferedInput;
		BufferedInput = ECombatInput::None;
		if (Now() - BufferedInputTime <= InputBufferTime)
		{
			HandleCombatInput(Input);
		}
	}
}

// ====================================================================== Commands

bool UCombatComponent::HandleCombatInput(ECombatInput Input)
{
	if (!OwnerWrestler || !Stats || Input == ECombatInput::None)
	{
		return false;
	}
	const EWrestlerState State = OwnerWrestler->GetWrestlerState();
	if (State == EWrestlerState::KnockedOut)
	{
		return false;
	}

	if (Input == ECombatInput::Reversal)
	{
		AttemptReversal();
		return true;
	}

	// Combo: chain into the follow-up while the combo window is open.
	if (bComboWindowOpen && CurrentMove && State == EWrestlerState::Attacking)
	{
		if (const TObjectPtr<UMoveData>* FollowUp = CurrentMove->ComboFollowUps.Find(Input))
		{
			if (*FollowUp)
			{
				AWrestlerCharacter* Target = CurrentTarget.IsValid() ? CurrentTarget.Get() : FindBestTarget(TargetSearchRadius);
				const int32 NextCombo = ComboCount + 1;
				if (TryPerformMove(*FollowUp, Target))
				{
					ComboCount = NextCombo;
					return true;
				}
			}
		}
	}

	if (!OwnerWrestler->CanAct())
	{
		BufferedInput = Input;
		BufferedInputTime = Now();
		return false;
	}

	AWrestlerCharacter* Target = FindBestTarget(TargetSearchRadius);
	if (TryPerformMove(SelectMoveForInput(Input, Target), Target))
	{
		ComboCount = 1;
		return true;
	}
	return false;
}

void UCombatComponent::SetBlocking(bool bWantsToBlock)
{
	bBlockHeld = bWantsToBlock;
	if (!OwnerWrestler)
	{
		return;
	}
	const EWrestlerState State = OwnerWrestler->GetWrestlerState();
	if (bWantsToBlock && State == EWrestlerState::Idle)
	{
		OwnerWrestler->SetWrestlerState(EWrestlerState::Blocking);
	}
	else if (!bWantsToBlock && State == EWrestlerState::Blocking)
	{
		OwnerWrestler->SetWrestlerState(EWrestlerState::Idle);
	}
}

void UCombatComponent::InterruptCurrentAction()
{
	if (!OwnerWrestler)
	{
		return;
	}
	++MoveInstanceId; // invalidates pending montage-ended callbacks

	const EWrestlerState State = OwnerWrestler->GetWrestlerState();
	AWrestlerCharacter* Victim = CurrentTarget.Get();

	ClearMoveState();
	ComboCount = 0;
	BufferedInput = ECombatInput::None;
	StrikeReversalArmedUntil = -1.f;

	// We were throwing someone: let them go.
	if (State == EWrestlerState::Grappling && Victim)
	{
		OwnerWrestler->SetIgnoreCollisionWith(Victim, false);
		UCombatComponent* VictimCombat = Victim->GetCombatComponent();
		if (VictimCombat && VictimCombat->GetGrappleAttacker() == OwnerWrestler)
		{
			VictimCombat->ReleaseFromGrapple();
		}
	}

	// We were being thrown: cancel the attacker's move too.
	if (State == EWrestlerState::BeingGrappled)
	{
		AWrestlerCharacter* Attacker = GrappleAttacker.Get();
		ClearGrappledState(); // clear first so the attacker does not call back into us
		if (Attacker && Attacker->GetCombatComponent())
		{
			Attacker->GetCombatComponent()->InterruptCurrentAction();
		}
	}

	OwnerWrestler->StopAllMontages(0.15f);

	if (State == EWrestlerState::Attacking || State == EWrestlerState::Grappling || State == EWrestlerState::Reversing
		|| State == EWrestlerState::BeingGrappled || State == EWrestlerState::Blocking)
	{
		OwnerWrestler->SetWrestlerState(EWrestlerState::Idle);
	}
}

// ====================================================================== Move selection

UMoveData* UCombatComponent::SelectMoveForInput(ECombatInput Input, AWrestlerCharacter* Target) const
{
	UMoveSet* MoveSet = OwnerWrestler ? OwnerWrestler->GetMoveSet() : nullptr;
	if (!MoveSet)
	{
		return nullptr;
	}
	const bool bTargetDown = Target && Target->GetWrestlerState() == EWrestlerState::Down;

	if (Input == ECombatInput::LightStrike)
	{
		return (bTargetDown && MoveSet->GroundStrike) ? MoveSet->GroundStrike.Get() : MoveSet->LightStrike.Get();
	}
	if (Input == ECombatInput::HeavyStrike)
	{
		return (bTargetDown && MoveSet->GroundStrike) ? MoveSet->GroundStrike.Get() : MoveSet->HeavyStrike.Get();
	}
	if (Input == ECombatInput::Grapple)
	{
		if (!Target)
		{
			return nullptr;
		}
		if (bTargetDown)
		{
			return MoveSet->GroundGrapple;
		}
		// Are we standing behind the target?
		const FVector TargetToMe = (OwnerWrestler->GetActorLocation() - Target->GetActorLocation()).GetSafeNormal2D();
		const bool bBehind = FVector::DotProduct(Target->GetActorForwardVector(), TargetToMe) < -0.3f;
		return (bBehind && MoveSet->RearGrapple) ? MoveSet->RearGrapple.Get() : MoveSet->FrontGrapple.Get();
	}
	if (Input == ECombatInput::Finisher)
	{
		// Full meter = finisher, otherwise a signature if we have enough.
		if (MoveSet->Finisher && Stats->GetMomentum() >= MoveSet->Finisher->MomentumCost)
		{
			return MoveSet->Finisher;
		}
		if (MoveSet->Signature && Stats->GetMomentum() >= MoveSet->Signature->MomentumCost)
		{
			return MoveSet->Signature;
		}
	}
	return nullptr;
}

bool UCombatComponent::CanGrappleTarget(const UMoveData* Move, const AWrestlerCharacter* Target) const
{
	if (!Move || !Target || Target == OwnerWrestler || !Target->GetCombatComponent())
	{
		return false;
	}
	const EWrestlerState TargetState = Target->GetWrestlerState();
	if (TargetState == EWrestlerState::KnockedOut || TargetState == EWrestlerState::Ragdoll
		|| TargetState == EWrestlerState::BeingGrappled || TargetState == EWrestlerState::Grappling
		|| TargetState == EWrestlerState::GettingUp)
	{
		return false;
	}
	if (Move->bRequiresDownedTarget != (TargetState == EWrestlerState::Down))
	{
		return false;
	}
	return FVector::Dist2D(OwnerWrestler->GetActorLocation(), Target->GetActorLocation()) <= Move->Range;
}

bool UCombatComponent::TryPerformMove(UMoveData* Move, AWrestlerCharacter* Target)
{
	if (!Move)
	{
		return false;
	}
	if (Move->bIsPairedMove)
	{
		if (!CanGrappleTarget(Move, Target))
		{
			return false;
		}
	}
	else if (Move->bRequiresDownedTarget && !(Target && Target->IsGrounded()))
	{
		return false;
	}

	if (Stats->GetMomentum() < Move->MomentumCost || !Stats->TryConsumeStamina(Move->StaminaCost))
	{
		return false;
	}
	Stats->TrySpendMomentum(Move->MomentumCost);

	OnMoveStarted.Broadcast(Move, Target);
	if (Move->Category == EMoveCategory::Finisher)
	{
		OnFinisherStarted.Broadcast(OwnerWrestler, Target, Move);
	}

	if (Move->bIsPairedMove)
	{
		StartGrapple(Move, Target);
	}
	else
	{
		StartStrike(Move, Target);
	}
	return true;
}

// ====================================================================== Strikes

void UCombatComponent::StartStrike(UMoveData* Move, AWrestlerCharacter* Target)
{
	++MoveInstanceId;
	ClearMoveState();
	CurrentMove = Move;
	CurrentTarget = Target;

	FaceTarget(Target);
	OwnerWrestler->SetWrestlerState(EWrestlerState::Attacking);
	PlayActionMontage(Move->AttackerMontage, Move->PlayRate * Stats->GetAnimPlayRateMultiplier());
}

void UCombatComponent::BeginHitWindow(FName HitboxId)
{
	if (!CurrentMove || !OwnerWrestler || OwnerWrestler->GetWrestlerState() != EWrestlerState::Attacking)
	{
		return;
	}
	ActiveHitboxIds.AddUnique(HitboxId);
	PreviousHitboxLocations.Remove(HitboxId); // first sweep starts where the box is now
}

void UCombatComponent::EndHitWindow(FName HitboxId)
{
	ActiveHitboxIds.Remove(HitboxId);
	PreviousHitboxLocations.Remove(HitboxId);
}

void UCombatComponent::OpenComboWindow()
{
	if (CurrentMove && OwnerWrestler && OwnerWrestler->GetWrestlerState() == EWrestlerState::Attacking)
	{
		bComboWindowOpen = true;
	}
}

void UCombatComponent::CloseComboWindow()
{
	bComboWindowOpen = false;
}

void UCombatComponent::DetectHits()
{
	UWorld* World = GetWorld();
	const int32 InstanceAtStart = MoveInstanceId;

	for (UCombatHitboxComponent* Box : AttackHitboxes)
	{
		if (!Box || !ActiveHitboxIds.Contains(Box->HitboxId))
		{
			continue;
		}

		// Sweep from last frame's position to this frame's so fast punches can't pass through.
		const FVector Current = Box->GetComponentLocation();
		const FVector* PreviousPtr = PreviousHitboxLocations.Find(Box->HitboxId);
		const FVector Previous = PreviousPtr ? *PreviousPtr : Current;
		PreviousHitboxLocations.Add(Box->HitboxId, Current);

		FCollisionQueryParams Params(SCENE_QUERY_STAT(WrestlerStrikeSweep), false, OwnerWrestler);
		TArray<FHitResult> Hits;
		World->SweepMultiByChannel(Hits, Previous, Current, Box->GetComponentQuat(), ECC_Hitbox,
			FCollisionShape::MakeBox(Box->GetScaledBoxExtent()), Params);

		if (bDrawDebugHitboxes)
		{
			DrawDebugBox(World, Current, Box->GetScaledBoxExtent(), Box->GetComponentQuat(), Hits.Num() > 0 ? FColor::Yellow : FColor::Red, false, 0.1f, 0, 1.f);
		}

		for (const FHitResult& Hit : Hits)
		{
			const UCombatHitboxComponent* HurtBox = Cast<UCombatHitboxComponent>(Hit.GetComponent());
			if (!HurtBox || HurtBox->Role != EHitboxRole::Hurt)
			{
				continue;
			}
			AWrestlerCharacter* Victim = Cast<AWrestlerCharacter>(HurtBox->GetOwner());
			if (!Victim || Victim == OwnerWrestler)
			{
				continue;
			}
			if (OwnerWrestler->TeamId >= 0 && Victim->TeamId == OwnerWrestler->TeamId)
			{
				continue; // no friendly fire
			}
			const TWeakObjectPtr<AActor> VictimKey(Victim);
			if (ActorsHitThisMove.Contains(VictimKey))
			{
				continue; // one hit per victim per move
			}
			ActorsHitThisMove.Add(VictimKey);
			ResolveStrikeHit(Victim, HurtBox->BodyPart);

			// The hit may have been reversed, which cancels our move.
			if (MoveInstanceId != InstanceAtStart || !CurrentMove)
			{
				return;
			}
		}
	}
}

void UCombatComponent::ResolveStrikeHit(AWrestlerCharacter* Victim, EBodyPart HitPart)
{
	UCombatComponent* VictimCombat = Victim ? Victim->GetCombatComponent() : nullptr;
	UMoveData* Move = CurrentMove; // keep a copy: a reversal clears CurrentMove
	if (!VictimCombat || !Move)
	{
		return;
	}

	const float Damage = Move->Damage * Stats->GetStrikeDamageMultiplier();
	const EStrikeResult Result = VictimCombat->ReceiveStrike(OwnerWrestler, Move, HitPart, Damage);

	if (Result == EStrikeResult::Hit)
	{
		Stats->AddMomentum(Move->MomentumGain);
		OnHitLanded.Broadcast(Victim, Move, Damage);
		if (Move->Category == EMoveCategory::Finisher)
		{
			OnFinisherImpact.Broadcast(OwnerWrestler, Victim, Move);
		}
		if (Move->bTriggerSlowMotion)
		{
			TriggerSlowMotion(Move->SlowMotionScale, Move->SlowMotionDuration);
		}
	}
	else if (Result == EStrikeResult::Blocked)
	{
		Stats->AddMomentum(Move->MomentumGain * 0.25f);
	}
}

EStrikeResult UCombatComponent::ReceiveStrike(AWrestlerCharacter* Attacker, UMoveData* Move, EBodyPart HitPart, float Damage)
{
	if (!OwnerWrestler || !Stats || !Move || !Attacker)
	{
		return EStrikeResult::Ignored;
	}
	const EWrestlerState State = OwnerWrestler->GetWrestlerState();
	if (State == EWrestlerState::KnockedOut || State == EWrestlerState::Ragdoll)
	{
		return EStrikeResult::Ignored;
	}

	// 1) Reversal: we pressed Reversal just before the hit arrived.
	if (Move->bCanBeReversed && IsStrikeReversalArmed() && (State == EWrestlerState::Idle || State == EWrestlerState::Blocking))
	{
		PerformStrikeReversal(Attacker);
		return EStrikeResult::Reversed;
	}

	// 2) Block: only works if we are facing the attacker.
	if (Move->bCanBeBlocked && State == EWrestlerState::Blocking)
	{
		const FVector ToAttacker = (Attacker->GetActorLocation() - OwnerWrestler->GetActorLocation()).GetSafeNormal2D();
		if (FVector::DotProduct(OwnerWrestler->GetActorForwardVector(), ToAttacker) > 0.3f)
		{
			Stats->ApplyDamage(Damage * BlockDamageMultiplier, HitPart, 0.f);
			Stats->DrainStamina(BlockStaminaCost);

			if (Stats->IsKnockedOut())
			{
				OwnerWrestler->EnterKnockedOutState(-ToAttacker * Move->KnockbackImpulse);
			}
			else if (Stats->GetStamina() <= 0.f)
			{
				// Guard break: out of stamina.
				ApplyHitReaction(EHitReaction::Stagger, Move->StunDuration * 2.f, Attacker, 0.f, HitPart);
			}
			else if (UMoveSet* MoveSet = OwnerWrestler->GetMoveSet())
			{
				OwnerWrestler->PlayReactionMontage(MoveSet->BlockImpactMontage);
			}
			return EStrikeResult::Blocked;
		}
	}

	// 3) Clean hit.
	Stats->ApplyDamage(Damage, HitPart, Move->BodyPartDamage);

	const FVector PushDir = (OwnerWrestler->GetActorLocation() - Attacker->GetActorLocation()).GetSafeNormal2D();
	if (Stats->IsKnockedOut())
	{
		OwnerWrestler->EnterKnockedOutState(PushDir * Move->KnockbackImpulse + FVector::UpVector * Move->KnockbackImpulse * 0.25f);
		return EStrikeResult::Hit;
	}
	if (OwnerWrestler->IsGrounded())
	{
		return EStrikeResult::Hit; // already on the mat: damage only
	}
	ApplyHitReaction(Move->HitReaction, Move->StunDuration, Attacker, Move->KnockbackImpulse, HitPart);
	return EStrikeResult::Hit;
}

void UCombatComponent::ApplyHitReaction(EHitReaction Reaction, float StunDuration, AActor* Source, float Knockback, EBodyPart HitPart)
{
	if (!OwnerWrestler)
	{
		return;
	}
	InterruptCurrentAction();
	UMoveSet* MoveSet = OwnerWrestler->GetMoveSet();

	// A badly hurt head turns small hits into big staggers.
	if (Reaction == EHitReaction::Flinch && HitPart == EBodyPart::Head && Stats->GetBodyPartDamage(EBodyPart::Head) >= DazedHeadDamageThreshold)
	{
		Reaction = EHitReaction::Stagger;
	}

	switch (Reaction)
	{
	case EHitReaction::Flinch:
		OwnerWrestler->ApplyStun(StunDuration, MoveSet ? MoveSet->HitReactions.FindRef(HitPart).Get() : nullptr);
		break;

	case EHitReaction::Stagger:
		OwnerWrestler->ApplyStun(StunDuration * 1.75f, MoveSet ? MoveSet->StaggerMontage.Get() : nullptr);
		break;

	case EHitReaction::Knockdown:
		OwnerWrestler->KnockDown(true);
		break;

	case EHitReaction::Ragdoll:
	{
		const FVector Dir = Source
			? (OwnerWrestler->GetActorLocation() - Source->GetActorLocation()).GetSafeNormal2D()
			: -OwnerWrestler->GetActorForwardVector();
		OwnerWrestler->EnableRagdoll(Dir * Knockback + FVector::UpVector * Knockback * 0.3f, Stats->GetDownDuration());
		break;
	}
	}
}

// ====================================================================== Grapples (paired animations)

void UCombatComponent::StartGrapple(UMoveData* Move, AWrestlerCharacter* Target)
{
	++MoveInstanceId;
	ClearMoveState();
	CurrentMove = Move;
	CurrentTarget = Target;

	UCombatComponent* VictimCombat = Target->GetCombatComponent();

	FaceTarget(Target);
	OwnerWrestler->SetWrestlerState(EWrestlerState::Grappling);
	OwnerWrestler->SetIgnoreCollisionWith(Target, true);

	// Both montages must play at the same speed to stay in sync.
	const float Rate = FMath::Max(0.1f, Move->PlayRate * Stats->GetAnimPlayRateMultiplier());
	VictimCombat->BeginBeingGrappled(OwnerWrestler, Move, Rate);

	// Snap the victim to the exact spot the paired animation was authored for.
	const FVector VictimLocation = OwnerWrestler->GetActorTransform().TransformPosition(Move->VictimOffset);
	const FRotator VictimRotation(0.f, OwnerWrestler->GetActorRotation().Yaw + Move->VictimYawOffset, 0.f);
	Target->SetActorLocationAndRotation(VictimLocation, VictimRotation, false, nullptr, ETeleportType::TeleportPhysics);

	PlayActionMontage(Move->AttackerMontage, Rate);
}

void UCombatComponent::BeginBeingGrappled(AWrestlerCharacter* Attacker, UMoveData* Move, float PlayRate)
{
	if (!OwnerWrestler || !Move)
	{
		return;
	}
	InterruptCurrentAction();

	GrappleAttacker = Attacker;
	OwnerWrestler->SetWrestlerState(EWrestlerState::BeingGrappled);
	OwnerWrestler->PlayReactionMontage(Move->VictimMontage, PlayRate);

	// Open the reversal window: press Reversal now to escape.
	if (Move->bCanBeReversed && Move->ReversalWindow > 0.f)
	{
		bGrappleReversalOpen = true;
		GetWorld()->GetTimerManager().SetTimer(GrappleReversalTimer, this, &UCombatComponent::CloseGrappleReversalWindow,
			Move->ReversalWindow * Stats->GetReversalWindowMultiplier(), false);
	}
}

void UCombatComponent::CloseGrappleReversalWindow()
{
	bGrappleReversalOpen = false;
	GetWorld()->GetTimerManager().ClearTimer(GrappleReversalTimer);
}

void UCombatComponent::OnMoveImpact()
{
	if (!CurrentMove || bImpactApplied)
	{
		return;
	}
	if (CurrentMove->bIsPairedMove)
	{
		ApplyGrappleImpact();
		return;
	}

	// Strike fallback: a simple range + facing check for strikes that use "Move Impact" instead of a Hit Window.
	if (ActorsHitThisMove.Num() > 0)
	{
		return;
	}
	bImpactApplied = true;
	AWrestlerCharacter* Target = CurrentTarget.Get();
	if (!Target)
	{
		return;
	}
	const FVector ToTarget = Target->GetActorLocation() - OwnerWrestler->GetActorLocation();
	if (ToTarget.Size2D() <= CurrentMove->Range && FVector::DotProduct(OwnerWrestler->GetActorForwardVector(), ToTarget.GetSafeNormal2D()) > 0.5f)
	{
		ActorsHitThisMove.Add(TWeakObjectPtr<AActor>(Target));
		ResolveStrikeHit(Target, CurrentMove->TargetBodyPart);
	}
}

void UCombatComponent::ApplyGrappleImpact()
{
	bImpactApplied = true;

	AWrestlerCharacter* Victim = CurrentTarget.Get();
	UCombatComponent* VictimCombat = Victim ? Victim->GetCombatComponent() : nullptr;
	UMoveData* Move = CurrentMove;
	if (!Move || !VictimCombat || VictimCombat->GetGrappleAttacker() != OwnerWrestler)
	{
		return; // victim escaped or was interrupted
	}

	const float Damage = Move->Damage * Stats->GetGrappleDamageMultiplier();
	VictimCombat->ReceiveGrappleImpact(OwnerWrestler, Move, Damage);
	Stats->AddMomentum(Move->MomentumGain);
	OnHitLanded.Broadcast(Victim, Move, Damage);

	if (Move->Category == EMoveCategory::Finisher)
	{
		OnFinisherImpact.Broadcast(OwnerWrestler, Victim, Move);
	}
	if (Move->bTriggerSlowMotion)
	{
		TriggerSlowMotion(Move->SlowMotionScale, Move->SlowMotionDuration);
	}
}

void UCombatComponent::ReceiveGrappleImpact(AWrestlerCharacter* Attacker, UMoveData* Move, float Damage)
{
	if (!Stats || !Move)
	{
		return;
	}
	CloseGrappleReversalWindow();
	Stats->ApplyDamage(Damage, Move->TargetBodyPart, Move->BodyPartDamage);
	// A knockout is resolved in EndBeingGrappled, once the throw animation has finished.
}

void UCombatComponent::EndBeingGrappled(AWrestlerCharacter* Attacker, UMoveData* Move)
{
	if (!OwnerWrestler || !Move || GrappleAttacker.Get() != Attacker)
	{
		return;
	}
	ClearGrappledState();
	if (OwnerWrestler->GetWrestlerState() != EWrestlerState::BeingGrappled)
	{
		return;
	}

	const FVector Push = Attacker ? Attacker->GetActorForwardVector() * Move->KnockbackImpulse : FVector::ZeroVector;
	if (Stats->IsKnockedOut())
	{
		OwnerWrestler->EnterKnockedOutState(Push);
		return;
	}

	switch (Move->HitReaction)
	{
	case EHitReaction::Flinch:
	case EHitReaction::Stagger:
		OwnerWrestler->ApplyStun(Move->StunDuration, nullptr);
		break;
	case EHitReaction::Knockdown:
		OwnerWrestler->KnockDown(false); // the victim montage already ended on the mat
		break;
	case EHitReaction::Ragdoll:
		OwnerWrestler->EnableRagdoll(Push, Stats->GetDownDuration());
		break;
	}
}

void UCombatComponent::ReleaseFromGrapple()
{
	ClearGrappledState();
	if (!OwnerWrestler)
	{
		return;
	}
	OwnerWrestler->StopAllMontages(0.2f);
	if (OwnerWrestler->GetWrestlerState() == EWrestlerState::BeingGrappled)
	{
		OwnerWrestler->SetWrestlerState(EWrestlerState::Idle);
	}
}

// ====================================================================== Reversals

bool UCombatComponent::IsStrikeReversalArmed() const
{
	return Now() <= StrikeReversalArmedUntil;
}

void UCombatComponent::AttemptReversal()
{
	const float Time = Now();
	if (Time < ReversalLockedUntil)
	{
		return; // still recovering from the last attempt
	}
	ReversalLockedUntil = Time + ReversalLockout;

	const EWrestlerState State = OwnerWrestler->GetWrestlerState();
	if (State == EWrestlerState::BeingGrappled)
	{
		if (bGrappleReversalOpen && GrappleAttacker.IsValid())
		{
			PerformGrappleReversal(GrappleAttacker.Get());
		}
		return;
	}

	if (State == EWrestlerState::Idle || State == EWrestlerState::Blocking)
	{
		// Arm a short window: a strike landing inside it gets reversed.
		StrikeReversalArmedUntil = Time + StrikeReversalWindow * Stats->GetReversalWindowMultiplier();
	}
}

void UCombatComponent::PerformStrikeReversal(AWrestlerCharacter* Attacker)
{
	InterruptCurrentAction();
	ReversalLockedUntil = -1.f; // a successful reversal lets you try again right away

	FaceTarget(Attacker);
	OwnerWrestler->SetWrestlerState(EWrestlerState::Reversing);
	Stats->AddMomentum(ReversalMomentumGain);

	if (UCombatComponent* AttackerCombat = Attacker->GetCombatComponent())
	{
		AttackerCombat->ApplyHitReaction(EHitReaction::Stagger, ReversedStrikeStun, OwnerWrestler, 0.f, EBodyPart::Torso);
	}

	OnReversal.Broadcast(OwnerWrestler, Attacker);

	UMoveSet* MoveSet = OwnerWrestler->GetMoveSet();
	PlayActionMontage(MoveSet ? MoveSet->StrikeReversalMontage.Get() : nullptr, Stats->GetAnimPlayRateMultiplier());
}

void UCombatComponent::PerformGrappleReversal(AWrestlerCharacter* Attacker)
{
	ReversalLockedUntil = -1.f;

	// Stop being the victim first, then cancel the attacker's throw.
	ClearGrappledState();
	UCombatComponent* AttackerCombat = Attacker->GetCombatComponent();
	if (AttackerCombat)
	{
		AttackerCombat->InterruptCurrentAction();
	}
	OwnerWrestler->StopAllMontages(0.1f);
	OwnerWrestler->SetWrestlerState(EWrestlerState::Idle);
	Stats->AddMomentum(ReversalMomentumGain);
	OnReversal.Broadcast(OwnerWrestler, Attacker);

	// Counter with our own paired move if we have one (it skips the range and stamina checks).
	UMoveSet* MoveSet = OwnerWrestler->GetMoveSet();
	UMoveData* Counter = MoveSet ? MoveSet->GrappleReversal.Get() : nullptr;
	if (Counter && Counter->bIsPairedMove && AttackerCombat)
	{
		StartGrapple(Counter, Attacker);
		return;
	}

	// Otherwise shove them off.
	if (AttackerCombat)
	{
		AttackerCombat->ApplyHitReaction(EHitReaction::Stagger, ReversedStrikeStun, OwnerWrestler, 0.f, EBodyPart::Torso);
	}
	++MoveInstanceId;
	OwnerWrestler->SetWrestlerState(EWrestlerState::Reversing);
	PlayActionMontage(MoveSet ? MoveSet->StrikeReversalMontage.Get() : nullptr, Stats->GetAnimPlayRateMultiplier());
}

// ====================================================================== Montage plumbing

float UCombatComponent::PlayActionMontage(UAnimMontage* Montage, float PlayRate)
{
	USkeletalMeshComponent* Mesh = OwnerWrestler->GetMesh();
	UAnimInstance* Anim = Mesh ? Mesh->GetAnimInstance() : nullptr;
	const float Rate = FMath::Max(0.1f, PlayRate);

	float Length = 0.f;
	if (Anim && Montage)
	{
		Length = Anim->Montage_Play(Montage, Rate);
		if (Length > 0.f)
		{
			// Pass the instance id so a callback from an older montage is ignored.
			FOnMontageEnded EndDelegate;
			EndDelegate.BindUObject(this, &UCombatComponent::HandleActionMontageEnded, MoveInstanceId);
			Anim->Montage_SetEndDelegate(EndDelegate, Montage);
		}
	}

	if (Length <= 0.f)
	{
		// No animation assigned yet: resolve the action instantly so the game never gets stuck.
		UE_LOG(LogSteelCrown, Verbose, TEXT("%s: action has no montage, resolving instantly."), *GetNameSafe(OwnerWrestler));
		FinishCurrentAction();
		return 0.f;
	}
	return Length / Rate;
}

void UCombatComponent::HandleActionMontageEnded(UAnimMontage* Montage, bool bInterrupted, int32 InstanceId)
{
	if (InstanceId == MoveInstanceId)
	{
		FinishCurrentAction();
	}
}

void UCombatComponent::FinishCurrentAction()
{
	if (!OwnerWrestler)
	{
		return;
	}
	const EWrestlerState State = OwnerWrestler->GetWrestlerState();
	UMoveData* Move = CurrentMove;
	AWrestlerCharacter* Victim = CurrentTarget.Get();

	if (State == EWrestlerState::Grappling && Move && Move->bIsPairedMove)
	{
		if (!bImpactApplied)
		{
			ApplyGrappleImpact(); // no "Move Impact" notify on the montage: apply at the end
		}
		if (Victim)
		{
			OwnerWrestler->SetIgnoreCollisionWith(Victim, false);
			if (UCombatComponent* VictimCombat = Victim->GetCombatComponent())
			{
				VictimCombat->EndBeingGrappled(OwnerWrestler, Move);
			}
		}
	}

	ClearMoveState();
	ComboCount = 0;

	if (State == EWrestlerState::Attacking || State == EWrestlerState::Grappling || State == EWrestlerState::Reversing)
	{
		OwnerWrestler->SetWrestlerState(EWrestlerState::Idle);
	}
}

void UCombatComponent::ClearMoveState()
{
	CurrentMove = nullptr;
	CurrentTarget = nullptr;
	ActiveHitboxIds.Reset();
	PreviousHitboxLocations.Reset();
	ActorsHitThisMove.Reset();
	bComboWindowOpen = false;
	bImpactApplied = false;
}

void UCombatComponent::ClearGrappledState()
{
	GrappleAttacker = nullptr;
	bGrappleReversalOpen = false;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(GrappleReversalTimer);
	}
}

// ====================================================================== Helpers

AWrestlerCharacter* UCombatComponent::FindBestTarget(float MaxRange) const
{
	if (!OwnerWrestler)
	{
		return nullptr;
	}
	const FVector MyLocation = OwnerWrestler->GetActorLocation();
	const FVector Forward = OwnerWrestler->GetActorForwardVector();

	AWrestlerCharacter* Best = nullptr;
	float BestScore = TNumericLimits<float>::Max();

	for (TActorIterator<AWrestlerCharacter> It(GetWorld()); It; ++It)
	{
		AWrestlerCharacter* Other = *It;
		if (!Other || Other == OwnerWrestler || Other->GetWrestlerState() == EWrestlerState::KnockedOut)
		{
			continue;
		}
		if (OwnerWrestler->TeamId >= 0 && Other->TeamId == OwnerWrestler->TeamId)
		{
			continue;
		}
		const FVector ToOther = Other->GetActorLocation() - MyLocation;
		const float Distance = ToOther.Size2D();
		if (Distance > MaxRange)
		{
			continue;
		}
		// Prefer opponents that are close AND in front of us.
		const float Facing = FVector::DotProduct(Forward, ToOther.GetSafeNormal2D()); // 1 = in front, -1 = behind
		const float Score = Distance * (2.f - Facing);
		if (Score < BestScore)
		{
			BestScore = Score;
			Best = Other;
		}
	}
	return Best;
}

void UCombatComponent::FaceTarget(const AActor* Target)
{
	if (!Target || !OwnerWrestler)
	{
		return;
	}
	const FVector ToTarget = Target->GetActorLocation() - OwnerWrestler->GetActorLocation();
	if (ToTarget.SizeSquared2D() < 1.f || ToTarget.Size2D() > AutoFaceDistance)
	{
		return;
	}
	OwnerWrestler->SetActorRotation(FRotator(0.f, ToTarget.Rotation().Yaw, 0.f));
}

void UCombatComponent::TriggerSlowMotion(float Scale, float RealSeconds)
{
	UGameplayStatics::SetGlobalTimeDilation(this, Scale);
	// Timers run on game time, which is now slowed, so convert real seconds into game seconds.
	GetWorld()->GetTimerManager().SetTimer(SlowMotionTimer, this, &UCombatComponent::ClearSlowMotion, RealSeconds * Scale, false);
}

void UCombatComponent::ClearSlowMotion()
{
	UGameplayStatics::SetGlobalTimeDilation(this, 1.f);
}
