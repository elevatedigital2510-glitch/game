#include "Combat/CombatAnimNotifies.h"

#include "Combat/CombatComponent.h"
#include "Components/SkeletalMeshComponent.h"

namespace
{
	// In the animation editor preview the owner is not a wrestler, so this safely returns null.
	UCombatComponent* GetCombatFromMesh(const USkeletalMeshComponent* MeshComp)
	{
		AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
		return Owner ? Owner->FindComponentByClass<UCombatComponent>() : nullptr;
	}
}

// ---------------- Hit Window ----------------

void UAnimNotifyState_HitWindow::NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyBegin(MeshComp, Animation, TotalDuration, EventReference);
	if (UCombatComponent* Combat = GetCombatFromMesh(MeshComp))
	{
		Combat->BeginHitWindow(HitboxId);
	}
}

void UAnimNotifyState_HitWindow::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyEnd(MeshComp, Animation, EventReference);
	if (UCombatComponent* Combat = GetCombatFromMesh(MeshComp))
	{
		Combat->EndHitWindow(HitboxId);
	}
}

FString UAnimNotifyState_HitWindow::GetNotifyName_Implementation() const
{
	return FString::Printf(TEXT("Hit: %s"), *HitboxId.ToString());
}

// ---------------- Combo Window ----------------

void UAnimNotifyState_ComboWindow::NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyBegin(MeshComp, Animation, TotalDuration, EventReference);
	if (UCombatComponent* Combat = GetCombatFromMesh(MeshComp))
	{
		Combat->OpenComboWindow();
	}
}

void UAnimNotifyState_ComboWindow::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyEnd(MeshComp, Animation, EventReference);
	if (UCombatComponent* Combat = GetCombatFromMesh(MeshComp))
	{
		Combat->CloseComboWindow();
	}
}

FString UAnimNotifyState_ComboWindow::GetNotifyName_Implementation() const
{
	return TEXT("Combo Window");
}

// ---------------- Move Impact ----------------

void UAnimNotify_MoveImpact::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);
	if (UCombatComponent* Combat = GetCombatFromMesh(MeshComp))
	{
		Combat->OnMoveImpact();
	}
}

FString UAnimNotify_MoveImpact::GetNotifyName_Implementation() const
{
	return TEXT("Move Impact");
}
