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
	return !Id.IsNone() && (State.Acquired.Contains(Id) || State.Route == Id);
}

bool UEGStigmataSubsystem::IsEffective(const UEGStigmataDataAsset& Reward, const FEGPartySnapshot& Party)
{
	const auto Tags = Party.Tags(true);
	if (!Tags.HasAllExact(Reward.Prerequisites))
	{
		return false;
	}
	if (Reward.Grant == EEGRunGrant::FuseDeployed)
	{
		return Party.Count(EEGLocation::Board) > 0;
	}
	if (Reward.Grant != EEGRunGrant::Promote)
	{
		return true;
	}
	const auto* Base = Reward.GrantCard.Get();
	return Base && Base->HeroAsset && Tags.HasTagExact(Base->HeroAsset->HeroTag);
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
	for (const auto& Item : Candidate.GoldEarned)
	{
		if (Item.Value < 0 || !Unique.Contains(Item.Key))
		{
			return false;
		}
	}
	for (const auto& Item : Candidate.RefreshSavings)
	{
		if (Item.Value < 0 || !Unique.Contains(Item.Key))
		{
			return false;
		}
	}
	return true;
}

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

	TArray<FName> Pool, Effective;
	auto Stream = Rewards.Random;
	const auto Held = Party.Tags(false);
	for (auto Id : Run.RewardIds(false))
	{
		const auto* Reward = Run.Reward(Id);
		if (!Reward || Rewards.Acquired.Contains(Id) || Reward->LastOfferStage < Stage)
		{
			continue;
		}
		if (Reward->Grant == EEGRunGrant::Promote)
		{
			const auto* Base = Reward->GrantCard.Get();
			if (!Base || !Base->HeroAsset || !Base->UpgradedCardAsset.IsValid() ||
				!Held.HasTagExact(Base->HeroAsset->HeroTag))
			{
				continue;
			}
		}
		if (Held.FilterExact(Reward->Prerequisites).Num() < Reward->MinimumHeld)
		{
			continue;
		}
		Pool.Add(Id);
		if (IsEffective(*Reward, Party))
		{
			Effective.Add(Id);
		}
	}
	if (Effective.Num() < 2 || Pool.Num() < 3)
	{
		return false;
	}
	for (int32 Pick = 0; Pick < 3; ++Pick)
	{
		auto& Eligible = Pick < 2 ? Effective : Pool;
		auto Weight = [&](FName Id)
		{
			const auto* Slot = Run.StigmataCatalog->FindRow<FEGStigmataCatalogRow>(Id, TEXT("Reward"), false);
			return Slot ? FMath::Max(Slot->Weight, 0) : 0;
		};
		int64 Sum = 0;
		for (auto Id : Eligible)
		{
			Sum += Weight(Id);
		}
		if (Sum <= 0 || Sum > MAX_int32)
		{
			return false;
		}
		int32 Drawn = Stream.RandHelper(int32(Sum));
		FName Chosen = NAME_None;
		for (auto Id : Eligible)
		{
			Drawn -= Weight(Id);
			if (Drawn < 0)
			{
				Chosen = Id;
				break;
			}
		}
		if (Chosen.IsNone())
		{
			return false;
		}
		Next.Ids.Add(Chosen);
		Effective.RemoveSingle(Chosen);
		Pool.RemoveSingle(Chosen);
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
	for (FName Id : State.Acquired)
	{
		if (const auto* Entry = Run.Reward(Id); Entry && IsEffective(*Entry, Party))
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
