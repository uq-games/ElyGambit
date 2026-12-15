#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "AbilitySystemComponent.h"
#include "Run/EGRunTypes.h"
#include "EGRewardGrant.generated.h"

/**
 * Short-lived, local transaction owner on the active board. Grants only claim abilities and never
 * exposes the live roster. Closing the session revokes every handle, including on a rejected plan.
 */
UCLASS(Transient)
class ELYGAMBITGAMEPLAY_API UEGRewardGrantASC final : public UAbilitySystemComponent
{
    GENERATED_BODY()
public:
    UPROPERTY(Transient) TObjectPtr<const UEGRunDataAsset> Campaign;
    UPROPERTY(Transient) TObjectPtr<const UEGStigmataDataAsset> Reward;
    UPROPERTY(Transient) FEGInventory Proposed;
    bool bApplied=false;
};

UCLASS(Abstract)
class ELYGAMBITGAMEPLAY_API UGA_RunReward : public UGameplayAbility
{
    GENERATED_BODY()
public:
    UGA_RunReward();
    virtual void ActivateAbility(FGameplayAbilitySpecHandle Handle,const FGameplayAbilityActorInfo* ActorInfo,
        FGameplayAbilityActivationInfo ActivationInfo,const FGameplayEventData* Trigger) override;
protected:
    virtual bool Apply(UEGRewardGrantASC& Claim,const UEGAbilitySet& Set) const PURE_VIRTUAL(UGA_RunReward::Apply,return false;);
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Run_Currency final : public UGA_RunReward
{
    GENERATED_BODY()
    virtual bool Apply(UEGRewardGrantASC& Claim,const UEGAbilitySet& Set) const override;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Run_Promote final : public UGA_RunReward
{
    GENERATED_BODY()
    virtual bool Apply(UEGRewardGrantASC& Claim,const UEGAbilitySet& Set) const override;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Run_Story final : public UGA_RunReward
{
    GENERATED_BODY()
    virtual bool Apply(UEGRewardGrantASC& Claim,const UEGAbilitySet& Set) const override;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Run_Fusion final : public UGA_RunReward
{
    GENERATED_BODY()
    virtual bool Apply(UEGRewardGrantASC& Claim,const UEGAbilitySet& Set) const override;
};
