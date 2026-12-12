#pragma once

#include "CoreMinimal.h"

/** Pure calculations used by the combat transaction; no UObject access or mutation. */
namespace EGCombatCalculation
{
 float DefenseFactor(float DefenseConstant, float Defense, float DefenseScale);
 float AfterDefense(float Amount, float Minimum, float Factor, bool bBypassDefense);

 /** Returns contributions only when the ordered reconstruction matches actual loss. */
 TArray<TPair<FName, float>> AttributeBonuses(float Base, const TArray<TPair<FName, float>>& Bonuses,
  float FinalAmount, float Minimum, float DefenseFactor, float ProtectionFactor, float AvailableHealthAndShield,
  float ActualLoss);
}
