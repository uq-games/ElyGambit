#include "GAS/EGGameplayEffects.h"

#include "EGGameplayTags.h"
#include "GAS/EGAttributeSet.h"
#include "GAS/EGDamageExecutionCalculation.h"

void UGE_EGEffect::CallerModifier(const FGameplayAttribute& Attribute,EGameplayModOp::Type Op,FGameplayTag Key)
{
    auto& Row=Modifiers.AddDefaulted_GetRef();
    Row.Attribute=Attribute;
    Row.ModifierOp=Op;
    FSetByCallerFloat Param;
    Param.DataTag=Key;
    Row.ModifierMagnitude=FGameplayEffectModifierMagnitude(Param);
}

void UGE_EGEffect::FixedModifier(const FGameplayAttribute& Attribute,EGameplayModOp::Type Op,float Value)
{
    auto& Row=Modifiers.AddDefaulted_GetRef();
    Row.Attribute=Attribute;
    Row.ModifierOp=Op;
    Row.ModifierMagnitude=FGameplayEffectModifierMagnitude(FScalableFloat(Value));
}

UGE_EGDamage::UGE_EGDamage()
{
    DurationPolicy=EGameplayEffectDurationType::Instant;
    Executions.AddDefaulted_GetRef().CalculationClass=UEGDamageExecutionCalculation::StaticClass();
}

UGE_EGSacrifice::UGE_EGSacrifice()
{
    DurationPolicy=EGameplayEffectDurationType::Instant;
    CallerModifier(UEGAttributeSet::GetIncomingTrueDamageAttribute(),EGameplayModOp::Override,EGTags::DataAmount);
}

UGE_EGHealing::UGE_EGHealing()
{
    DurationPolicy=EGameplayEffectDurationType::Instant;
    CallerModifier(UEGAttributeSet::GetIncomingHealingAttribute(),EGameplayModOp::AddBase,EGTags::DataAmount);
}

UGE_EGMana::UGE_EGMana()
{
    DurationPolicy=EGameplayEffectDurationType::Instant;
    CallerModifier(UEGAttributeSet::GetManaAttribute(),EGameplayModOp::AddBase,EGTags::Mana);
}

UGE_EGUltimateCost::UGE_EGUltimateCost()
{
    DurationPolicy=EGameplayEffectDurationType::Instant;
    CallerModifier(UEGAttributeSet::GetManaAttribute(),EGameplayModOp::AddBase,EGTags::Mana);
}

UGE_EGUltimateRefund::UGE_EGUltimateRefund()
{
    DurationPolicy=EGameplayEffectDurationType::Instant;
    CallerModifier(UEGAttributeSet::GetManaAttribute(),EGameplayModOp::AddBase,EGTags::Mana);
}

UGE_EGTimed::UGE_EGTimed()
{
    DurationPolicy=EGameplayEffectDurationType::HasDuration;
    DurationMagnitude=FGameplayEffectModifierMagnitude(FScalableFloat(1.f));
}

UGE_EGShield::UGE_EGShield()
{
    CallerModifier(UEGAttributeSet::GetShieldAttribute(),EGameplayModOp::AddBase,EGTags::DataAmount);
}

UGE_EGHaste::UGE_EGHaste()
{
    CallerModifier(UEGAttributeSet::GetAttackSpeedAttribute(),EGameplayModOp::MultiplyAdditive,EGTags::DataAmount);
}

UGE_EGPower::UGE_EGPower()
{
    CallerModifier(UEGAttributeSet::GetAttackPowerAttribute(),EGameplayModOp::MultiplyAdditive,EGTags::DataAmount);
}

UGE_EGAttackDelta::UGE_EGAttackDelta()
{
    CallerModifier(UEGAttributeSet::GetAttackPowerAttribute(),EGameplayModOp::AddBase,EGTags::DataAmount);
}

UGE_EGHealthBonus::UGE_EGHealthBonus()
{
    CallerModifier(UEGAttributeSet::GetMaxHealthAttribute(),EGameplayModOp::AddBase,EGTags::DataAmount);
}

UGE_EGArmor::UGE_EGArmor()
{
    CallerModifier(UEGAttributeSet::GetDefenseAttribute(),EGameplayModOp::AddBase,EGTags::DataAmount);
}

UGE_EGArmorScale::UGE_EGArmorScale()
{
    CallerModifier(UEGAttributeSet::GetDefenseAttribute(),EGameplayModOp::MultiplyCompound,EGTags::DataAmount);
}

UGE_EGPowerScale::UGE_EGPowerScale()
{
    CallerModifier(UEGAttributeSet::GetDamageMultiplierAttribute(),EGameplayModOp::AddBase,EGTags::DataAmount);
}

UGE_EGSkillScale::UGE_EGSkillScale()
{
    CallerModifier(UEGAttributeSet::GetSkillMultiplierAttribute(),EGameplayModOp::AddBase,EGTags::DataAmount);
}

UGE_EGShieldScale::UGE_EGShieldScale()
{
    CallerModifier(UEGAttributeSet::GetShieldMultiplierAttribute(),EGameplayModOp::AddBase,EGTags::DataAmount);
}

UGE_EGHealScale::UGE_EGHealScale()
{
    CallerModifier(UEGAttributeSet::GetHealingMultiplierAttribute(),EGameplayModOp::AddBase,EGTags::DataAmount);
}

UGE_EGGuard::UGE_EGGuard()
{
    CallerModifier(UEGAttributeSet::GetDamageReductionAttribute(),EGameplayModOp::AddBase,EGTags::DataAmount);
}

UGE_EGBreakScale::UGE_EGBreakScale()
{
    CallerModifier(UEGAttributeSet::GetShieldDamageMultiplierAttribute(),EGameplayModOp::AddBase,EGTags::DataAmount);
}

UGE_EGStride::UGE_EGStride()
{
    CallerModifier(UEGAttributeSet::GetMoveSpeedAttribute(),EGameplayModOp::MultiplyAdditive,EGTags::DataAmount);
}

UGE_EGReach::UGE_EGReach()
{
    CallerModifier(UEGAttributeSet::GetAttackRangeAttribute(),EGameplayModOp::AddBase,EGTags::DataAmount);
}
