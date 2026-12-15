#pragma once

#include "CoreMinimal.h"
#include "GAS/EGGameplayAbility.h"
#include "GA_Hua.generated.h"

/** One fatal event, one revival per lease. An interruption or a round change invalidates the wait. */
UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Hua_Rebirth final : public UEGPassiveAbility
{
    GENERATED_BODY()
protected:
    virtual void BeginPassive() override;
private:
    UFUNCTION() void Prevent(FGameplayEventData Event);
    void Step(float DeltaTime);
    float Remaining=0.f;
    bool bSpent=false;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Hua_Descent final : public UGA_ProtectedUltimate
{
    GENERATED_BODY()
protected:
    virtual void BeginCast() override;
    virtual bool NeedsTarget() const override { return false; }
    virtual void Release(AEGChessUnit& Actor,AEGChessUnit* Victim) override;
    virtual void FinishCast(bool bCancelled) override;
private:
    FIntPoint Landing=FIntPoint(INDEX_NONE,INDEX_NONE);
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_CollapsedHua_Burn final : public UGA_ProtectedUltimate
{
    GENERATED_BODY()
protected:
    virtual bool NeedsTarget() const override { return false; }
    virtual void BeginCast() override;
    virtual void Release(AEGChessUnit& Actor,AEGChessUnit* Victim) override;
    virtual void FinishCast(bool bCancelled) override;
private:
    float PaidHealth=0.f;
};
