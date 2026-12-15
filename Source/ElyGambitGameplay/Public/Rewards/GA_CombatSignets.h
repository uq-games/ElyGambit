#pragma once

#include "CoreMinimal.h"
#include "Rewards/EGRewardPassive.h"
#include "GA_CombatSignets.generated.h"

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Reward_Deliverance final : public UEGRewardPassive
{
    GENERATED_BODY()
    virtual void Open() override;
    void OnAction(AEGChessUnit& Source,FGameplayTag Action);
    virtual void ModifyDamage(AEGChessUnit& From,AEGChessUnit& To,FEGDamageEvaluation& Hit) override;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Reward_Discipline final : public UEGRewardPassive
{
    GENERATED_BODY()
    virtual void Open() override;
    virtual void ModifyDamage(AEGChessUnit& From,AEGChessUnit& To,FEGDamageEvaluation& Hit) override;
    virtual void AfterDamage(AEGChessUnit& From,AEGChessUnit& To,const FEGCombatResolution& Hit) override;
    FGuid Last;
    int32 Chain=0;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Reward_Gold final : public UEGRewardPassive
{
    GENERATED_BODY()
    virtual void Open() override;
    virtual void EndPassive() override;
    UFUNCTION() void Paid(FGameplayEventData Event);
    void ManaGate(FGameplayTag Tag,int32 Count);
    FDelegateHandle Gate;
    float Deferred=0.f;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Reward_Helix final : public UEGRewardPassive
{
    GENERATED_BODY()
    virtual void Open() override;
    void OnAction(AEGChessUnit& Source,FGameplayTag Action);
    virtual void AfterDamage(AEGChessUnit& From,AEGChessUnit& To,const FEGCombatResolution& Hit) override;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Reward_Decimation final : public UEGRewardPassive
{
    GENERATED_BODY()
    virtual void Open() override;
    virtual void ModifyDamage(AEGChessUnit& From,AEGChessUnit& To,FEGDamageEvaluation& Hit) override;
    virtual void AfterDamage(AEGChessUnit& From,AEGChessUnit& To,const FEGCombatResolution& Hit) override;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Reward_Wisdom final : public UEGRewardPassive
{
    GENERATED_BODY()
    virtual void Open() override;
    virtual void AfterDamage(AEGChessUnit& From,AEGChessUnit& To,const FEGCombatResolution& Hit) override;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Reward_Setsuna final : public UEGRewardPassive
{
    GENERATED_BODY()
    virtual void Open() override;
    virtual void ModifyDamage(AEGChessUnit& From,AEGChessUnit& To,FEGDamageEvaluation& Hit) override;
    virtual void AfterDamage(AEGChessUnit& From,AEGChessUnit& To,const FEGCombatResolution& Hit) override;
};
