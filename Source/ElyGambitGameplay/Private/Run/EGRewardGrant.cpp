#include "Run/EGRewardGrant.h"

#include "Board/EGBoardNavigationSubsystem.h"
#include "Board/EGChessBoard.h"
#include "EGGameplayTags.h"
#include "Engine/World.h"
#include "Run/EGEconomySubsystem.h"
#include "Run/EGStigmataSubsystem.h"

bool UEGStigmataSubsystem::PlanGrant(const UEGRunDataAsset& Run, const UEGStigmataDataAsset& Reward,
									 FEGInventory& Candidate) const
{
	auto* Board = GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->Board();
	const auto* Set = Reward.GrantedAbilitySet.Get();
	if (!IsValid(Board) || GetWorld()->bIsTearingDown || !Set || !Set->CanGrant() ||
		Set->SourceTag != Reward.StigmataTag)
	{
		return false;
	}
	if (Reward.Grant == EEGRunGrant::None)
	{
		return !Set->HasDomain(EEGGrantDomain::Claim);
	}
	auto* ASC = NewObject<UEGRewardGrantASC>(Board, NAME_None, RF_Transient);
	ASC->SetIsReplicated(false);
	ASC->SetReplicationMode(EGameplayEffectReplicationMode::Minimal);
	ASC->RegisterComponent();
	ASC->InitAbilityActorInfo(Board, Board);
	ASC->Campaign = &Run;
	ASC->Reward = &Reward;
	ASC->Proposed = Candidate;
	FEGAbilitySetHandles Lease;
	const bool bStaged = Set->GiveToAbilitySystem(*ASC, Lease, true, EEGGrantDomain::Claim) &&
						 Lease.Abilities.Num() == 1 && Lease.ActivateGrantedAbilities() && ASC->bApplied;
	Lease.TakeFromAbilitySystem(*ASC);
	if (bStaged)
	{
		Candidate = MoveTemp(ASC->Proposed);
	}
	ASC->ClearActorInfo();
	ASC->DestroyComponent();
	return bStaged;
}

UGA_RunReward::UGA_RunReward()
{
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalOnly;
	ReplicationPolicy = EGameplayAbilityReplicationPolicy::ReplicateNo;
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	SetAssetTags(FGameplayTagContainer(EGTags::AbilityClaim));
}

void UGA_RunReward::ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
									FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Trigger)
{
	auto* Claim = Cast<UEGRewardGrantASC>(Info->AbilitySystemComponent.Get());
	const auto* Set = Cast<UEGAbilitySet>(GetCurrentSourceObject());
	const bool bApplied = Claim && !Claim->bApplied && Claim->Campaign && Claim->Reward && Set &&
						  Claim->Reward->GrantedAbilitySet.Get() == Set && CommitAbility(Handle, Info, Activation) &&
						  Apply(*Claim, *Set);
	if (bApplied)
	{
		Claim->bApplied = true;
	}
	EndAbility(Handle, Info, Activation, false, !bApplied);
}

bool UGA_Run_Currency::Apply(UEGRewardGrantASC& Claim, const UEGAbilitySet& Set) const
{
	const auto& Rule = *Claim.Reward;
	auto& Wallet = Claim.Proposed.Wallet;
	if (Rule.Grant != EEGRunGrant::Currency || Rule.ExtraRefreshes < 0 ||
		Wallet.BonusRefreshes > MAX_int32 - Rule.ExtraRefreshes ||
		!UEGEconomySubsystem::Credit(Claim.Proposed, Rule.GrantAmount))
	{
		return false;
	}
	Wallet.BonusRefreshes += Rule.ExtraRefreshes;
	return true;
}

bool UGA_Run_Promote::Apply(UEGRewardGrantASC& Claim, const UEGAbilitySet& Set) const
{
	auto* Base = Claim.Reward->GrantCard.Get();
	auto& Party = Claim.Proposed.Party;
	if (Claim.Reward->Grant != EEGRunGrant::Promote || !Base || !Claim.Campaign->CardPool.Contains(Base) ||
		Party.Unlocked.Contains(Base->CardTag) || Base->UpgradeRequirement != Set.SourceTag)
	{
		return false;
	}
	auto* Form = Base->UpgradedCardAsset.Get();
	if (!Form || !Form->HeroAsset || !Base->HeroAsset || Form->HeroAsset != Base->HeroAsset->EnhancedHeroAsset.Get())
	{
		return false;
	}
	Party.Unlocked.Add(Base->CardTag, Form);
	for (auto& Entry : Party.Records)
	{
		if (Entry.BaseCard == Base)
		{
			Entry.Card = Form;
		}
	}
	return true;
}

bool UGA_Run_Story::Apply(UEGRewardGrantASC& Claim, const UEGAbilitySet& Set) const
{
	const int32 Capacity = FMath::RoundToInt(Set.Value(TEXT("RoutePopulation")));
	if (Claim.Reward->Grant != EEGRunGrant::AllCards || Claim.Reward->GrantAmount < 1 || Capacity < 1 ||
		Capacity > Claim.Campaign->CardPool.Num())
	{
		return false;
	}
	auto& Wallet = Claim.Proposed.Wallet;
	Wallet.PopulationFloor = FMath::Max(Wallet.PopulationFloor, Capacity);
	Wallet.Population = FMath::Max(Wallet.Population, Wallet.PopulationFloor);
	auto& Party = Claim.Proposed.Party;
	Party.LevelFloor = FMath::Max(Party.LevelFloor, Claim.Reward->GrantAmount);
	for (auto& Record : Party.Records)
	{
		Record.Level = FMath::Max(Record.Level, Party.LevelFloor);
	}
	for (UEGCardDataAsset* Card : Claim.Campaign->CardPool)
	{
		UEGEconomySubsystem::AddCard(Claim.Proposed, Card, 0);
	}
	return true;
}

bool UGA_Run_Fusion::Apply(UEGRewardGrantASC& Claim, const UEGAbilitySet& Set) const
{
	const int32 Multiplier = Claim.Reward->GrantAmount;
	auto* Result = Claim.Reward->GrantCard.Get();
	if (Claim.Reward->Grant != EEGRunGrant::FuseDeployed || !Result || !Result->HeroAsset || Multiplier < 1)
	{
		return false;
	}
	auto& Party = Claim.Proposed.Party;
	int64 Total = 0;
	for (const auto& Entry : Party.Records)
	{
		if (Entry.IsDeployed())
		{
			Total += Entry.Level;
		}
	}
	if (Total < 1 || Total > MAX_int32 / Multiplier)
	{
		return false;
	}
	Party.Records.RemoveAll([](const auto& Entry) { return Entry.IsDeployed(); });
	auto& Gift = UEGEconomySubsystem::AddCard(Claim.Proposed, Result, 0);
	Gift.Level = int32(Total) * Multiplier;
	Gift.bOverflowProtected = true;
	return true;
}
