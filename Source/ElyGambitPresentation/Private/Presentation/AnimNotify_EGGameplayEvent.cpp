#include "Presentation/AnimNotify_EGGameplayEvent.h"

#include "AbilitySystemComponent.h"
#include "Animation/ActiveMontageInstanceScope.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Board/EGChessUnit.h"
#include "Components/SkeletalMeshComponent.h"

FString UAnimNotify_EGGameplayEvent::GetNotifyName_Implementation() const
{
    return EventTag.IsValid() ? EventTag.ToString() : TEXT("Gameplay Event");
}

void UAnimNotify_EGGameplayEvent::Notify(USkeletalMeshComponent* Mesh,UAnimSequenceBase* Asset,
    const FAnimNotifyEventReference& Reference)
{
    Super::Notify(Mesh,Asset,Reference);
    auto* Unit=Mesh ? Cast<AEGChessUnit>(Mesh->GetOwner()) : nullptr;
    if (!Unit || Mesh!=Unit->GetMesh() || !Unit->IsFighting() || !EventTag.IsValid()) return;
    auto* ASC=Unit->GetAbilitySystemComponent();
    auto* Anim=Mesh->GetAnimInstance();
    auto* Current=ASC->GetCurrentMontage();
    if (!Anim || !Current || !ASC->GetAnimatingAbility()) return;
    const auto* Context=Reference.GetContextData<UE::Anim::FAnimNotifyMontageInstanceContext>();
    auto* Active=Anim->GetActiveInstanceForMontage(Current);
    if (!Context || !Active || Active->GetInstanceID()!=Context->MontageInstanceID) return;
    FGameplayEventData Signal;
    Signal.EventTag=EventTag;
    Signal.Instigator=Unit;
    Signal.Target=Unit;
    Signal.OptionalObject=Current;
    Signal.EventMagnitude=Magnitude;
    ASC->HandleGameplayEvent(EventTag,&Signal);
}
