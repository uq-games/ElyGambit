#pragma once

#include "CoreMinimal.h"
#include "GAS/EGGameplayAbility.h"
#include "GA_Elysia.generated.h"

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Elysia_Basic final : public UGA_BasicAttack
{
    GENERATED_BODY()
protected:
    virtual void Release(AEGChessUnit& Actor,AEGChessUnit* Victim) override;
private:
    int32 Shots=0;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Elysia_Passive final : public UEGPassiveAbility
{
    GENERATED_BODY()
protected:
    virtual void BeginPassive() override;
    virtual void ModifyDamage(AEGChessUnit& Source,AEGChessUnit& Target,FEGDamageEvaluation& Hit) override;
    virtual void AfterDamage(AEGChessUnit& Source,AEGChessUnit& Target,const FEGCombatResolution& Receipt) override;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Elysia_ArrowRain final : public UGA_Ultimate
{
    GENERATED_BODY()
protected:
    virtual bool CanStart(const AEGChessUnit& Actor) const override;
    virtual bool NeedsTarget() const override { return false; }
    virtual void Release(AEGChessUnit& Actor,AEGChessUnit* Victim) override;
};
