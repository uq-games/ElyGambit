#pragma once

#include "CoreMinimal.h"
#include "GAS/EGGameplayAbility.h"
#include "GA_Mobius.generated.h"

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Mobius_Basic final : public UGA_BasicAttack
{
    GENERATED_BODY()
protected:
    virtual void Release(AEGChessUnit& Actor,AEGChessUnit* Victim) override;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Mobius_Link final : public UEGPassiveAbility
{
    GENERATED_BODY()
protected:
    virtual void BeginPassive() override;
    virtual void AfterDamage(AEGChessUnit& Source,AEGChessUnit& Target,const FEGCombatResolution& Receipt) override;
    virtual void EndPassive() override;
private:
    void LinkPair(AEGChessUnit& Target);
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Mobius_Storm final : public UGA_ProtectedUltimate
{
    GENERATED_BODY()
protected:
    virtual bool NeedsTarget() const override { return false; }
    virtual void Release(AEGChessUnit& Actor,AEGChessUnit* Victim) override;
};
