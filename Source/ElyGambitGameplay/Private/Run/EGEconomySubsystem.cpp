#include "Run/EGEconomySubsystem.h"
#include "Run/EGStigmataSubsystem.h"

#include "Board/EGBoardNavigationSubsystem.h"
#include "Board/EGChessBoard.h"
#include "Board/EGChessUnit.h"
#include "Board/EGUnitSpawnBatch.h"
#include "EGGameConfigDataAsset.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Run/EGRunDirectorSubsystem.h"
#include "Run/EGRunPublication.h"
#include "Run/EGRunRosterSubsystem.h"

// Only exists while previewing or applying a single order on the game thread.
// The exact layout validated against the snapshot is the one committed to navigation.
struct UEGEconomySubsystem::FTransaction
{
	FEGInventory Inventory;
	TMap<FIntPoint, FGuid> Layout;
	bool bInventoryOnly = false;
};

namespace
{
	bool IsInventoryOnly(const FEGOrder& Order, const FEGPartySnapshot& Party)
	{
		switch (Order.Action)
		{
			case EEGOrder::Buy:
			case EEGOrder::Refresh:
			case EEGOrder::LockShop:
				return true;
			case EEGOrder::Sell:
			case EEGOrder::Merge:
			case EEGOrder::Reorder:
			{
				const auto* Source = Party.Find(Order.Unit);
				if (!Source || Source->IsDeployed())
				{
					return false;
				}
				if (Order.Action == EEGOrder::Sell)
				{
					return true;
				}
				const auto* Target = Party.Find(Order.Target);
				return Target && !Target->IsDeployed();
			}
			default:
				return false;
		}
	}
} // namespace

UEGRunRosterSubsystem* UEGEconomySubsystem::Roster() const
{
	const auto* GI = GetWorld()->GetGameInstance();
	return GI ? GI->GetSubsystem<UEGRunRosterSubsystem>() : nullptr;
}

const FEGPartySnapshot& UEGEconomySubsystem::Party() const
{
	static const FEGPartySnapshot Empty;
	const auto* Service = Roster();
	return Service ? Service->Read() : Empty;
}

FEGInventory UEGEconomySubsystem::Snapshot() const
{
	FEGInventory Result;
	Result.Party = Party();
	Result.Wallet = State;
	return Result;
}

int32 UEGEconomySubsystem::RefreshCost() const
{
	return State.FreeRefreshes > 0 ? 0 : EGGameData::Balance().RefreshCost;
}

int32 UEGEconomySubsystem::SaleValue(FGuid Id) const
{
	auto* Entry = Party().Find(Id);
	if (!Entry || !Rules || !CanSell(*Rules, *Entry))
	{
		return 0;
	}
	return EGGameData::Balance().SaleValue(Entry->PaidCost);
}

bool UEGEconomySubsystem::Protected(FGuid Id) const
{
	auto* Entry = Party().Find(Id);
	return Entry && Rules && !CanSell(*Rules, *Entry);
}

int32 UEGEconomySubsystem::PollutedSlot() const
{
	const int32 Index = State.ContaminatedSlot;
	return Rules && State.Shop.IsValidIndex(Index) && State.Shop[Index] ? Index : INDEX_NONE;
}

UEGCardDataAsset* UEGEconomySubsystem::BaseOffer(int32 Index) const
{
	return State.Shop.IsValidIndex(Index) && Index != PollutedSlot() ? State.Shop[Index].Get() : nullptr;
}

UEGCardDataAsset* UEGEconomySubsystem::ShopCard(int32 Index) const
{
	return Party().Resolve(BaseOffer(Index));
}

FGuid UEGEconomySubsystem::DeviceId(FGuid Id, int32 Part)
{
	return FGuid(Id.A, Id.B ^ 0xBBCA0D5Du, Id.C, Id.D ^ (uint32(Part) + 1u));
}

AEGChessUnit* UEGEconomySubsystem::Unit(FGuid Id) const
{
	const auto* Found = Avatars.Find(Id);
	return Found && IsValid(Found->Get()) ? Found->Get() : nullptr;
}

TArray<AEGChessUnit*> UEGEconomySubsystem::BoardUnits() const
{
	TArray<AEGChessUnit*> Result;
	for (const auto& R : Party().Records)
	{
		if (!R.IsDeployed())
		{
			continue;
		}
		if (auto* Main = Unit(R.Id))
		{
			Result.Add(Main);
		}
		for (int32 Part = 0; Part < R.Devices.Num(); ++Part)
		{
			if (auto* Device = Unit(DeviceId(R.Id, Part)))
			{
				Result.Add(Device);
			}
		}
	}
	return Result;
}

FEGOrder UEGEconomySubsystem::NewOrder(EEGOrder Action, FGuid Id) const
{
	FEGOrder Order;
	Order.Action = Action;
	Order.Revision = Revision();
	Order.Unit = Id;
	return Order;
}

EEGOrderResult UEGEconomySubsystem::Plan(const FEGOrder& Order, FTransaction& Out) const
{
	const auto* Director = GetWorld()->GetSubsystem<UEGRunDirectorSubsystem>();
	if (!Rules || !Director || !Director->CanTradeShop())
	{
		return EEGOrderResult::WrongPhase;
	}
	if (Order.Revision != Serial)
	{
		return EEGOrderResult::Stale;
	}

	Out.Inventory = Snapshot();
	Out.bInventoryOnly = IsInventoryOnly(Order, Out.Inventory.Party);
	if (!Out.bInventoryOnly && !Director->CanEditBoard())
	{
		return EEGOrderResult::WrongPhase;
	}

	const auto Result = ApplyOrder(Order, Out.Inventory, Director->Corruption());
	if (Result != EEGOrderResult::Success)
	{
		return Result;
	}
	return ValidateLayout(*Rules, Out.Inventory, Out.Layout) ? Result : EEGOrderResult::Occupied;
}

EEGOrderResult UEGEconomySubsystem::Preview(const FEGOrder& Order) const
{
	FTransaction Candidate;
	return bCommitting ? EEGOrderResult::Busy : Plan(Order, Candidate);
}

EEGOrderResult UEGEconomySubsystem::Execute(const FEGOrder& Order)
{
	if (bCommitting)
	{
		return EEGOrderResult::Busy;
	}
	TGuardValue<bool> Scope(bCommitting, true);
	FTransaction Candidate;
	const auto Result = Plan(Order, Candidate);
	if (Result != EEGOrderResult::Success)
	{
		return Result;
	}

	const int32 FreeSlots = State.FreeRefreshes;
	const bool bDeploymentChanged = !Candidate.bInventoryOnly;
	auto* Service = Roster();
	if (!Service || !Publish(*Service, *Rules, Service->GetRunId(), MoveTemp(Candidate)))
	{
		return EEGOrderResult::SpawnFailed;
	}
	if (Order.Action == EEGOrder::Refresh && FreeSlots > 0)
	{
		GetWorld()->GetSubsystem<UEGStigmataSubsystem>()->UsedFreeRefresh(TEGWriteKey<UEGEconomySubsystem>(), *Rules,
																		  FreeSlots);
	}
	NotifyOrder(Order.Action, bDeploymentChanged);
	return EEGOrderResult::Success;
}

void UEGEconomySubsystem::NotifyOrder(EEGOrder Action, bool bDeploymentChanged)
{
	// The revision has already committed. Keep it and its actors alive for
	// the entire broadcast, even when a listener asks to leave the board.
	check(bCommitting);
	UEGRunDirectorSubsystem::FPublication Scope(*GetWorld()->GetSubsystem<UEGRunDirectorSubsystem>());
	if (bDeploymentChanged)
	{
		OnDeploymentChanged.Broadcast();
	}
	if (!Scope.Cancelled())
	{
		OnChanged.Broadcast(Serial, Action);
	}
}

bool UEGEconomySubsystem::Collect(TEGWriteKey<UEGBattleSubsystem>, int32 Amount)
{
	if (bCommitting || !Rules || Amount <= 0 || Amount > MAX_int32 - State.Gold)
	{
		return false;
	}
	TGuardValue<bool> Scope(bCommitting, true);
	State.Gold += Amount;
	++Serial;
	NotifyOrder(EEGOrder::Collect, false);
	return true;
}

bool UEGEconomySubsystem::Install(TEGWriteKey<UEGRunDirectorSubsystem>, const UEGRunDataAsset& Campaign, FGuid RunId,
								  FEGInventory Next)
{
	if (bCommitting)
	{
		return false;
	}
	TGuardValue<bool> Scope(bCommitting, true);
	FTransaction Candidate;
	Candidate.Inventory = MoveTemp(Next);
	auto* Service = Roster();
	return Service && ValidateLayout(Campaign, Candidate.Inventory, Candidate.Layout) &&
		   Publish(*Service, Campaign, RunId, MoveTemp(Candidate));
}

namespace
{
	bool BuildFormation(const FEGPartySnapshot& Party, TArray<FEGUnitSpec>& Planned)
	{
		Planned.Reserve(Party.Records.Num());
		for (const auto& R : Party.Records)
		{
			if (!R.IsDeployed())
			{
				continue;
			}
			auto& Spec = Planned.AddDefaulted_GetRef();
			Spec.Id = Spec.CreditId = R.Id;
			Spec.Definition = R.Hero();
			Spec.Level = R.Level;
			Spec.Cell = R.Cell;
			const bool bAwakened = R.IsAwakened();
			Spec.bAwakened = bAwakened;
			Spec.Stats = Spec.Definition->EvaluateStats(Spec.Level);
			Spec.Stats.MaxHealth += R.PermanentHealth;
			Spec.Stats.AttackPower += R.PermanentAttack;
			if (!Spec.IsValid())
			{
				return false;
			}
			for (int32 I = 0; I < R.Devices.Num(); ++I)
			{
				auto& Part = Planned.AddDefaulted_GetRef();
				Part.Id = UEGEconomySubsystem::DeviceId(R.Id, I);
				Part.Part = I;
				Part.bInheritsVitals = true;
				Part.OwnerId = Part.CreditId = R.Id;
				Part.Definition = R.Hero()->SummonUnits[I].Get();
				Part.Level = R.Level;
				Part.bAwakened = bAwakened;
				Part.Cell = R.Devices[I].Cell;
				Part.Stats = Part.Definition->EvaluateStats(Part.Level);
				if (!Part.IsValid())
				{
					return false;
				}
			}
		}

		return true;
	}
} // namespace

void UEGEconomySubsystem::PublishInventory(UEGRunRosterSubsystem& Service, FGuid RunId, FEGInventory&& Next)
{
	State = MoveTemp(Next.Wallet);
	++Serial;
	Service.Publish(TEGWriteKey<UEGEconomySubsystem>(), RunId, MoveTemp(Next.Party));
}

bool UEGEconomySubsystem::Publish(UEGRunRosterSubsystem& Service, const UEGRunDataAsset& Campaign, FGuid RunId,
								  FTransaction&& Transaction)
{
	auto* World = GetWorld();
	if (!RunId.IsValid() || World->bIsTearingDown)
	{
		return false;
	}
	auto& Next = Transaction.Inventory;
	if (Transaction.bInventoryOnly)
	{
		// Never re-prepare a live actor, reset its ASC or replace combat occupancy during trade.
		PublishInventory(Service, RunId, MoveTemp(Next));
		return true;
	}

	// Spawn, preparation and EndPlay may synchronously request a stop.
	// Keep both the old actors and staged batch valid through publication.
	auto* Director = World->GetSubsystem<UEGRunDirectorSubsystem>();
	if (!Director || Director->RunId() != RunId)
	{
		return false;
	}
	UEGRunDirectorSubsystem::FPublication Scope(*Director);
	auto* Nav = World->GetSubsystem<UEGBoardNavigationSubsystem>();
	auto* Board = Nav->Board();
	TArray<FEGUnitSpec> Planned;
	if (!Board || !BuildFormation(Next.Party, Planned))
	{
		return false;
	}

	TMap<FGuid, TObjectPtr<AEGChessUnit>> Pending;
	Pending.Reserve(Planned.Num());
	FEGUnitSpawnBatch Batch(*Board);
	for (const auto& S : Planned)
	{
		auto* Actor = Unit(S.Id);
		if (!Actor)
		{
			Actor = Batch.Spawn(S);
		}
		if (!IsValid(Actor) || Scope.Cancelled())
		{
			return false;
		}
		Pending.Add(S.Id, Actor);
	}
	Swap(Avatars, Pending);
	Batch.Commit();
	Rules = &Campaign;
	PublishInventory(Service, RunId, MoveTemp(Next));
	Nav->CommitOccupancy(TEGWriteKey<UEGEconomySubsystem>(), MoveTemp(Transaction.Layout));
	for (auto& Pair : Pending)
	{
		if (!Avatars.Contains(Pair.Key) && IsValid(Pair.Value))
		{
			Pair.Value->Destroy();
		}
	}
	for (const auto& S : Planned)
	{
		auto* Actor = Unit(S.Id);
		if (!Actor || Scope.Cancelled())
		{
			return false;
		}
		const auto& Previous = Actor->Spec();
		if (Actor->Mode() != EEGUnitMode::Preparation || Previous.Id != S.Id || Previous.Definition != S.Definition ||
			Previous.Cell != S.Cell || Previous.Level != S.Level || Previous.bAwakened != S.bAwakened ||
			Previous.Stats.MaxHealth != S.Stats.MaxHealth || Previous.Stats.AttackPower != S.Stats.AttackPower)
		{
			Actor->Prepare(TEGWriteKey<UEGEconomySubsystem>(), S, Board->CellToWorld(S.Cell));
		}
	}
	return !Scope.Cancelled();
}

void UEGEconomySubsystem::DestroyUnits()
{
	TGuardValue<bool> Scope(bCommitting, true);
	auto Previous = MoveTemp(Avatars);
	for (auto& Pair : Previous)
	{
		if (IsValid(Pair.Value))
		{
			Pair.Value->Destroy();
		}
	}
	Rules = nullptr;
	State = FEGEconomySnapshot();
}

void UEGEconomySubsystem::ReleaseBoard(TEGWriteKey<UEGRunDirectorSubsystem>)
{
	DestroyUnits();
	if (auto* Nav = GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>())
	{
		Nav->CommitOccupancy(TEGWriteKey<UEGEconomySubsystem>(), {});
	}
}

void UEGEconomySubsystem::Deinitialize()
{
	OnChanged.Clear();
	OnDeploymentChanged.Clear();
	DestroyUnits();
	Super::Deinitialize();
}
