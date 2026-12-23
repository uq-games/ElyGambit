#pragma once

#include "CoreMinimal.h"
#include "GameplayEffectExecutionCalculation.h"
#include "Rewards/EGRewardPassive.h"
#include "GA_Bonds.generated.h"

UCLASS()
class ELYGAMBITGAMEPLAY_API UEGPeriodicBleedExecution final : public UGameplayEffectExecutionCalculation
{
	GENERATED_BODY()
	virtual void Execute_Implementation(const FGameplayEffectCustomExecutionParameters& Params,
										FGameplayEffectCustomExecutionOutput& Output) const override;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGE_Reward_Bleed final : public UGE_EGTimed
{
	GENERATED_BODY()
public:
	UGE_Reward_Bleed();
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Reward_Daybreak final : public UEGRewardPassive
{
	GENERATED_BODY()
	virtual void Open() override;
	virtual void ModifyDamage(AEGChessUnit& From, AEGChessUnit& To, FEGDamageEvaluation& Hit) override;
	virtual void AfterDamage(AEGChessUnit& From, AEGChessUnit& To, const FEGCombatResolution& Hit) override;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Reward_DuskStreet final : public UEGRewardPassive
{
	GENERATED_BODY()
	virtual void Open() override;
	void Resolved(AEGChessUnit& From, AEGChessUnit& Target, const FEGCombatResolution& Hit);
	void ShieldGone(const FGameplayEffectRemovalInfo& Info);
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Reward_Kindred final : public UEGRewardPassive
{
	GENERATED_BODY()
	virtual void Open() override;
	void OnAction(AEGChessUnit& Actor, FGameplayTag Tag);
	virtual void AfterDamage(AEGChessUnit& From, AEGChessUnit& To, const FEGCombatResolution& Hit) override;
	bool bArmed = false;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Reward_LastBanquet final : public UEGRewardPassive
{
	GENERATED_BODY()
	virtual void Open() override;
	void OnAction(AEGChessUnit& Actor, FGameplayTag Tag);
};
