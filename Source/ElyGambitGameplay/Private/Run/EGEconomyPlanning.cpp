#include "Run/EGEconomySubsystem.h"

#include "Board/EGBoardNavigationSubsystem.h"
#include "Board/EGChessBoard.h"
#include "EGGameConfigDataAsset.h"
#include "Engine/World.h"
#include "Run/EGRunDirectorSubsystem.h"

using EResult = EEGOrderResult;

FEGUnitRecord& UEGEconomySubsystem::AddCard(FEGInventory& Inventory, UEGCardDataAsset* Base, int32 Paid)
{
	auto& R = Inventory.Party.Records.AddDefaulted_GetRef();
	R.Id = FGuid::NewGuid();
	R.BaseCard = Base;
	R.Card = Inventory.Party.Resolve(Base);
	R.PaidCost = Paid;
	R.Level = Inventory.Party.LevelFloor;
	return R;
}

bool UEGEconomySubsystem::Credit(FEGInventory& Candidate, int32 Amount)
{
	if (Amount < 0 || Candidate.Wallet.Gold > MAX_int32 - Amount)
	{
		return false;
	}
	Candidate.Wallet.Gold += Amount;
	return true;
}

void UEGEconomySubsystem::Roll(const UEGRunDataAsset& Campaign, FEGInventory& Candidate, int32 Corruption, bool bFirst)
{
	auto& W = Candidate.Wallet;
	++W.StockGeneration;
	W.Shop.Reset();
	W.ContaminatedSlot = INDEX_NONE;
	if (Campaign.CardPool.IsEmpty())
	{
		return;
	}
	TArray<UEGCardDataAsset*> Unowned;
	for (UEGCardDataAsset* Card : Campaign.CardPool)
	{
		if (!Candidate.Party.Records.ContainsByPredicate([Card](const auto& R) { return R.BaseCard == Card; }))
		{
			Unowned.Add(Card);
		}
	}
	bool bHasNew = false;
	for (int32 Slot = 0; Slot < EGGameData::Balance().ShopSlots; ++Slot)
	{
		auto* Card = Campaign.CardPool[W.Random.RandRange(0, Campaign.CardPool.Num() - 1)].Get();
		W.Shop.Add(Card);
		bHasNew |= Unowned.Contains(Card);
	}
	if (bFirst && !bHasNew && W.Shop.Num() && Unowned.Num())
	{
		W.Shop[0] = Unowned[W.Random.RandRange(0, Unowned.Num() - 1)];
	}

	// Single Bernoulli trial for the whole drawer. The conditional choice of
	// slot consumes only the secondary stream and cannot change the card pool.
	const int32 Chance = EGGameData::Balance().PollutionChance(Corruption);
	if (Chance > 0 && !W.Shop.IsEmpty())
	{
		const uint64 Cutoff = (uint64(Chance) << 32) / 100;
		if (uint64(W.PollutionRandom.GetUnsignedInt()) < Cutoff)
		{
			W.ContaminatedSlot = W.PollutionRandom.RandRange(0, W.Shop.Num() - 1);
		}
	}
}

bool UEGEconomySubsystem::PlanOpening(const UEGRunDataAsset& Campaign, int32 Seed, int32 Gold, FEGInventory& Out)
{
	if (Campaign.CardPool.IsEmpty() || Gold < 0)
	{
		return false;
	}
	FEGInventory Next;
	Next.Wallet.Random.Initialize(Seed);
	Next.Wallet.PollutionRandom.Initialize(Seed ^ 0x53484F50);
	Next.Wallet.Gold = Gold;
	for (UEGCardDataAsset* Starting : Campaign.StartingCards)
	{
		AddCard(Next, Starting, 0);
	}
	TArray<UEGCardDataAsset*> Candidates;
	for (UEGCardDataAsset* Card : Campaign.CardPool)
	{
		if (!Campaign.StartingCards.Contains(Card))
		{
			Candidates.Add(Card);
		}
	}
	for (int32 I = 0; I < Campaign.RandomOpeningCards; ++I)
	{
		if (Candidates.IsEmpty())
		{
			return false;
		}
		const auto Index = Next.Wallet.Random.RandRange(0, Candidates.Num() - 1);
		AddCard(Next, Candidates[Index], 0);
		Candidates.RemoveAt(Index);
	}
	if (!PlanStage(Campaign, 1, Campaign.StartingCorruption, Next))
	{
		return false;
	}
	Out = MoveTemp(Next);
	return true;
}

bool UEGEconomySubsystem::PlanStage(const UEGRunDataAsset& Campaign, int32 Number, int32 Corruption,
									  FEGInventory& Candidate)
{
	auto& W = Candidate.Wallet;
	const auto* Stage = Campaign.Stage(Number);
	if (!Stage || W.PreparationStage + 1 != Number || W.BonusRefreshes < 0 ||
		W.BonusRefreshes > MAX_int32 - EGGameData::Balance().BaseFreeRefreshesPerPreparation)
	{
		return false;
	}
	W.PreparationStage = Number;
	W.FreeRefreshes = EGGameData::Balance().BaseFreeRefreshesPerPreparation + W.BonusRefreshes;
	W.Population = FMath::Max(W.PopulationFloor, Stage->Population);
	if (!W.bShopLocked || W.Shop.IsEmpty())
	{
		Roll(Campaign, Candidate, Corruption, Number == 1);
	}
	else if (!EGGameData::Balance().PollutionChance(Corruption))
	{
		W.ContaminatedSlot = INDEX_NONE;
	}
	return W.Shop.Num() == EGGameData::Balance().ShopSlots;
}

bool UEGEconomySubsystem::CanSell(const UEGRunDataAsset& Campaign, const FEGUnitRecord& Record)
{
	return Record.BaseCard && !Campaign.StartingCards.Contains(Record.BaseCard);
}

bool UEGEconomySubsystem::PlanOverflow(const UEGRunDataAsset& Campaign, FEGInventory& Candidate)
{
	int32 Excess = Candidate.Party.HandCount() - Campaign.HandLimit;
	auto& Entries = Candidate.Party.Records;
	for (int32 I = Entries.Num() - 1; I >= 0 && Excess > 0; --I)
	{
		const auto& R = Entries[I];
		if (R.IsDeployed() || R.bOverflowProtected || !CanSell(Campaign, R))
		{
			continue;
		}
		if (!Credit(Candidate, EGGameData::Balance().SaleValue(R.PaidCost)))
		{
			return false;
		}
		Entries.RemoveAt(I);
		--Excess;
	}
	return Excess <= 0;
}

const FEGUnitRecord* UEGEconomySubsystem::MergeTarget(const FEGOrder& Order, int32* Gain) const
{
	if (Order.Revision != Serial || !GetWorld()->GetSubsystem<UEGRunDirectorSubsystem>()->CanEditBoard())
	{
		return nullptr;
	}
	const auto* Source = Order.Action == EEGOrder::Deploy ? Party().Find(Order.Unit) : nullptr;
	const auto* Card = Source && Source->Location == EEGLocation::Hand ? Source->BaseCard.Get() :
		Order.Action == EEGOrder::BuyAndDeploy ? ShopCard(Order.Slot) : nullptr;
	if (Card)
	{
		for (const auto& Row : Party().Records)
		{
			if (Row.IsDeployed() && Row.BaseCard == Card && Row.Hero())
			{
				const auto* Stats = Row.Hero()->FindStats();
				const int64 Levels = Stats ? int64(Stats->SameNameLevelGain) * (Source ? Source->Copies : 1) : 0;
				if (Levels > 0 && Levels <= MAX_int32 - Row.Level)
				{
					if (Gain)
					{
						*Gain = int32(Levels);
					}
					return &Row;
				}
			}
		}
	}
	return nullptr;
}

EResult UEGEconomySubsystem::Merge(FEGInventory& Next, FEGUnitRecord& Source, FEGUnitRecord& Target) const
{
	if (&Target == &Source || Source.BaseCard != Target.BaseCard || Source.Location != EEGLocation::Hand ||
		!Target.Hero() || !Source.Hero())
	{
		return EResult::Mismatched;
	}
	const auto* Stats = Target.Hero()->FindStats();
	if (!Stats || Stats->SameNameLevelGain < 1)
	{
		return EResult::InvalidCatalog;
	}
	const int64 Gain = int64(Stats->SameNameLevelGain) * Source.Copies;
	if (Gain > MAX_int32 - Target.Level || Source.Copies > MAX_int32 - Target.Copies ||
		Source.PaidCost > MAX_int64 - Target.PaidCost)
	{
		return EResult::ArithmeticOverflow;
	}
	Target.Level += static_cast<int32>(Gain);
	Target.Copies += Source.Copies;
	Target.PaidCost += Source.PaidCost;
	Target.bOverflowProtected |= Source.bOverflowProtected;
	const auto RemoveId = Source.Id;
	Next.Party.Records.RemoveAll([RemoveId](const auto& Row) { return Row.Id == RemoveId; });
	return EResult::Success;
}

EResult UEGEconomySubsystem::Deploy(FEGInventory& Next, FEGUnitRecord& Record, const FEGOrder& Order) const
{
	const auto* Board = GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->Board();
	if (!Board || !Board->CanDeploy(Order.Cell))
	{
		return EResult::InvalidCell;
	}
	auto& PartyState = Next.Party;
	if (Record.Location == EEGLocation::Hand)
	{
		// A deployed or benched copy owns the permanent progress, whichever cell receives the card.
		for (auto& Existing : PartyState.Records)
		{
			if (Existing.Location != EEGLocation::Hand && Existing.BaseCard == Record.BaseCard)
			{
				return Merge(Next, Record, Existing);
			}
		}
	}
	auto* At = PartyState.FindAt(Order.Cell);
	if (Order.Part != INDEX_NONE)
	{
		if (!Record.IsDeployed() || !Record.Devices.IsValidIndex(Order.Part))
		{
			return EResult::NotFound;
		}
		if (At)
		{
			return EResult::Occupied;
		}
		Record.Devices[Order.Part].Cell = Order.Cell;
		return EResult::Success;
	}
	if (At && At != &Record)
	{
		if (!Record.IsDeployed() || At->Cell != Order.Cell)
		{
			return EResult::Occupied;
		}
		Swap(At->Cell, Record.Cell);
		return EResult::Success;
	}
	if (At)
	{
		return EResult::Occupied;
	}
	if (!Record.IsDeployed() && PartyState.Count(EEGLocation::Board) >= Next.Wallet.Population)
	{
		return EResult::PopulationFull;
	}
	const bool bNew = !Record.IsDeployed();
	Record.Location = EEGLocation::Board;
	Record.Cell = Order.Cell;
	if (bNew && !Record.Hero()->DeviceOffsets.IsEmpty())
	{
		const auto* Rule = Record.Hero()->DeploymentRule.Get();
		if (!Rule)
		{
			return EResult::InvalidCatalog;
		}
		TArray<FIntPoint> Available;
		for (int32 Y = 0; Y < Board->PlayerRows; ++Y)
		{
			for (int32 X = 0; X < Board->Columns; ++X)
			{
				if (!PartyState.FindAt({X, Y}))
				{
					Available.Emplace(X, Y);
				}
			}
		}
		if (!Rule->GetDefaultObject<UEGDeploymentRule>()->Plan(Record.Cell, 1, Record.Hero()->DeviceOffsets, Available,
															   Record.Devices))
		{
			return EResult::Occupied;
		}
	}
	return EResult::Success;
}

#if WITH_DEV_AUTOMATION_TESTS
bool UEGEconomySubsystem::PlanReviewPIE(FEGInventory& Stock) const
{
	if (!GetWorld()->IsPlayInEditor() || Stock.Party.Records.Num() != 3) return false;
	// Never hand-place a reviewed unit. Vill-V's compound footprint, in particular,
	// requires two legal device cells as well as her own cell.
	for (int32 Index = 0; Index < 3; ++Index)
	{
		auto& Member = Stock.Party.Records[Index];
		auto Order = NewOrder(EEGOrder::Deploy, Member.Id);
		Order.Cell = FIntPoint(1 + 2 * Index, 1);
		if (Deploy(Stock, Member, Order) != EResult::Success || Stock.Party.Records.Num() != 3)
			return false;
	}
	return true;
}
#endif

EResult UEGEconomySubsystem::Plan(const FEGOrder& Order, FEGInventory& Next) const
{
	const auto* Director = GetWorld()->GetSubsystem<UEGRunDirectorSubsystem>();
	if (!Rules || !Director || !Director->CanTradeShop())
	{
		return EResult::WrongPhase;
	}
	if (Order.Revision != Serial)
	{
		return EResult::Stale;
	}
	Next = Snapshot();
	auto& W = Next.Wallet;
	auto& P = Next.Party;
	auto* Record = P.Find(Order.Unit);
	if (!Director->CanEditBoard())
	{
		const auto* To = P.Find(Order.Target);
		const bool bStock = Order.Action == EEGOrder::Buy || Order.Action == EEGOrder::Refresh ||
							Order.Action == EEGOrder::LockShop;
		const bool bHand = Record && !Record->IsDeployed() &&
			(Order.Action == EEGOrder::Sell || ((Order.Action == EEGOrder::Reorder || Order.Action == EEGOrder::Merge) &&
				To && !To->IsDeployed()));
		if (!bStock && !bHand)
		{
			return EResult::WrongPhase;
		}
	}
	switch (Order.Action)
	{
		case EEGOrder::Buy:
		case EEGOrder::BuyAndDeploy:
		{
			if (!W.Shop.IsValidIndex(Order.Slot) || !W.Shop[Order.Slot])
			{
				return EResult::NotFound;
			}
			if (Order.Slot == W.ContaminatedSlot)
			{
				return EResult::Contaminated;
			}
			auto* Base = W.Shop[Order.Slot].Get();
			auto* Actual = P.Resolve(Base);
			if (!Actual || Actual->Cost < 0)
			{
				return EResult::InvalidCatalog;
			}
			if (W.Gold < Actual->Cost)
			{
				return EResult::InsufficientGold;
			}
			if (Order.Action == EEGOrder::Buy && P.HandCount() >= Rules->HandLimit)
			{
				return EResult::HandFull;
			}
			W.Gold -= Actual->Cost;
			W.Shop[Order.Slot] = nullptr;
			auto& Entry = AddCard(Next, Base, Actual->Cost);
			if (Order.Action == EEGOrder::BuyAndDeploy)
			{
				return Deploy(Next, Entry, Order);
			}
			break;
		}
		case EEGOrder::Refresh:
		{
			const int32 Price = RefreshCost();
			if (W.Gold < Price)
			{
				return EResult::InsufficientGold;
			}
			if (W.FreeRefreshes > 0)
			{
				--W.FreeRefreshes;
			}
			W.Gold -= Price;
			Roll(*Rules, Next, Director->Corruption(), false);
			break;
		}
		case EEGOrder::LockShop:
			W.bShopLocked = !W.bShopLocked;
			break;
		case EEGOrder::Withdraw:
			if (!Record || !Record->IsDeployed())
			{
				return EResult::NotFound;
			}
			if (P.HandCount() >= Rules->HandLimit)
			{
				return EResult::HandFull;
			}
			Record->Location = EEGLocation::Reserve;
			Record->Cell = FIntPoint(INDEX_NONE, INDEX_NONE);
			Record->Devices.Reset();
			break;
		case EEGOrder::Sell:
			if (!Record)
			{
				return EResult::NotFound;
			}
			if (!CanSell(*Rules, *Record))
			{
				return EResult::Protected;
			}
			if (!Credit(Next, EGGameData::Balance().SaleValue(Record->PaidCost)))
			{
				return EResult::ArithmeticOverflow;
			}
			P.Records.RemoveAll([&Order](const auto& R) { return R.Id == Order.Unit; });
			break;
		case EEGOrder::Reorder:
		{
			auto* To = P.Find(Order.Target);
			if (!Record || !To || Record == To || Record->IsDeployed() || To->IsDeployed())
			{
				return EResult::NotFound;
			}
			Swap(*Record, *To);
			break;
		}
		case EEGOrder::Move:
		case EEGOrder::Deploy:
			if (!Record || (Order.Action == EEGOrder::Move) != Record->IsDeployed())
			{
				return EResult::NotFound;
			}
			return Deploy(Next, *Record, Order);
		case EEGOrder::Merge:
		{
			auto* To = P.Find(Order.Target);
			return Record && To ? Merge(Next, *Record, *To) : EResult::NotFound;
		}
		default:
			return EResult::NotFound;
	}
	return EResult::Success;
}
