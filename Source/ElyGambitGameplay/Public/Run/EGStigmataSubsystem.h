#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Run/EGRunTypes.h"
#include "EGStigmataSubsystem.generated.h"

// Read-only facts for one draw, combat deployment or UI refresh. Holding a hero
// qualifies a card for the pool, while only deployed tags activate its effect.
struct ELYGAMBITGAMEPLAY_API FEGRewardLineup
{
	explicit FEGRewardLineup(const FEGPartySnapshot& Party);
	bool CanOffer(const UEGStigmataDataAsset& Reward) const;
	bool IsEffective(const UEGStigmataDataAsset& Reward) const;

	const FGameplayTagContainer Held;
	const FGameplayTagContainer Deployed;
	const bool bHasDeployment;
};

USTRUCT()
struct ELYGAMBITGAMEPLAY_API FEGRewardOffer
{
	GENERATED_BODY()
	UPROPERTY()
	TArray<FName> Ids;
	UPROPERTY()
	bool bRoutes = false;
	UPROPERTY()
	int32 Stage = 0;
	UPROPERTY()
	FGuid RunId;
	UPROPERTY()
	int64 Revision = 0;
};

/** Offers are values and expire on any phase transition or restore. No direct mutations from views. */
UCLASS()
class ELYGAMBITGAMEPLAY_API UEGStigmataSubsystem final : public UWorldSubsystem
{
	GENERATED_BODY()
public:
	const FEGStigmataSnapshot& Read() const { return State; }
	const FEGRewardOffer& Offer() const { return Current; }
	bool Owns(FName Id) const;
	void UsedFreeRefresh(TEGWriteKey<UEGEconomySubsystem>, const UEGRunDataAsset& Run, int32 RemainingBeforeUse);
	static bool IsEffective(const UEGStigmataDataAsset& Reward, const FEGPartySnapshot& Party);
	static bool Draw(const UEGRunDataAsset& Run, const FEGPartySnapshot& Party, int32 Stage, FGuid RunId,
					 FEGStigmataSnapshot& Rewards, FEGRewardOffer& Out);
	static bool Validate(const UEGRunDataAsset& Run, const FEGStigmataSnapshot& Candidate);
	bool PlanGrant(const UEGRunDataAsset& Campaign, const UEGStigmataDataAsset& Reward, FEGInventory& Candidate) const;
	bool Claim(const UEGRunDataAsset& Run, FName Id, FGuid RunId, int32 Stage, int64 Revision,
			   FEGStigmataSnapshot& Next, FEGInventory& Inventory) const;
	void Publish(TEGWriteKey<UEGRunDirectorSubsystem>, FEGStigmataSnapshot Next, FEGRewardOffer Offer = {});
	TArray<const UEGStigmataDataAsset*> Active(const UEGRunDataAsset& Run, const FEGPartySnapshot& Party) const;
	virtual void Deinitialize() override;

private:
	UPROPERTY(Transient)
	FEGRewardOffer Current;
	UPROPERTY(Transient)
	FEGStigmataSnapshot State;
	int64 Sequence = 0;
};
