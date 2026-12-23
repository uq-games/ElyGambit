#include "GAS/EGDamageExecutionCalculation.h"

#include "Board/EGChessUnit.h"
#include "Combat/EGBattleSubsystem.h"
#include "Combat/EGCombatDamageInterceptor.h"
#include "EGCombatMath.h"
#include "EGGameConfigDataAsset.h"
#include "EGGameplayTags.h"
#include "Engine/World.h"
#include "GAS/EGAttributeSet.h"
#include "GAS/EGCombatEffects.h"

namespace
{
	struct FDamageCaptures
	{
		const FGameplayEffectAttributeCaptureDefinition AttackPowerDef{
			UEGAttributeSet::GetAttackPowerAttribute(), EGameplayEffectAttributeCaptureSource::Source, true};
		const FGameplayEffectAttributeCaptureDefinition DamageMultiplierDef{
			UEGAttributeSet::GetDamageMultiplierAttribute(), EGameplayEffectAttributeCaptureSource::Source, true};
		const FGameplayEffectAttributeCaptureDefinition SkillMultiplierDef{
			UEGAttributeSet::GetSkillMultiplierAttribute(), EGameplayEffectAttributeCaptureSource::Source, true};
		const FGameplayEffectAttributeCaptureDefinition ShieldDamageMultiplierDef{
			UEGAttributeSet::GetShieldDamageMultiplierAttribute(), EGameplayEffectAttributeCaptureSource::Source, true};
		const FGameplayEffectAttributeCaptureDefinition DefenseDef{
			UEGAttributeSet::GetDefenseAttribute(), EGameplayEffectAttributeCaptureSource::Target, false};
		const FGameplayEffectAttributeCaptureDefinition DamageReductionDef{
			UEGAttributeSet::GetDamageReductionAttribute(), EGameplayEffectAttributeCaptureSource::Target, false};
	};

	const FDamageCaptures& Captures()
	{
		static const FDamageCaptures Definition;
		return Definition;
	}
} // namespace

UEGDamageExecutionCalculation::UEGDamageExecutionCalculation()
{
	const auto& C = Captures();
	RelevantAttributesToCapture = {C.AttackPowerDef,	 C.DamageMultiplierDef,
								   C.SkillMultiplierDef, C.ShieldDamageMultiplierDef,
								   C.DefenseDef,		 C.DamageReductionDef};
}

void UEGDamageExecutionCalculation::Execute_Implementation(const FGameplayEffectCustomExecutionParameters& Params,
														   FGameplayEffectCustomExecutionOutput& Output) const
{
	const auto& Spec = Params.GetOwningSpec();
	auto* Hit = FEGGameplayEffectContext::From(Spec.GetContext());
	auto* SourceASC = Params.GetSourceAbilitySystemComponent();
	auto* TargetASC = Params.GetTargetAbilitySystemComponent();
	auto* Source = SourceASC ? Cast<AEGChessUnit>(SourceASC->GetAvatarActor()) : nullptr;
	auto* Target = TargetASC ? Cast<AEGChessUnit>(TargetASC->GetAvatarActor()) : nullptr;
	if (!Hit || !Source || !Target || Hit->Receipt.bResolved ||
		!FEGCombatEffects::SharesRound(*Source, *Target, Hit->Request.bAllowDeadSource) ||
		Hit->Receipt.RoundId != Target->Round() || Hit->Receipt.TargetId != Target->Id())
	{
		return;
	}
	auto& R = Hit->Receipt;
	auto& Request = Hit->Request;
	const bool bExecution = R.Cause == EGTags::DamageExecution;
	R.TargetTags = TargetASC->GetOwnedGameplayTags();
	R.bBasic = R.Cause == EGTags::DamageTypeBasic && Request.bPrimaryHit;
	R.bSkill = Request.bSkill || R.Cause.MatchesTag(EGTags::DamageTypeUltimate);
	R.bCritical = Request.bCritical;
	R.bHeavy = R.bCritical || bExecution || R.Cause.MatchesTag(EGTags::DamageTypeUltimate);
	const auto& C = Captures();
	FAggregatorEvaluateParameters Eval;
	Eval.SourceTags = Spec.CapturedSourceTags.GetAggregatedTags();
	Eval.TargetTags = Spec.CapturedTargetTags.GetAggregatedTags();
	auto Read = [&](const FGameplayEffectAttributeCaptureDefinition& Capture, float Fallback)
	{
		float Value = 0.f;
		return Params.AttemptCalculateCapturedAttributeMagnitude(Capture, Eval, Value) && FMath::IsFinite(Value)
				   ? Value
				   : Fallback;
	};
	const float Attack = Read(C.AttackPowerDef, 0.f);
	const float Flat = Spec.GetSetByCallerMagnitude(EGTags::Damage);
	const float Coefficient = Spec.GetSetByCallerMagnitude(EGTags::DataFactor);
	Request.DefenseScale = Spec.GetSetByCallerMagnitude(EGTags::DataMitigation);
	Request.Minimum = Spec.GetSetByCallerMagnitude(EGTags::DataMinimum);
	if (bExecution)
	{
		Request.bIgnoreDefense = true;
		Request.bIgnoreBonuses = true;
		Request.bCanEvade = false;
		Request.bAllowMana = false;
	}
	const float Power = Request.bIgnoreBonuses ? 1.f : Read(C.DamageMultiplierDef, 1.f);
	const float Skill = Request.bIgnoreBonuses || !R.bSkill ? 1.f : Read(C.SkillMultiplierDef, 1.f);
	Hit->Base = R.Raw = FMath::Max(0.f, (Flat + Attack * Coefficient) * Power * Skill);
	if (!FMath::IsFinite(R.Raw) || R.Raw <= 0.f)
	{
		return;
	}
	Hit->ShieldFactor = FMath::Max(.01f, Read(C.ShieldDamageMultiplierDef, 1.f));
	Hit->ProtectionFactor = bExecution ? 1.f : 1.f - FMath::Clamp(Read(C.DamageReductionDef, 0.f), 0.f, 1.f);
	auto& Pipeline = Target->GetWorld()->GetSubsystem<UEGBattleSubsystem>()->Interceptors();
	Pipeline.Visit(*Source, *Target, R.Cause,
				   [&](IEGCombatDamageInterceptor& Listener)
				   {
					   if (!R.bEvaded)
					   {
						   Listener.ModifyDamage(*Source, *Target, *Hit);
					   }
				   });
	Hit->DefenseFactor = FEGCombatMath::DefenseFactor(EGGameData::Balance().DefenseConstant, Read(C.DefenseDef, 0.f),
													  FMath::Max(0.f, Request.DefenseScale));
	R.AfterDefense = FEGCombatMath::AfterDefense(R.Raw, Request.Minimum, Hit->DefenseFactor, Request.bIgnoreDefense);
	Hit->Damage = R.bEvaded ? 0.f : R.AfterDefense * Hit->ProtectionFactor;
	if (TargetASC->HasMatchingGameplayTag(EGTags::StateInvulnerable))
	{
		Hit->Damage = 0.f;
		R.bPrevented = true;
	}
	Pipeline.Visit(*Source, *Target, R.Cause,
				   [&](IEGCombatDamageInterceptor& Listener)
				   {
					   if (Hit->Damage > 0.f && !R.bEvaded)
					   {
						   Listener.InterceptDamage(*Source, *Target, *Hit);
					   }
				   });
	if (!Target->IsFighting() || !FMath::IsFinite(Hit->Damage) || R.RoundId != Target->Round())
	{
		return;
	}
	// An override with magnitude zero is intentional. Evasion and barrier interceptions also need receipts.
	Output.AddOutputModifier(FGameplayModifierEvaluatedData(
		bExecution ? UEGAttributeSet::GetIncomingTrueDamageAttribute() : UEGAttributeSet::GetIncomingDamageAttribute(),
		EGameplayModOp::Override, FMath::Max(0.f, Hit->Damage)));
}
