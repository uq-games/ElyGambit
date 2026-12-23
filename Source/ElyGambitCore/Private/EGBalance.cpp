#include "EGBalance.h"
#include "EGUnitStats.h"

void FEGCorruptionTier::Apply(FEGStatBlock& Stats) const
{
	Stats.AttackPower *= 1.f + .01f * AttackPct;
	Stats.Defense *= 1.f + .01f * DefensePct;
	Stats.MaxHealth *= 1.f + .01f * HealthPct;
}

int32 FEGBalance::CorruptionTierIndex(int32 Value) const
{
	for (int32 I = CorruptionTiers.Num() - 1; I >= 0; --I)
	{
		if (Value >= CorruptionTiers[I].StartAt)
		{
			return I;
		}
	}
	return INDEX_NONE;
}

int32 FEGBalance::PollutionChance(int32 Value) const
{
	const int32 Index = CorruptionTierIndex(Value);
	return Value > HighCorruption && CorruptionTiers.IsValidIndex(Index)
			   ? FMath::Clamp(CorruptionTiers[Index].PollutionChancePct, 0, 20)
			   : 0;
}

int32 FEGBalance::SaleValue(int64 PaidCost) const
{
	// The cost can include every merge predecessor. Saturate before multiplying.
	if (PaidCost <= 0 || SaleRefundNumerator <= 0 || SaleRefundDenominator <= 0)
	{
		return 0;
	}
	const int64 Limit = int64(MAX_int32) * SaleRefundDenominator / SaleRefundNumerator;
	if (PaidCost > Limit)
	{
		return MAX_int32;
	}
	return int32(PaidCost * SaleRefundNumerator / SaleRefundDenominator);
}

bool FEGBalance::Validate(FString& Error) const
{
	if (SaleRefundNumerator < 0 || SaleRefundDenominator < 1 || SaleRefundNumerator > SaleRefundDenominator ||
		RefreshCost < 0 || ShopSlots < 1 || BaseFreeRefreshesPerPreparation < 0 || CopyLevelCap <= 0 ||
		LowCorruption < 0 || HighCorruption <= LowCorruption || MaxCorruption <= HighCorruption)
	{
		Error = TEXT("Invalid economy or corruption thresholds.");
		return false;
	}
	int32 Previous = INDEX_NONE;
	bool bHasLow = false, bHasHigh = false;
	for (const auto& Tier : CorruptionTiers)
	{
		if (Tier.StartAt <= Previous || Tier.StartAt >= MaxCorruption || Tier.Label.IsEmpty() ||
			Tier.AttackPct <= -100 || Tier.DefensePct <= -100 || Tier.HealthPct <= -100)
		{
			Error = TEXT("Invalid corruption tier, order or multiplier.");
			return false;
		}
		if (Tier.PollutionChancePct < 0 || Tier.PollutionChancePct > 20 ||
			(Tier.StartAt <= HighCorruption && Tier.PollutionChancePct != 0))
		{
			Error = TEXT("Shop pollution must be zero in safety and at most 20 percent per roll.");
			return false;
		}
		Previous = Tier.StartAt;
		bHasLow |= Tier.StartAt == LowCorruption;
		bHasHigh |= Tier.StartAt == HighCorruption + 1;
	}
	if (CorruptionTierIndex(0) != 0 || !bHasLow || !bHasHigh)
	{
		Error = TEXT("Missing corruption tiers at zero, full strength or reinforcement threshold.");
		return false;
	}
	if (!(DefenseConstant > 0.f) || !FMath::IsFinite(DefenseConstant) ||
		!FMath::IsWithinInclusive(InitialHeroMana, 0.f, 1.f) ||
		!(PreparationRealSeconds > 0.f && OvertimeSpeed >= 1.f && OvertimeRealSeconds > 0.f &&
		  BossNormalRealSeconds > 0.f && CombatResolveHoldSeconds > 0.f && SettlementRealSeconds > 0.f) ||
		!FMath::IsFinite(TotalSettlementSeconds()))
	{
		Error = TEXT("Invalid combat, reward or clock tuning.");
		return false;
	}
	return true;
}
