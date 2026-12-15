#include "EGAbilitySet.h"
#include "EGGameplayTags.h"

#include "Abilities/GameplayAbility.h"
#include "AbilitySystemComponent.h"
#include "GameplayEffect.h"

bool FEGAbilitySetHandles::ActivateGrantedAbilities()
{
    auto* ASC=Owner.Get();
    if (!ASC) return false;
    // A passive may end its owner or add further sets synchronously during activation.
    auto Pending=MoveTemp(ActivateOnGrant);
    for (const auto Handle:Pending)
        if (!ASC->FindAbilitySpecFromHandle(Handle) || !ASC->TryActivateAbility(Handle,false)) return false;
    return true;
}

void FEGAbilitySetHandles::TakeFromAbilitySystem(UAbilitySystemComponent& ASC)
{
    if (Owner.Get()!=&ASC) return;
    auto Grants=MoveTemp(Abilities);
    auto Persistent=MoveTemp(Effects);
    auto GrantedTags=MoveTemp(Tags);
    Owner.Reset();
    Set.Reset();
    ActivateOnGrant.Reset();
    for (int32 I=Grants.Num()-1; I>=0; --I)
    {
        ASC.CancelAbilityHandle(Grants[I]);
        ASC.ClearAbility(Grants[I]);
    }
    for (const auto Handle : Persistent)
        if (ASC.GetActiveGameplayEffect(Handle)) ASC.RemoveActiveGameplayEffect(Handle);
    ASC.RemoveLooseGameplayTags(GrantedTags);
}

bool UEGAbilitySet::HasDomain(EEGGrantDomain Domain) const
{
    if (Domain==EEGGrantDomain::Combat && (!Effects.IsEmpty() || !OwnedTags.IsEmpty())) return true;
    return Abilities.ContainsByPredicate([Domain](const auto& Grant)
    {
        return (Grant.InputTag==EGTags::AbilityClaim)==(Domain==EEGGrantDomain::Claim);
    });
}

bool UEGAbilitySet::CanGrant() const
{
    if (!SourceTag.IsValid() || (Abilities.IsEmpty() && Effects.IsEmpty() && OwnedTags.IsEmpty())) return false;
    for (const auto& Grant:Abilities)
    {
        const auto* Class=Grant.Ability.Get();
        if (!Class || !Class->IsChildOf(UGameplayAbility::StaticClass()) ||
            Class->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated) || Grant.Level<1) return false;
        const auto* Defaults=Class->GetDefaultObject<UGameplayAbility>();
        if (Defaults->GetNetExecutionPolicy()!=EGameplayAbilityNetExecutionPolicy::LocalOnly ||
            (Grant.InputTag.IsValid() && !Defaults->GetAssetTags().HasTagExact(Grant.InputTag))) return false;
    }
    for (const auto& Effect:Effects)
    {
        const auto* Class=Effect.Get();
        if (!Class || !Class->IsChildOf(UGameplayEffect::StaticClass()) ||
            Class->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated) ||
            Class->GetDefaultObject<UGameplayEffect>()->DurationPolicy!=EGameplayEffectDurationType::Infinite)
            return false;
    }
    return true;
}

bool UEGAbilitySet::GiveToAbilitySystem(UAbilitySystemComponent& ASC, FEGAbilitySetHandles& Out,
    bool bDeferActivation,EEGGrantDomain Domain) const
{
    if (Out.IsBound() || !ASC.IsOwnerActorAuthoritative() || !ASC.GetAvatarActor() ||
        ASC.GetNetMode()!=NM_Standalone || !HasDomain(Domain) || !CanGrant()) return false;
    FEGAbilitySetHandles Pending;
    Pending.Owner=&ASC;
    Pending.Set=this;
    if (Domain==EEGGrantDomain::Combat) Pending.Tags=OwnedTags;
    Pending.Tags.AddTag(SourceTag);
    ASC.AddLooseGameplayTags(Pending.Tags);
    for (const auto& Grant:Abilities)
    {
        if ((Grant.InputTag==EGTags::AbilityClaim)!=(Domain==EEGGrantDomain::Claim)) continue;
        FGameplayAbilitySpec Spec(Grant.Ability.Get(),Grant.Level,INDEX_NONE,const_cast<UEGAbilitySet*>(this));
        if (Grant.InputTag.IsValid()) Spec.GetDynamicSpecSourceTags().AddTag(Grant.InputTag);
        const auto Handle=ASC.GiveAbility(Spec);
        if (!Handle.IsValid())
        {
            Pending.TakeFromAbilitySystem(ASC);
            return false;
        }
        Pending.Abilities.Add(Handle);
        if (Grant.bActivateOnGrant) Pending.ActivateOnGrant.Add(Handle);
    }
    for (const auto& Effect:Effects)
    {
        if (Domain!=EEGGrantDomain::Combat) break;
        auto Context=ASC.MakeEffectContext();
        Context.AddSourceObject(this);
        const auto Spec=ASC.MakeOutgoingSpec(Effect.Get(),1.f,Context);
        if (!Spec.IsValid())
        {
            Pending.TakeFromAbilitySystem(ASC);
            return false;
        }
        const auto Handle=ASC.ApplyGameplayEffectSpecToSelf(*Spec.Data);
        if (!Handle.IsValid())
        {
            Pending.TakeFromAbilitySystem(ASC);
            return false;
        }
        Pending.Effects.Add(Handle);
    }
    if (!bDeferActivation && !Pending.ActivateGrantedAbilities())
    {
        Pending.TakeFromAbilitySystem(ASC);
        return false;
    }
    Out=MoveTemp(Pending);
    return true;
}
