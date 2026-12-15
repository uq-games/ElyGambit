#pragma once

#include "CoreMinimal.h"

/** Pure calculations used by the combat transaction; no UObject access or mutation. */
struct ELYGAMBITCORE_API FEGCombatMath
{
	static float DefenseFactor(float DefenseConstant, float Defense, float DefenseScale);
	static float AfterDefense(float Amount, float Minimum, float Factor, bool bBypassDefense);

	/** Returns contributions only when the ordered reconstruction matches actual loss. */
	static TArray<TPair<FName, float>> AttributeBonuses(float Base, const TArray<TPair<FName, float>>& Bonuses,
														float FinalAmount, float Minimum, float DefenseFactor,
														float ProtectionFactor, float AvailableHealthAndShield,
														float ActualLoss);
};
