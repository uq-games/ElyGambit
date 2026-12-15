#pragma once

#include "CoreMinimal.h"
#include "Combat/EGCombatObject.h"
#include "GAS/EGGameplayAbility.h"
#include "GAS/EGGameplayEffects.h"
#include "GA_Griseo.generated.h"

UCLASS()
class ELYGAMBITGAMEPLAY_API UGE_Griseo_PrismaticBubble final : public UGE_EGTimed
{
    GENERATED_BODY()
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGE_GriseoAdult_KnightAura final : public UGE_EGHaste
{
    GENERATED_BODY()
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Griseo_SummonKnight final : public UEGPassiveAbility
{
    GENERATED_BODY()
protected:
    virtual void BeginPassive() override;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Knight_Sentry final : public UEGPassiveAbility
{
    GENERATED_BODY()
protected:
    virtual void BeginPassive() override;
private:
    UFUNCTION() void ReceiveAura(FGameplayEventData Event);
    void Scan(float DeltaTime);
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Griseo_Bubble final : public UEGPassiveAbility
{
    GENERATED_BODY()
protected:
    virtual void BeginPassive() override;
    virtual void InterceptDamage(AEGChessUnit& Source,AEGChessUnit& Target,FEGDamageEvaluation& Hit) override;
    virtual void AfterDamage(AEGChessUnit& Source,AEGChessUnit& Target,const FEGCombatResolution& Receipt) override;
private:
    void Refresh();
    void OnAction(AEGChessUnit& Actor,FGameplayTag Action);
    int32 Attacks=0;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API AEGPaintField final : public AEGCombatObject
{
    GENERATED_BODY()
public:
    void Open(float InDuration,float InRadius,float InReduction);
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
protected:
    virtual void Step(float DeltaTime) override;
private:
    float Duration=0.f;
    float Radius=0.f;
    float Reduction=0.f;
    TMap<TWeakObjectPtr<AEGChessUnit>,FActiveGameplayEffectHandle> Recipients;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Griseo_Paint final : public UGA_Ultimate
{
    GENERATED_BODY()
protected:
    virtual AEGChessUnit* SelectTarget(AEGChessUnit& Actor) const override { return &Actor; }
    virtual void Release(AEGChessUnit& Actor,AEGChessUnit* Victim) override;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_GriseoAdult_Meteor final : public UGA_Ultimate
{
    GENERATED_BODY()
protected:
    virtual bool NeedsTarget() const override { return false; }
    virtual void Release(AEGChessUnit& Actor,AEGChessUnit* Victim) override;
};
