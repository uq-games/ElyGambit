#include "EGUnitStats.h"

bool FEGUnitGrowthCurves::IsValid() const
{
    for (const FCurveTableRowHandle* Handle : { &Health, &Attack, &Defense })
    {
        const auto* Curve = Handle->GetCurve(TEXT("Unit growth"), false);
        if (!Curve || Curve->GetNumKeys() < 2 || !FMath::IsNearlyZero(Curve->Eval(1.f))) return false;
        float Prev = 0.f;
        for (int32 Level = 2; Level <= 100; ++Level)
        {
            const float Value = Curve->Eval(float(Level));
            if (!FMath::IsFinite(Value) || Value < Prev) return false;
            Prev = Value;
        }
    }
    return true;
}

FEGStatBlock FEGUnitGrowthCurves::Evaluate(const FEGUnitStatsRow& Stats, int32 Level) const
{
    const float Rank = float(FMath::Max(1, Level));
    const FEGStatBlock& Step = Stats.GrowthPerLevel;
    FEGStatBlock Out = Stats.BaseStats;
    Out.MaxHealth = FMath::Max(1.f, Out.MaxHealth + Step.MaxHealth * Health.Eval(Rank, TEXT("Health")));
    Out.AttackPower = FMath::Max(0.f, Out.AttackPower + Step.AttackPower * Attack.Eval(Rank, TEXT("Attack")));
    Out.Defense = FMath::Max(0.f, Out.Defense + Step.Defense * Defense.Eval(Rank, TEXT("Defense")));
    Out.MaxMana = FMath::Max(0.f, Out.MaxMana + Step.MaxMana * (Rank - 1.f));
    Out.AttackSpeed = FMath::Max(0.f, Out.AttackSpeed + Step.AttackSpeed * (Rank - 1.f));
    return Out;
}
