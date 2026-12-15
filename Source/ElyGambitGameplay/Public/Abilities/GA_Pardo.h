#pragma once

#include "CoreMinimal.h"
#include "GAS/EGGameplayAbility.h"
#include "GA_Pardo.generated.h"

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Pardo_ThrowCan final : public UGA_Ultimate
{
    GENERATED_BODY()
protected:
    virtual bool CanStart(const AEGChessUnit& Actor) const override;
    virtual void Release(AEGChessUnit& Actor,AEGChessUnit* Victim) override;
private:
    void Land(AEGChessUnit& Actor,AEGChessUnit* Victim,FVector Point);
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Pardo_Coins final : public UEGPassiveAbility
{
    GENERATED_BODY()
protected:
    virtual void BeginPassive() override;
    virtual void AfterDamage(AEGChessUnit& Source,AEGChessUnit& Target,const FEGCombatResolution& Receipt) override;
private:
    void CompanionChanged(AEGChessUnit& Companion);
    FActiveGameplayEffectHandle Haste;
    int32 Attacks=0;
    bool bPaid=false;
};
