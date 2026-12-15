#include "Presentation/AnimNotify_EGGameplayEvent.h"

#include "AbilitySystemComponent.h"
#include "Animation/ActiveMontageInstanceScope.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Board/EGChessUnit.h"
#include "GAS/EGGameplayAbility.h"
#include "Components/SkeletalMeshComponent.h"

FString UAnimNotify_EGGameplayEvent::GetNotifyName_Implementation() const
{
	return EventTag.IsValid() ? EventTag.ToString() : TEXT("Gameplay Event");
}

void UAnimNotify_EGGameplayEvent::Notify(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Asset,
										 const FAnimNotifyEventReference& Reference)
{
	Super::Notify(Mesh, Asset, Reference);
	auto* Unit = Mesh ? Cast<AEGChessUnit>(Mesh->GetOwner()) : nullptr;
	if (!Unit || Mesh != Unit->GetMesh() || !Unit->IsFighting() || !EventTag.IsValid())
	{
		return;
	}
	auto* ASC = Unit->GetAbilitySystemComponent();
	const auto* CastAction = Cast<UEGGameplayAbility>(ASC->GetAnimatingAbility());
	const auto* Context = Reference.GetContextData<UE::Anim::FAnimNotifyMontageInstanceContext>();
	if (!CastAction || !Context || !CastAction->OwnsMontage(Asset, Context->MontageInstanceID))
	{
		return;
	}
	FGameplayEventData Signal;
	Signal.EventTag = EventTag;
	Signal.Instigator = Unit;
	Signal.Target = Unit;
	Signal.OptionalObject = CastAction->ActiveClip();
	Signal.OptionalObject2 = this;
	Signal.EventMagnitude = Magnitude;
	ASC->HandleGameplayEvent(EventTag, &Signal);
}
