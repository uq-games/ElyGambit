#include "Run/EGEconomySubsystem.h"
#include "Run/EGStigmataSubsystem.h"

#include "Board/EGBoardNavigationSubsystem.h"
#include "Board/EGChessBoard.h"
#include "Board/EGChessUnit.h"
#include "EGGameConfigDataAsset.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Run/EGRunDirectorSubsystem.h"
#include "Run/EGRunRosterSubsystem.h"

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

UEGCardDataAsset* UEGEconomySubsystem::ShopCard(int32 Index) const
{
	return State.Shop.IsValidIndex(Index) && Index != PollutedSlot() ? Party().Resolve(State.Shop[Index]) : nullptr;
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

bool UEGEconomySubsystem::Validate(const UEGRunDataAsset& Campaign, const FEGInventory& Candidate) const
{
	const auto& W = Candidate.Wallet;
	const auto& P = Candidate.Party;
	const auto* Stage = Campaign.Stage(W.PreparationStage);
	if (!Stage || W.Gold < 0 || W.FreeRefreshes < 0 || W.BonusRefreshes < 0 || W.PopulationFloor < 0 ||
		W.Population != FMath::Max(Stage->Population, W.PopulationFloor) ||
		P.Count(EEGLocation::Board) > W.Population || W.Shop.Num() != EGGameData::Balance().ShopSlots ||
		(W.ContaminatedSlot != INDEX_NONE && (!W.Shop.IsValidIndex(W.ContaminatedSlot) || !W.Shop[W.ContaminatedSlot])) ||
		P.LevelFloor < 1)
	{
		return false;
	}
	for (UEGCardDataAsset* Card : W.Shop)
	{
		if (Card && !Campaign.CardPool.Contains(Card))
		{
			return false;
		}
	}
	for (const auto& Unlock : P.Unlocked)
	{
		const auto* Base =
			Campaign.CardPool.FindByPredicate([&](const auto& C) { return C && C->CardTag == Unlock.Key; });
		if (!Base || !Unlock.Value || (*Base)->UpgradedCardAsset.Get() != Unlock.Value)
		{
			return false;
		}
	}
	TSet<FGuid> Seen;
	TSet<FGameplayTag> Unique;
	for (const auto& R : P.Records)
	{
		if (!R.Id.IsValid() || Seen.Contains(R.Id) || !R.BaseCard || !R.Hero() || R.Card != P.Resolve(R.BaseCard) ||
			!R.Hero()->FindStats() || R.Level < P.LevelFloor || R.Copies < 1 || R.PaidCost < 0 ||
			!FMath::IsFinite(R.PermanentAttack) || !FMath::IsFinite(R.PermanentHealth))
		{
			return false;
		}
		if (!Campaign.CardPool.Contains(R.BaseCard))
		{
			bool bGift = false;
			for (const FName Id : Campaign.RewardIds(true))
			{
				const auto* Reward = Campaign.Reward(Id);
				if (Reward && Reward->Grant == EEGRunGrant::FuseDeployed && Reward->GrantCard.Get() == R.BaseCard)
				{
					bGift = true;
				}
			}
			if (!bGift)
			{
				return false;
			}
		}
		Seen.Add(R.Id);
		if (R.Location != EEGLocation::Hand)
		{
			if (Unique.Contains(R.BaseCard->CardTag))
			{
				return false;
			}
			Unique.Add(R.BaseCard->CardTag);
		}
		if (R.Location != EEGLocation::Board && R.Location != EEGLocation::Hand && R.Location != EEGLocation::Reserve)
		{
			return false;
		}
		if (!R.IsDeployed() && (!R.Devices.IsEmpty() || R.Cell != FIntPoint(INDEX_NONE, INDEX_NONE)))
		{
			return false;
		}
		for (int32 I = 0; I < R.Devices.Num(); ++I)
		{
			const FGuid Device = DeviceId(R.Id, I);
			if (Seen.Contains(Device) || !R.Hero()->SummonUnits.IsValidIndex(I) || !R.Hero()->SummonUnits[I].IsValid())
			{
				return false;
			}
			Seen.Add(Device);
		}
	}
	TMap<FIntPoint, FGuid> Layout;
	return GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->MakeOccupancy(P, Layout);
}

EEGOrderResult UEGEconomySubsystem::Preview(const FEGOrder& Order) const
{
	if (bCommitting)
	{
		return EEGOrderResult::Busy;
	}
	FEGInventory PlanState;
	const auto Result = Plan(Order, PlanState);
	if (Result != EEGOrderResult::Success)
	{
		return Result;
	}
	return Validate(*Rules, PlanState) ? Result : EEGOrderResult::Occupied;
}

EEGOrderResult UEGEconomySubsystem::Execute(const FEGOrder& Order)
{
	if (bCommitting)
	{
		return EEGOrderResult::Busy;
	}
	TGuardValue<bool> Scope(bCommitting, true);
	FEGInventory Next;
	const auto Result = Plan(Order, Next);
	if (Result != EEGOrderResult::Success)
	{
		return Result;
	}
	if (!Validate(*Rules, Next))
	{
		return EEGOrderResult::Occupied;
	}
	auto* Service = Roster();
	const int32 FreeSlots = State.FreeRefreshes;
	if (!Service)
	{
		return EEGOrderResult::SpawnFailed;
	}
	if (GetWorld()->GetSubsystem<UEGRunDirectorSubsystem>()->Phase() == EEGRunPhase::Combat)
	{
		// Plan only accepts stock and non-deployed records here. Publishing a board would
		// re-prepare live actors, reset their ASCs and overwrite the battle's occupancy.
		State = MoveTemp(Next.Wallet);
		++Serial;
		Service->Publish(TEGWriteKey<UEGEconomySubsystem>(), Service->GetRunId(), MoveTemp(Next.Party));
	}
	else if (!Publish(*Rules, Service->GetRunId(), MoveTemp(Next)))
	{
		return EEGOrderResult::SpawnFailed;
	}
	if (Order.Action == EEGOrder::Refresh && FreeSlots > 0)
	{
		GetWorld()->GetSubsystem<UEGStigmataSubsystem>()->UsedFreeRefresh(TEGWriteKey<UEGEconomySubsystem>(), *Rules,
																		  FreeSlots);
	}
	OnChanged.Broadcast(Serial, Order.Action);
	return EEGOrderResult::Success;
}

bool UEGEconomySubsystem::Collect(TEGWriteKey<UEGBattleSubsystem>, int32 Amount)
{
	if (bCommitting || !Rules || Amount <= 0 || Amount > MAX_int32 - State.Gold)
	{
		return false;
	}
	TGuardValue<bool> Scope(bCommitting, true);
	State.Gold += Amount;
	OnChanged.Broadcast(++Serial, EEGOrder::Collect);
	return true;
}

bool UEGEconomySubsystem::Install(TEGWriteKey<UEGRunDirectorSubsystem>, const UEGRunDataAsset& Campaign, FGuid RunId,
								  const FEGInventory& Next)
{
	if (bCommitting || !Validate(Campaign, Next))
	{
		return false;
	}
	TGuardValue<bool> Scope(bCommitting, true);
	FEGInventory Copy = Next;
	return Publish(Campaign, RunId, MoveTemp(Copy));
}

bool UEGEconomySubsystem::Publish(const UEGRunDataAsset& Campaign, FGuid RunId, FEGInventory&& Next)
{
	auto* World = GetWorld();
	auto* Service = Roster();
	auto* Nav = World->GetSubsystem<UEGBoardNavigationSubsystem>();
	auto* Board = Nav->Board();
	TMap<FIntPoint, FGuid> Layout;
	if (!Service || !Board || !RunId.IsValid() || World->bIsTearingDown || !Nav->MakeOccupancy(Next.Party, Layout))
	{
		return false;
	}

	TArray<FEGUnitSpec> Planned;
	for (const auto& R : Next.Party.Records)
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
		Spec.bAwakened = R.IsAwakened();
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
			Part.Id = DeviceId(R.Id, I);
			Part.Part = I;
			Part.bInheritsVitals = true;
			Part.OwnerId = Part.CreditId = R.Id;
			Part.Definition = R.Hero()->SummonUnits[I].Get();
			Part.Level = R.Level;
			Part.bAwakened = R.IsAwakened();
			Part.Cell = R.Devices[I].Cell;
			Part.Stats = Part.Definition->EvaluateStats(Part.Level);
			if (!Part.IsValid())
			{
				return false;
			}
		}
	}

	// Failure during allocation leaves all live actors, money and RNG untouched.
	TMap<FGuid, TObjectPtr<AEGChessUnit>> Pending;
	TArray<AEGChessUnit*> Created;
	for (const auto& S : Planned)
	{
		auto* Actor = Unit(S.Id);
		if (!Actor)
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Params.ObjectFlags |= RF_Transient;
			if (UClass* Class = AEGChessUnit::ClassFor(*S.Definition))
			{
				Actor =
					World->SpawnActor<AEGChessUnit>(Class, Board->CellToWorld(S.Cell), FRotator::ZeroRotator, Params);
			}
			if (!IsValid(Actor))
			{
				for (auto* NewUnit : Created)
				{
					NewUnit->Destroy();
				}
				return false;
			}
			Actor->SetActorHiddenInGame(true);
			Created.Add(Actor);
		}
		Pending.Add(S.Id, Actor);
	}

	Swap(Avatars, Pending);
	Rules = &Campaign;
	State = MoveTemp(Next.Wallet);
	++Serial;
	Service->Publish(TEGWriteKey<UEGEconomySubsystem>(), RunId, MoveTemp(Next.Party));
	Nav->CommitOccupancy(TEGWriteKey<UEGEconomySubsystem>(), MoveTemp(Layout));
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
		const auto& Previous = Actor->Spec();
		if (Actor->Mode() != EEGUnitMode::Preparation || Previous.Id != S.Id || Previous.Definition != S.Definition ||
			Previous.Cell != S.Cell || Previous.Level != S.Level || Previous.bAwakened != S.bAwakened ||
			Previous.Stats.MaxHealth != S.Stats.MaxHealth || Previous.Stats.AttackPower != S.Stats.AttackPower)
		{
			Actor->Prepare(TEGWriteKey<UEGEconomySubsystem>(), S, Board->CellToWorld(S.Cell));
		}
	}
	return true;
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
	DestroyUnits();
	Super::Deinitialize();
}
