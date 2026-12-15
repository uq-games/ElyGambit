#pragma once

#include "CoreMinimal.h"
#include "Combat/EGCombatObject.h"
#include "GAS/EGGameplayAbility.h"
#include "GAS/EGGameplayEffects.h"
#include "GA_EdenAponia.generated.h"

UCLASS()
class ELYGAMBITGAMEPLAY_API UGE_Eden_Song final : public UGE_EGTimed
{
    GENERATED_BODY()
public:
    UGE_Eden_Song();
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Eden_Notes final : public UEGPassiveAbility
{
    GENERATED_BODY()
protected:
    virtual void BeginPassive() override;
    virtual void AfterDamage(AEGChessUnit& Source,AEGChessUnit& Target,const FEGCombatResolution& Receipt) override;
private:
    void Pay(float DeltaTime);
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Eden_Concerto final : public UGA_ProtectedUltimate
{
    GENERATED_BODY()
protected:
    virtual bool NeedsTarget() const override { return false; }
    virtual void Release(AEGChessUnit& Actor,AEGChessUnit* Victim) override;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGE_Aponia_Discipline final : public UGE_EGTimed
{
    GENERATED_BODY()
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Aponia_Discipline final : public UEGPassiveAbility
{
    GENERATED_BODY()
protected:
    virtual void BeginPassive() override;
    virtual void AfterDamage(AEGChessUnit& Source,AEGChessUnit& Target,const FEGCombatResolution& Receipt) override;
private:
    float NextLightning=0.f;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API AEGAponiaVerdict final : public AEGCombatObject
{
    GENERATED_BODY()
public:
    void Open(int32 Count,float Seconds,float PenaltyScale,float FinalScale,float Radius,FGameplayTag PenaltyCue,FGameplayTag FinalCue);
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
protected:
    virtual void Step(float DeltaTime) override;
private:
    int32 Left=0;
    float Next=0.f;
    float Interval=0.f;
    float Duration=0.f;
    float Strike=0.f;
    float Finisher=0.f;
    float Range=0.f;
    FGameplayTag Lightning;
    FGameplayTag Verdict;
    TArray<FActiveGameplayEffectHandle> Locks;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Aponia_Verdict final : public UGA_ProtectedUltimate
{
    GENERATED_BODY()
protected:
    virtual bool NeedsTarget() const override { return false; }
    virtual void Release(AEGChessUnit& Actor,AEGChessUnit* Victim) override;
};
