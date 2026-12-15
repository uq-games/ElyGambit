#include "GAS/EGAttributeSet.h"

#include "Board/EGChessUnit.h"
#include "Combat/EGBattleSubsystem.h"
#include "EGGameConfigDataAsset.h"
#include "EGGameplayTags.h"
#include "Engine/World.h"
#include "GAS/EGCombatEffects.h"
#include "GameplayEffectExtension.h"

void UEGAttributeSet::StartRound(TEGWriteKey<AEGChessUnit>,const FEGUnitSpec& Unit)
{
    const auto& Row=*Unit.Definition->FindStats();
    const auto& Base=Unit.Stats;
    SetMaxHealth(Base.MaxHealth);
    SetMaxMana(Base.MaxMana);
    SetHealth(GetMaxHealth());
    SetMana(Unit.Definition->Role==EEGUnitRole::Hero ? GetMaxMana()*EGGameData::Balance().InitialHeroMana : 0.f);
    SetAttackPower(Base.AttackPower);
    SetAttackSpeed(Base.AttackSpeed);
    SetDefense(Base.Defense);
    SetAttackRange(Row.AttackRange);
    SetMoveSpeed(Row.MoveSpeed);
    SetManaOnHit(Row.ManaOnHit);
    SetManaOnDamage(Row.ManaOnDamage);
    SetShield(0.f);
    SetDamageMultiplier(1.f);
    SetHealingMultiplier(1.f);
    SetShieldMultiplier(1.f);
    SetSkillMultiplier(Unit.bAwakened ? Row.AwakenedUltimateBonus : 1.f);
    SetDamageReduction(0.f);
    SetShieldDamageMultiplier(1.f);
    SetIncomingDamage(0.f);
    SetIncomingTrueDamage(0.f);
    SetIncomingHealing(0.f);
}

void UEGAttributeSet::ClampAttribute(const FGameplayAttribute& Attribute,float& Value) const
{
    Value=FMath::IsFinite(Value) ? FMath::Max(0.f,Value) : 0.f;
    if (Attribute==GetMaxHealthAttribute()) Value=FMath::Max(1.f,Value);
    else if (Attribute==GetHealthAttribute()) Value=FMath::Min(GetMaxHealth(),Value);
    else if (Attribute==GetManaAttribute()) Value=FMath::Min(GetMaxMana(),Value);
    else if (Attribute==GetDamageReductionAttribute()) Value=FMath::Min(1.f,Value);
    else if (Attribute==GetShieldDamageMultiplierAttribute()) Value=FMath::Max(.01f,Value);
}

void UEGAttributeSet::PreAttributeChange(const FGameplayAttribute& Attribute,float& NewValue)
{
    Super::PreAttributeChange(Attribute,NewValue);
    ClampAttribute(Attribute,NewValue);
}

void UEGAttributeSet::PreAttributeBaseChange(const FGameplayAttribute& Attribute,float& NewValue) const
{
    Super::PreAttributeBaseChange(Attribute,NewValue);
    ClampAttribute(Attribute,NewValue);
}

void UEGAttributeSet::PostAttributeChange(const FGameplayAttribute& Attribute,float Previous,float Next)
{
    Super::PostAttributeChange(Attribute,Previous,Next);
    if (Attribute==GetMaxHealthAttribute() && GetHealth()>Next) SetHealth(Next);
    else if (Attribute==GetMaxManaAttribute() && GetMana()>Next) SetMana(Next);
}

bool UEGAttributeSet::PreGameplayEffectExecute(FGameplayEffectModCallbackData& Data)
{
    if (!Super::PreGameplayEffectExecute(Data)) return false;
    const auto Attr=Data.EvaluatedData.Attribute;
    const auto* Unit=Cast<AEGChessUnit>(Data.Target.GetAvatarActor());
    if (!Unit || !Unit->IsFighting() || !FMath::IsFinite(Data.EvaluatedData.Magnitude)) return false;
    if (Attr==GetHealthAttribute() || Attr==GetShieldAttribute()) return false;
    if (Attr==GetManaAttribute() && Data.EvaluatedData.Magnitude>0.f &&
        Data.Target.HasMatchingGameplayTag(EGTags::StateBlockManaGain) &&
        !Data.EffectSpec.Def->IsA<UGE_EGUltimateRefund>()) return false;
    if (Attr==GetIncomingDamageAttribute() || Attr==GetIncomingTrueDamageAttribute() || Attr==GetIncomingHealingAttribute())
    {
        const auto* Hit=FEGGameplayEffectContext::From(Data.EffectSpec.GetContext());
        return Hit && !Hit->Receipt.bResolved && Hit->Receipt.RoundId==Unit->Round() &&
            Hit->Receipt.TargetId==Unit->Id() && (Attr==GetIncomingHealingAttribute() || GetHealth()>0.f);
    }
    return true;
}

float UEGAttributeSet::ConsumeShields(float Amount,FEGDamageEvaluation& Hit)
{
    if (Amount<=0.f || GetShield()<=0.f) return 0.f;
    auto* ASC=GetOwningAbilitySystemComponentChecked();
    const auto Query=FGameplayEffectQuery::MakeQuery_MatchAnyOwningTags(FGameplayTagContainer(EGTags::EffectShield));
    auto Handles=ASC->GetActiveEffects(Query);
    // Consume the soonest-expiring layer first. Its set-by-caller value is the only stored remainder.
    Handles.StableSort([ASC](const auto& A,const auto& B)
    {
        const auto* L=ASC->GetActiveGameplayEffect(A);
        const auto* R=ASC->GetActiveGameplayEffect(B);
        if (!L || !R) return L && !R;
        const auto Expiry=[](const auto* Layer)
        {
            return Layer->GetDuration()<0.f ? DBL_MAX : double(Layer->StartWorldTime)+Layer->GetDuration();
        };
        return Expiry(L)<Expiry(R);
    });
    float Used=0.f;
    for (const auto Handle:Handles)
    {
        const auto* Layer=ASC->GetActiveGameplayEffect(Handle);
        if (!Layer || !Layer->Spec.Def->IsA<UGE_EGShield>()) continue;
        const float Size=Layer->Spec.GetSetByCallerMagnitude(EGTags::DataAmount,false,0.f);
        if (Size<=0.f) continue;
        const float Lost=FMath::Min(Size,Amount-Used);
        Used+=Lost;
        if (const auto* Set=Cast<UEGAbilitySet>(Layer->Spec.GetContext().GetSourceObject()))
        {
            const FName Origin=GetWorld()->GetSubsystem<UEGBattleSubsystem>()->RewardId(Set->SourceTag);
            if (!Origin.IsNone()) Hit.Receipt.PreventedBy.FindOrAdd(Origin)+=Lost;
        }
        if (Lost>=Size)
        {
            Hit.Receipt.BrokenShields.AppendTags(Layer->Spec.DynamicGrantedTags);
            ASC->RemoveActiveGameplayEffect(Handle);
        }
        else ASC->UpdateActiveGameplayEffectSetByCallerMagnitude(Handle,EGTags::DataAmount,Size-Lost);
        if (Used>=Amount) break;
    }
    Hit.Receipt.BrokenShields.RemoveTag(EGTags::EffectShield);
    return Used;
}

void UEGAttributeSet::ResolveDamage(AEGChessUnit& Source,AEGChessUnit& Target,FEGDamageEvaluation& Hit,
    float Amount,bool bExecution)
{
    auto& R=Hit.Receipt;
    auto* ASC=Target.GetAbilitySystemComponent();
    const float Before=GetHealth();
    const float Shields=GetShield();
    if (!bExecution && !R.bEvaded)
    {
        R.Absorbed=ConsumeShields(Amount*Hit.ShieldFactor,Hit);
        Amount=FMath::Max(0.f,Amount-R.Absorbed/Hit.ShieldFactor);
        R.bShieldBroken=Shields>0.f && GetShield()<=UE_KINDA_SMALL_NUMBER;
    }
    if (Amount>0.f && !R.bEvaded)
    {
        R.Overkill=FMath::Max(0.f,Amount-Before);
        SetHealth(Before-Amount);
        if (GetHealth()<=0.f)
        {
            FEGCombatEffects::Signal(Target,Source,EGTags::EventCombatFatalDamage,Amount);
            if (GetHealth()<=0.f && ASC->HasMatchingGameplayTag(EGTags::StatePreventDeath))
                SetHealth(1.f);
            R.bPrevented=GetHealth()>0.f;
            R.bLethal=!R.bPrevented;
        }
        R.HealthLoss=FMath::Max(0.f,Before-GetHealth());
    }
    Hit.AttributeLoss(Shields,Before);
    if (R.Hit() && Hit.Request.bAllowMana)
    {
        if (!R.bLethal && R.HealthLoss+R.Absorbed>0.f)
            R.ManaGained=FEGCombatEffects::Mana(Target,Target,GetManaOnDamage());
        if (R.bBasic && Source.IsFighting())
            FEGCombatEffects::Mana(Source,Source,Source.Attributes().GetManaOnHit());
    }
}

void UEGAttributeSet::PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data)
{
    Super::PostGameplayEffectExecute(Data);
    const auto Attr=Data.EvaluatedData.Attribute;
    const bool bHealing=Attr==GetIncomingHealingAttribute();
    const bool bExecution=Attr==GetIncomingTrueDamageAttribute();
    if (!bHealing && !bExecution && Attr!=GetIncomingDamageAttribute()) return;
    // Clear before callbacks. A linked hit may enter this same attribute set recursively.
    const float Amount=bHealing ? GetIncomingHealing() : bExecution ? GetIncomingTrueDamage() : GetIncomingDamage();
    if (bHealing) SetIncomingHealing(0.f);
    else if (bExecution) SetIncomingTrueDamage(0.f);
    else SetIncomingDamage(0.f);
    const auto Context=Data.EffectSpec.GetContext();
    auto* Hit=FEGGameplayEffectContext::From(Context);
    auto* Target=Cast<AEGChessUnit>(Data.Target.GetAvatarActor());
    auto* Source=Cast<AEGChessUnit>(Context.GetInstigator());
    if (!Hit || !Target || !Source || Hit->Receipt.bResolved || Hit->Receipt.RoundId!=Target->Round()) return;
    auto& R=Hit->Receipt;
    R.bResolved=true;
    if (R.Cause==EGTags::DamageCost)
    {
        // Resource cost bypasses armor and shields, cannot kill or generate damage credit/mana.
        const float Before=GetHealth();
        SetHealth(FMath::Max(1.f,Before-Amount));
        R.HealthLoss=Before-GetHealth();
        return;
    }
    if (bHealing)
    {
        const float Before=GetHealth();
        SetHealth(Before+Amount);
        if (R.Cause==EGTags::EffectReplenish) return;
        R.Healing=GetHealth()-Before;
        if (R.bBasic && R.Healing>0.f)
            FEGCombatEffects::Mana(*Source,*Source,Source->Attributes().GetManaOnHit());
        if (!R.Origin.IsNone()) R.Contributions.Add(R.Origin,R.Healing);
    }
    else ResolveDamage(*Source,*Target,*Hit,Amount,bExecution);
    auto* Battle=Target->GetWorld()->GetSubsystem<UEGBattleSubsystem>();
    Battle->Record(TEGWriteKey<UEGAttributeSet>(),*Source,*Target,R);
}
