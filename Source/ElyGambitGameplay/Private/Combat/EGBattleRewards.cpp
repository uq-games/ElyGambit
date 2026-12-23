#include "Combat/EGBattleSubsystem.h"

#include "Board/EGChessUnit.h"
#include "Engine/World.h"
#include "Run/EGEconomySubsystem.h"
#include "Run/EGRunDirectorSubsystem.h"
#include "Run/EGStigmataSubsystem.h"

const UEGStigmataDataAsset* UEGBattleSubsystem::Reward(FName Id) const
{
	return ActiveRewards.FindRef(Id);
}

bool UEGBattleSubsystem::CollectRewards()
{
	const auto* Run = GetWorld()->GetSubsystem<UEGRunDirectorSubsystem>()->Run();
	const auto* Service = GetWorld()->GetSubsystem<UEGStigmataSubsystem>();
	const auto& Party = GetWorld()->GetSubsystem<UEGEconomySubsystem>()->Party();
	const auto& Owned = Service->Read();
	if (!Run || !Service->Validate(*Run, Owned))
	{
		return false;
	}
	ActiveIds.Reset();
	ActiveRewards.Reset();
	SharedProcs.Reset();
	RewardStats.Reset();
	RewardOrder.Reset();
	const FEGRewardLineup Lineup(Party);
	auto List = Owned.Acquired;
	if (!Owned.Route.IsNone())
	{
		List.Add(Owned.Route);
	}
	for (const auto Id : List)
	{
		const auto* Data = Run->Reward(Id);
		const auto* Set = Data ? Data->GrantedAbilitySet.Get() : nullptr;
		if (!Set || !Set->Matches(*Data) || !Set->CanGrant())
		{
			return false;
		}
		if (Data->Scope == EEGRewardScope::ClaimOnly || !Lineup.IsEffective(*Data))
		{
			continue;
		}
		if (ActiveIds.Contains(Set->SourceTag))
		{
			return false;
		}
		ActiveIds.Add(Set->SourceTag, Id);
		ActiveRewards.Add(Id, Data);
		RewardStats.Add(Id);
		RewardOrder.Add(Id);
	}
	return true;
}

bool UEGBattleSubsystem::GrantRewards(AEGChessUnit& Actor, bool bBefore)
{
	if (Actor.Team() != EEGTeam::Allies)
	{
		return true;
	}
	const auto& Spec = Actor.Spec();
	const auto Tag = Spec.Definition->HeroTag;
	for (const FName Id : RewardOrder)
	{
		const auto& Row = *ActiveRewards.FindChecked(Id);
		if (Row.bBeforeUnitAbilities != bBefore)
		{
			continue;
		}
		if (Row.Scope != EEGRewardScope::Army && (Spec.OwnerId.IsValid() || Spec.Definition->Role != EEGUnitRole::Hero))
		{
			continue;
		}
		if (Row.Scope == EEGRewardScope::Members && !Row.Prerequisites.HasTagExact(Tag))
		{
			continue;
		}
		if (Row.Scope == EEGRewardScope::Selected && !Row.Recipients.HasTagExact(Tag))
		{
			continue;
		}
		if (!Actor.GrantSet(TEGWriteKey<UEGBattleSubsystem>(), *Row.GrantedAbilitySet.Get(), true))
		{
			return false;
		}
	}
	return true;
}
