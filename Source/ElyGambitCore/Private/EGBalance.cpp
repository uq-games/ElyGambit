#include "EGBalance.h"

int32 FEGBalance::SaleValue(int64 PaidCost) const
{
    // The cost can include every merge predecessor. Saturate before multiplying.
    if (PaidCost <= 0 || SaleRefundNumerator <= 0 || SaleRefundDenominator <= 0) return 0;
    const int64 Limit = int64(MAX_int32) * SaleRefundDenominator / SaleRefundNumerator;
    if (PaidCost > Limit) return MAX_int32;
    return int32(PaidCost * SaleRefundNumerator / SaleRefundDenominator);
}

bool FEGBalance::Validate(FString& Error) const
{
    if (SaleRefundNumerator < 0 || SaleRefundDenominator < 1 || SaleRefundNumerator > SaleRefundDenominator ||
        RefreshCost < 0 || ShopSlots < 1 || BaseFreeRefreshesPerPreparation < 0 || CopyLevelCap <= 0 ||
        LowCorruption < 0 || HighCorruption <= LowCorruption || MaxCorruption <= HighCorruption ||
        StoryMinimumLevel < 1 || FusionLevelMultiplier < 1 || RoutePopulation < 1)
    {
        Error = TEXT("Invalid economy or corruption thresholds.");
        return false;
    }
    if (!(DefenseConstant > 0.f) || !FMath::IsFinite(DefenseConstant) || !FMath::IsWithinInclusive(InitialHeroMana, 0.f, 1.f) ||
        !(PreparationRealSeconds > 0.f && OvertimeSpeed >= 1.f && OvertimeRealSeconds > 0.f && BossNormalRealSeconds > 0.f && SettlementRealSeconds > 0.f) ||
        HelixCharges <= 0 || WisdomAttacks <= 0 || DaybreakDuration <= 0.f || SetsunaCooldown <= 0.f)
    {
        Error = TEXT("Invalid combat, reward or clock tuning.");
        return false;
    }
    return true;
}
