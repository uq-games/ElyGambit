#pragma once
#include "CoreMinimal.h"
#include "GameplayEffectTypes.h"
class AEGChessUnit;

/** Mutually exclusive settlement modes. A request is consumed synchronously. */
enum class EEGCombatRequestKind : uint8
{
 Damage,
 BasicAttack,
 LinkedDamage,
 StigmataDamage,
 PeriodicStigmataDamage,
 EnvironmentDamage,
 Execution,
 Healing
};

/** A single combat transaction; Actor pointers are borrowed for this call only.
 * EnvironmentDamage has no source. Execution requires a valid action identity and
 * takes its amount from the target's health; StigmataId is used by stigmata modes.
 */
struct ELYGAMBIT_API FEGCombatRequest
{
 EEGCombatRequestKind Kind = EEGCombatRequestKind::Damage;
 AEGChessUnit* Source = nullptr;
 AEGChessUnit* Target = nullptr;
 float Amount = 0.f;
 float Minimum = 0.f;
 float AbilityLevel = 1.f;
 FGameplayEffectContextHandle EffectContext;
 FGuid ActionId;
 float DefenseScale = 1.f;
 FName StigmataId = NAME_None;
};

/** Stateless GE application boundary. Battle ownership remains in the existing managers. */
struct ELYGAMBIT_API FEGCombatExecution
{
 /** Applies one request through the shared authoritative settlement path. */
 static bool Apply(const FEGCombatRequest& Request);

 // Compatibility adapters for existing callers. New callers should use a request.
 /** DefenseScale apportions one hit's defense across sub-hits; normal attacks keep 1. */
 static bool Damage(AEGChessUnit* Source,AEGChessUnit* Target,float Raw,float Minimum=0.f,float Level=1.f,FGameplayEffectContextHandle Context=FGameplayEffectContextHandle(),FGuid ActionId=FGuid(),bool bLinkedDamage=false,float DefenseScale=1.f,bool bBasicAttack=false);
 static bool StigmataDamage(AEGChessUnit* Source,AEGChessUnit* Target,float Raw,FGuid ActionId,bool bPeriodic=false,FName StigmataId=NAME_None);
 static bool Heal(AEGChessUnit* Target,float Amount);
 static bool Heal(AEGChessUnit* Source,AEGChessUnit* Target,float Amount);
 static bool EnvironmentDamage(AEGChessUnit* Target,float Raw,FGuid ActionId);
 /** Threshold selection belongs to the skill. Uses lethal GE damage, preserving death/revival. */
 static bool Execute(AEGChessUnit* Source,AEGChessUnit* Target,FGuid ActionId);
};
