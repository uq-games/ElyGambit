#include "GAS/EGGameplayAbility.h"

#include "Board/EGChessUnit.h"
#include "Combat/EGBattleSubsystem.h"
#include "Combat/EGCombatObject.h"
#include "EGGameplayTags.h"
#include "GAS/EGCombatEffects.h"

float UGA_BasicAttack::BasicMultiplier() const { return Param(TEXT("NormalAttackMultiplier"),1.f); }

FGameplayTag UGA_BasicAttack::SimulatedEvent() const
{
    return Param(TEXT("Ranged"))>0.f ? EGTags::EventAnimLaunch : EGTags::EventAnimHit;
}

void UGA_BasicAttack::Release(AEGChessUnit& Actor,AEGChessUnit* Victim)
{
    if (!Victim) return;
    FEGDamageRequest Request(EGTags::DamageTypeBasic,BasicMultiplier());
    Request.ExpectedRound=Round();
    if (Param(TEXT("Ranged"))>0.f)
    {
        auto* Shot=Battle()->SpawnObject<AEGCombatProjectile>(Actor,Actor.GroundPosition()+FVector(0,0,190.f));
        if (Shot)
        {
            Shot->Launch(*Victim,Param(TEXT("ProjectileDuration"),.3f),Request,0.f,CueFor(TEXT("Projectile")));
            return;
        }
    }
    FEGCombatEffects::Damage(Actor,*Victim,Request);
}
