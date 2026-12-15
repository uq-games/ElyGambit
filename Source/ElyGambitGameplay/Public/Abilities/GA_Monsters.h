#pragma once

#include "CoreMinimal.h"
#include "GAS/EGGameplayAbility.h"
#include "GA_Monsters.generated.h"

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Chest_Shield final : public UGA_Ultimate
{
    GENERATED_BODY()
protected:
    virtual AEGChessUnit* SelectTarget(AEGChessUnit& Actor) const override { return &Actor; }
    virtual void Release(AEGChessUnit& Actor,AEGChessUnit* Victim) override;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Eye_EnhancedShot final : public UGA_Ultimate
{
    GENERATED_BODY()
protected:
    virtual bool CanStart(const AEGChessUnit& Actor) const override;
    virtual bool CanRelease(const AEGChessUnit& Actor,const AEGChessUnit* Victim) const override;
    virtual void Release(AEGChessUnit& Actor,AEGChessUnit* Victim) override;
    virtual FGameplayTag SimulatedEvent() const override;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Spore_Mend final : public UGA_BasicAttack
{
    GENERATED_BODY()
protected:
    virtual AEGChessUnit* SelectTarget(AEGChessUnit& Actor) const override;
    virtual bool CanRelease(const AEGChessUnit& Actor,const AEGChessUnit* Victim) const override;
    virtual void Release(AEGChessUnit& Actor,AEGChessUnit* Victim) override;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Spore_Haste final : public UGA_Ultimate
{
    GENERATED_BODY()
protected:
    virtual bool CanStart(const AEGChessUnit& Actor) const override;
    virtual bool CanRelease(const AEGChessUnit& Actor,const AEGChessUnit* Victim) const override;
    virtual void Release(AEGChessUnit& Actor,AEGChessUnit* Victim) override;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Flower_CrystalSeed final : public UGA_Ultimate
{
    GENERATED_BODY()
protected:
    virtual bool CanStart(const AEGChessUnit& Actor) const override;
    virtual void Release(AEGChessUnit& Actor,AEGChessUnit* Victim) override;
};
