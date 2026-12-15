#include "Combat/EGCombatResolution.h"

#include "EGCombatMath.h"
#include "EGGameplayTags.h"

FEGGameplayEffectContext* FEGGameplayEffectContext::Duplicate() const
{
	auto* Copy = new FEGGameplayEffectContext(*this);
	if (const auto* Hit = GetHitResult())
	{
		Copy->AddHitResult(*Hit, true);
	}
	return Copy;
}

FEGDamageEvaluation* FEGGameplayEffectContext::From(const FGameplayEffectContextHandle& Context)
{
	const auto* Raw = Context.Get();
	return Raw && Raw->GetScriptStruct() == StaticStruct()
			   ? static_cast<const FEGGameplayEffectContext*>(Raw)->Evaluation.Get()
			   : nullptr;
}

void FEGDamageEvaluation::Amplify(FName Origin, float Fraction)
{
	if (!FMath::IsFinite(Fraction) || Fraction <= 0.f || Request.bIgnoreBonuses || Receipt.bEvaded)
	{
		return;
	}
	const float Extra = Receipt.Raw * Fraction;
	Receipt.Raw += Extra;
	Bonuses.Emplace(Origin, Extra);
}

void FEGDamageEvaluation::CreditMultiplier(FName Origin, float Factor, float ScaledFraction)
{
	if (Origin.IsNone() || Factor <= 1.f || !FMath::IsFinite(Factor) || Request.bIgnoreBonuses || Receipt.bEvaded)
	{
		return;
	}
	const float Extra = Base * (1.f - 1.f / Factor) * FMath::Clamp(ScaledFraction, 0.f, 1.f);
	Base -= Extra;
	Bonuses.Insert(TPair<FName, float>(Origin, Extra), 0);
}

void FEGDamageEvaluation::Evade()
{
	if (Request.bCanEvade)
	{
		Receipt.bEvaded = true;
		Damage = 0.f;
	}
}

float FEGDamageEvaluation::LossFor(float Raw, float Shields, float Health) const
{
	const float Mitigated =
		FEGCombatMath::AfterDefense(Raw, Request.Minimum, DefenseFactor, Request.bIgnoreDefense) * ProtectionFactor;
	// Shield amplification must not spill over into flesh damage.
	if (Receipt.BarrierLoss > 0.f)
	{
		return FMath::Min(Receipt.BarrierLoss, Mitigated * FMath::Max(1.f, ShieldFactor));
	}
	const float Absorption = FMath::Min(Shields, Mitigated * ShieldFactor);
	const float Remainder = FMath::Max(0.f, Mitigated - Absorption / ShieldFactor);
	return Absorption + FMath::Min(Health, Remainder);
}

void FEGDamageEvaluation::AttributeLoss(float Shields, float Health)
{
	if (Receipt.Loss() <= 0.f)
	{
		return;
	}
	if (Receipt.bEvaded || Request.Cause == EGTags::DamageExecution)
	{
		return;
	}
	const float Total = Receipt.Loss();
	float Remaining = Total;
	if (!ShieldCredit.IsNone() && ShieldBonus > 0.f && (Receipt.Absorbed > 0.f || Receipt.BarrierLoss > 0.f))
	{
		TGuardValue<float> WithoutShieldBonus(ShieldFactor, FMath::Max(.01f, ShieldFactor - ShieldBonus));
		Remaining = FMath::Min(Total, LossFor(Receipt.Raw, Shields, Health));
		if (Remaining < Total)
		{
			Receipt.Contributions.FindOrAdd(ShieldCredit) += Total - Remaining;
		}
	}
	float Running = Base;
	float Previous = FMath::Min(Remaining, LossFor(Base, Shields, Health));
	float Extras = 0.f;
	for (const auto& Bonus : Bonuses)
	{
		Running += Bonus.Value;
		const float After = FMath::Min(Remaining, LossFor(Running, Shields, Health));
		if (!Bonus.Key.IsNone() && After > Previous)
		{
			Receipt.Contributions.FindOrAdd(Bonus.Key) += After - Previous;
			Extras += After - Previous;
		}
		Previous = After;
	}
	// A proc owns its effective base only. Each multiplier receives the marginal effective difference.
	if (!Receipt.Origin.IsNone())
	{
		Receipt.Contributions.FindOrAdd(Receipt.Origin) += FMath::Max(0.f, Remaining - Extras);
	}
}
