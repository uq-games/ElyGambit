#include "Run/EGStigmataSubsystem.h"
#include "Run/EGEconomySubsystem.h"
#include "EGGameConfigDataAsset.h"

void UEGStigmataSubsystem::UsedFreeRefresh(TEGWriteKey<UEGEconomySubsystem>, const UEGRunDataAsset& Run,
										   int32 RemainingBeforeUse)
{
	if (RemainingBeforeUse < 1)
	{
		return;
	}
	// Consume the ordinary allowance first. The last free slots are funded by the acquired rewards.
	int32 Slot = RemainingBeforeUse;
	for (auto Id : State.Acquired)
	{
		const auto* Reward = Run.Reward(Id);
		if (!Reward || Reward->ExtraRefreshes <= 0)
		{
			continue;
		}
		Slot -= Reward->ExtraRefreshes;
		if (Slot > 0)
		{
			continue;
		}
		auto& Total = State.RefreshSavings.FindOrAdd(Id);
		Total = int32(FMath::Min<int64>(MAX_int32, int64(Total) + EGGameData::Balance().RefreshCost));
		return;
	}
}

bool UEGStigmataSubsystem::Owns(FName Id) const
{
	return State.Owns(Id);
}

FEGRewardLineup::FEGRewardLineup(const FEGPartySnapshot& Party)
	: Held(Party.Tags(false)), Deployed(Party.Tags(true)), bHasDeployment(Party.Count(EEGLocation::Board) > 0)
{
}

bool FEGRewardLineup::CanOffer(const UEGStigmataDataAsset& Reward) const
{
	if (Reward.Grant == EEGRunGrant::Promote)
	{
		const auto* Base = Reward.GrantCard.Get();
		if (!Base || !Base->HeroAsset || !Base->UpgradedCardAsset.IsValid() ||
			!Held.HasTagExact(Base->HeroAsset->HeroTag))
		{
			return false;
		}
	}
	return Reward.MinimumHeld <= 0 || Held.FilterExact(Reward.Prerequisites).Num() >= Reward.MinimumHeld;
}

bool FEGRewardLineup::IsEffective(const UEGStigmataDataAsset& Reward) const
{
	if (!Deployed.HasAllExact(Reward.Prerequisites))
	{
		return false;
	}
	if (Reward.Grant == EEGRunGrant::FuseDeployed)
	{
		return bHasDeployment;
	}
	if (Reward.Grant != EEGRunGrant::Promote)
	{
		return true;
	}
	const auto* Base = Reward.GrantCard.Get();
	return Base && Base->HeroAsset && Deployed.HasTagExact(Base->HeroAsset->HeroTag);
}

bool UEGStigmataSubsystem::IsEffective(const UEGStigmataDataAsset& Reward, const FEGPartySnapshot& Party)
{
	return FEGRewardLineup(Party).IsEffective(Reward);
}

bool UEGStigmataSubsystem::Validate(const UEGRunDataAsset& Run, const FEGStigmataSnapshot& Candidate)
{
	TSet<FName> Unique;
	for (FName Id : Candidate.Acquired)
	{
		const auto* Reward = Run.Reward(Id);
		if (!Reward || Reward->RouteType == EEGRewardType::Route || Unique.Contains(Id))
		{
			return false;
		}
		Unique.Add(Id);
	}
	if (!Candidate.Route.IsNone())
	{
		const auto* Route = Run.Reward(Candidate.Route);
		if (!Route || Route->RouteType != EEGRewardType::Route)
		{
			return false;
		}
		Unique.Add(Candidate.Route);
	}
	const auto ValidLedger = [&Unique](const auto& Ledger)
	{
		for (const auto& Item : Ledger)
		{
			if (Item.Value < 0 || !Unique.Contains(Item.Key))
			{
				return false;
			}
		}
		return true;
	};
	return ValidLedger(Candidate.GoldEarned) && ValidLedger(Candidate.RefreshSavings);
}

namespace
{
	struct FWeightedSignet
	{
		FName Id;
		int32 Weight;
		bool bEffective;
	};
	using FSignetPool = TArray<FWeightedSignet, TInlineAllocator<24>>;

	FName PickSignet(FSignetPool& Pool, FRandomStream& Stream, bool bEffectiveOnly)
	{
		int64 Total = 0;
		for (const auto& Option : Pool)
		{
			if (!bEffectiveOnly || Option.bEffective)
			{
				Total += Option.Weight;
			}
		}
		if (Total <= 0 || Total > MAX_int32)
		{
			return NAME_None;
		}

		int32 Ticket = Stream.RandHelper(int32(Total));
		for (int32 Index = 0; Index < Pool.Num(); ++Index)
		{
			const auto& Option = Pool[Index];
			if (bEffectiveOnly && !Option.bEffective)
			{
				continue;
			}
			Ticket -= Option.Weight;
			if (Ticket < 0)
			{
				const FName Id = Option.Id;
				// Preserve catalog order, including after the first pick.
				// RemoveAtSwap would give the following ticket a different reward.
				Pool.RemoveAt(Index);
				return Id;
			}
		}
		return NAME_None;
	}
} // namespace

bool UEGStigmataSubsystem::Draw(const UEGRunDataAsset& Run, const FEGPartySnapshot& Party, int32 Stage, FGuid RunId,
								FEGStigmataSnapshot& Rewards, FEGRewardOffer& Out)
{
	const auto* Row = Run.Stage(Stage);
	if (!RunId.IsValid() || !Row || (!Row->bOfferSignet && !Row->bOfferRoute) || !Rewards.Route.IsNone())
	{
		return false;
	}
	FEGRewardOffer Next;
	Next.Stage = Stage;
	Next.RunId = RunId;
	Next.bRoutes = Row->bOfferRoute;
	if (Next.bRoutes)
	{
		Next.Ids = Run.RewardIds(true);
		if (Next.Ids.Num() != 3)
		{
			return false;
		}
		Out = MoveTemp(Next);
		return true;
	}

	const FEGRewardLineup Lineup(Party);
	FSignetPool Pool;
	for (FName Id : Run.RewardIds(false))
	{
		const auto* Slot = Run.StigmataCatalog->FindRow<FEGStigmataCatalogRow>(Id, TEXT("Reward"), false);
		const auto* Reward = Slot ? Slot->Reward.Get() : nullptr;
		if (Reward && Slot->Weight > 0 && !Rewards.Owns(Id) && Reward->LastOfferStage >= Stage &&
			Lineup.CanOffer(*Reward))
		{
			Pool.Add({Id, Slot->Weight, Lineup.IsEffective(*Reward)});
		}
	}
	// Keep both output and random stream local until all three draws succeed.
	auto Stream = Rewards.Random;
	for (int32 Pick = 0; Pick < 3; ++Pick)
	{
		const FName Chosen = PickSignet(Pool, Stream, Pick < 2);
		if (Chosen.IsNone())
		{
			return false;
		}
		Next.Ids.Add(Chosen);
	}
	for (int32 I = 2; I > 0; --I)
	{
		Next.Ids.Swap(I, Stream.RandHelper(I + 1));
	}
	Rewards.Random = Stream;
	Out = MoveTemp(Next);
	return true;
}

bool UEGStigmataSubsystem::Claim(const UEGRunDataAsset& Run, FName Id, FGuid RunId, int32 Stage, int64 Revision,
								 FEGStigmataSnapshot& Next, FEGInventory& Inventory) const
{
	if (!RunId.IsValid() || Current.RunId != RunId || Current.Stage != Stage || Revision != Current.Revision ||
		Current.Ids.Num() != 3 || !Current.Ids.Contains(Id) || Owns(Id))
	{
		return false;
	}
	const auto* Reward = Run.Reward(Id);
	if (!Reward || Current.bRoutes != (Reward->RouteType == EEGRewardType::Route))
	{
		return false;
	}
	auto Candidate = Inventory;
	if (!PlanGrant(Run, *Reward, Candidate))
	{
		return false;
	}
	auto Pending = State;
	if (Current.bRoutes)
	{
		Pending.Route = Id;
	}
	else
	{
		Pending.Acquired.Add(Id);
	}
	if (Reward->Grant == EEGRunGrant::Currency)
	{
		Pending.GoldEarned.Add(Id, Reward->GrantAmount);
	}
	if (!Validate(Run, Pending))
	{
		return false;
	}
	Inventory = MoveTemp(Candidate);
	Next = MoveTemp(Pending);
	return true;
}

void UEGStigmataSubsystem::Publish(TEGWriteKey<UEGRunDirectorSubsystem>, FEGStigmataSnapshot Next, FEGRewardOffer Offer)
{
	State = MoveTemp(Next);
	Offer.Revision = ++Sequence;
	Current = MoveTemp(Offer);
}

TArray<const UEGStigmataDataAsset*> UEGStigmataSubsystem::Active(const UEGRunDataAsset& Run,
																 const FEGPartySnapshot& Party) const
{
	TArray<const UEGStigmataDataAsset*> Out;
	const FEGRewardLineup Lineup(Party);
	for (FName Id : State.Acquired)
	{
		if (const auto* Entry = Run.Reward(Id); Entry && Lineup.IsEffective(*Entry))
		{
			Out.Add(Entry);
		}
	}
	if (!State.Route.IsNone())
	{
		if (const auto* Route = Run.Reward(State.Route))
		{
			Out.Add(Route);
		}
	}
	return Out;
}

void UEGStigmataSubsystem::Deinitialize()
{
	Current = {};
	State = {};
	Super::Deinitialize();
}
