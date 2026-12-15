#pragma once

#include "CoreMinimal.h"
#include "Combat/EGCombatObject.h"
#include "GAS/EGGameplayAbility.h"
#include "GA_Sakura.generated.h"

UCLASS()
class ELYGAMBITGAMEPLAY_API AEGDelayedSlash final : public AEGCombatObject
{
    GENERATED_BODY()
public:
    void Mark(const TArray<AEGChessUnit*>& Targets,const UEGAbilitySet& Tuning,bool bUltimate);
protected:
    virtual void Step(float DeltaTime) override;
private:
    UPROPERTY(Transient) TArray<TWeakObjectPtr<AEGChessUnit>> Locked;
    UPROPERTY(Transient) TObjectPtr<const UEGAbilitySet> Data;
    bool bFan=false;
    float Delay=0.f;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Sakura_Evade final : public UEGPassiveAbility
{
    GENERATED_BODY()
protected:
    virtual void BeginPassive() override;
    virtual void ModifyDamage(AEGChessUnit& Source,AEGChessUnit& Target,FEGDamageEvaluation& Hit) override;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Sakura_Counter final : public UGA_BasicAttack
{
    GENERATED_BODY()
protected:
    virtual void Release(AEGChessUnit& Actor,AEGChessUnit* Victim) override;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Sakura_Sheath final : public UGA_ProtectedUltimate
{
    GENERATED_BODY()
protected:
    virtual bool CanStart(const AEGChessUnit& Actor) const override;
    virtual bool NeedsTarget() const override { return false; }
    virtual void BeginCast() override;
    virtual void Release(AEGChessUnit& Actor,AEGChessUnit* Victim) override;
private:
    FVector Facing=FVector::ForwardVector;
    FVector Origin=FVector::ZeroVector;
};
