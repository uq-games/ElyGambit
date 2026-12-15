#include "EGCombatMath.h"

float FEGCombatMath::DefenseFactor(float DefenseConstant, float Defense, float DefenseScale)
{
	const float SafeConstant = FMath::Max(.01f, DefenseConstant);
	return SafeConstant / (SafeConstant + FMath::Max(0.f, Defense) * DefenseScale);
}

float FEGCombatMath::AfterDefense(float Amount, float Minimum, float Factor, bool bBypassDefense)
{
	return bBypassDefense ? Amount : FMath::Max(Minimum, Amount * Factor);
}

TArray<TPair<FName, float>> FEGCombatMath::AttributeBonuses(float Base, const TArray<TPair<FName, float>>& Bonuses,
															float FinalAmount, float Minimum, float DefenseFactor,
															float ProtectionFactor, float AvailableHealthAndShield,
															float ActualLoss)
{
	TArray<TPair<FName, float>> Result;
	const auto Settled = [&](float Raw)
	{ return FMath::Min(AvailableHealthAndShield, FMath::Max(Minimum, Raw * DefenseFactor) * ProtectionFactor); };
	float CheckRaw = Base;
	for (const auto& Part : Bonuses)
	{
		CheckRaw += Part.Value;
	}
	if (!FMath::IsNearlyEqual(CheckRaw, FinalAmount, .01f) ||
		!FMath::IsNearlyEqual(Settled(CheckRaw), ActualLoss, .05f))
	{
		return Result;
	}
	float Raw = Base, Previous = Settled(Raw);
	for (const auto& Part : Bonuses)
	{
		Raw += Part.Value;
		const float Current = Settled(Raw);
		Result.Emplace(Part.Key, FMath::Max(0.f, Current - Previous));
		Previous = Current;
	}
	return Result;
}
