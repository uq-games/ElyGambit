#include "Board/EGBoardNavigationSubsystem.h"
#include "Board/EGBoardTraversal.h"
#include "Algo/Reverse.h"
#include "EGGameplayTags.h"
#include "AbilitySystemComponent.h"

#include "GAS/EGCombatEffects.h"
#include "Board/EGChessBoard.h"
#include "Board/EGChessUnit.h"

bool UEGBoardNavigationSubsystem::RegisterBoard(AEGChessBoard& InBoard)
{
	if (GetWorld() != InBoard.GetWorld() || (Grid.IsValid() && Grid.Get() != &InBoard) || InBoard.Columns < 1 ||
		InBoard.Columns > 64 || InBoard.Rows < 2 || InBoard.Rows > 64 || InBoard.PlayerRows <= 0 ||
		InBoard.PlayerRows * 2 > InBoard.Rows || !(InBoard.CellWidth > 0 && InBoard.CellDepth > 0))
	{
		return false;
	}
	Grid = &InBoard;
	return true;
}

void UEGBoardNavigationSubsystem::UnregisterBoard(AEGChessBoard& Owner)
{
	if (Grid.Get(true) != &Owner)
	{
		return;
	}
	ResetBoard();
}

void UEGBoardNavigationSubsystem::ResetBoard()
{
	Dividers.Reset();
	Occupied.Reset();
	Agents.Reset();
	Claims.Reset();
	Grid.Reset();
	bHalted = false;
}

void UEGBoardNavigationSubsystem::Deinitialize()
{
	ResetBoard();
	Super::Deinitialize();
}

FGuid UEGBoardNavigationSubsystem::Occupant(FIntPoint Cell) const
{
	return Occupied.FindRef(Cell);
}

bool UEGBoardNavigationSubsystem::MakeOccupancy(const FEGPartySnapshot& Party, TMap<FIntPoint, FGuid>& Out) const
{
	if (!Grid.IsValid())
	{
		return false;
	}
	TMap<FIntPoint, FGuid> Candidate;
	for (const auto& R : Party.Records)
	{
		if (!R.IsDeployed())
		{
			continue;
		}
		if (!R.Id.IsValid() || !R.Hero() || R.Devices.Num() != R.Hero()->DeviceOffsets.Num())
		{
			return false;
		}
		auto Cells = Grid->Footprint(R.Cell, R.Hero()->PlacementFootprint);
		if (Cells.IsEmpty())
		{
			return false;
		}
		for (int32 I = 0; I < R.Devices.Num(); ++I)
		{
			if (R.Devices[I].Slot != I)
			{
				return false;
			}
			Cells.Add(R.Devices[I].Cell);
		}
		for (auto Cell : Cells)
		{
			if (!Grid->CanDeploy(Cell) || Candidate.Contains(Cell))
			{
				return false;
			}
			Candidate.Add(Cell, R.Id);
		}
	}
	Out = MoveTemp(Candidate);
	return true;
}

void UEGBoardNavigationSubsystem::CommitOccupancy(TEGWriteKey<UEGEconomySubsystem>, TMap<FIntPoint, FGuid>&& Next)
{
	Occupied = MoveTemp(Next);
}

bool UEGBoardNavigationSubsystem::FindPath(FIntPoint Start, FIntPoint Goal, const TSet<FIntPoint>& Blocked,
										   TArray<FIntPoint>& Path) const
{
	Path.Reset();
	if (!Grid.IsValid() || !Grid->IsCell(Start) || !Grid->IsCell(Goal) || Blocked.Contains(Goal))
	{
		return false;
	}
	const auto Distance = [](FIntPoint A, FIntPoint B)
	{
		const int32 X = FMath::Abs(A.X - B.X), Y = FMath::Abs(A.Y - B.Y);
		return FMath::Max(X, Y) * EGBoardTraversal::Straight +
			   FMath::Min(X, Y) * (EGBoardTraversal::Diagonal - EGBoardTraversal::Straight);
	};
	struct FNode
	{
		FIntPoint Parent = FIntPoint::ZeroValue;
		int32 Cost = MAX_int32;
		bool bClosed = false;
	};
	const int32 Columns = Grid->Columns;
	TArray<FNode, TInlineAllocator<64>> Nodes;
	Nodes.SetNum(Columns * Grid->Rows);
	auto Node = [&](FIntPoint C) -> FNode& { return Nodes[C.Y * Columns + C.X]; };
	auto Clear = [&](FIntPoint C) { return Grid->IsCell(C) && !Blocked.Contains(C) && SameRegion(Start, C); };
	TArray<FIntPoint, TInlineAllocator<64>> Open;
	Open.Add(Start);
	Node(Start).Cost = 0;
	while (!Open.IsEmpty())
	{
		const int32 Best = EGBoardTraversal::CheapestIndex(Open, [&](FIntPoint Cell)
														   { return Node(Cell).Cost + Distance(Cell, Goal); });
		const FIntPoint From = Open[Best];
		Open.RemoveAt(Best);
		if (From == Goal)
		{
			for (FIntPoint Cell = Goal; Cell != Start; Cell = Node(Cell).Parent)
			{
				Path.Add(Cell);
			}
			Algo::Reverse(Path);
			return true;
		}
		Node(From).bClosed = true;
		EGBoardTraversal::VisitSteps(From, Clear,
									 [&](FIntPoint To, int32 Step)
									 {
										 auto& Next = Node(To);
										 const int32 Cost = Node(From).Cost + Step;
										 if (Next.bClosed || Cost >= Next.Cost)
										 {
											 return;
										 }
										 if (Next.Cost == MAX_int32)
										 {
											 Open.Add(To);
										 }
										 Next.Cost = Cost;
										 Next.Parent = From;
									 });
	}
	return false;
}

bool UEGBoardNavigationSubsystem::IsOpen(FIntPoint Cell, const AEGChessUnit* Ignore) const
{
	if (!Grid.IsValid() || !Grid->IsCell(Cell))
	{
		return false;
	}
	if (Ignore && !Allows(Ignore->Team(), Grid->CellToWorld(Cell), Ignore->Radius()))
	{
		return false;
	}
	if (const auto* Owner = Claims.Find(Cell); Owner && Owner->IsValid() && Owner->Get() != Ignore)
	{
		return false;
	}
	for (const auto& Entry : Agents)
	{
		const auto* Other = Entry.Unit.Get();
		FIntPoint At;
		if (Other && Other != Ignore && Other->IsFighting() &&
			(Entry.From == Cell || Entry.Next == Cell || Entry.Destination == Cell ||
			 (Grid->WorldToCell(Other->GroundPosition(), At) && At == Cell)))
		{
			return false;
		}
	}
	return true;
}

bool UEGBoardNavigationSubsystem::Reserve(AEGChessUnit& Unit, FIntPoint Cell)
{
	if (!Find(Unit) || !Unit.IsFighting() || !IsOpen(Cell, &Unit))
	{
		return false;
	}
	Release(Unit);
	Claims.Add(Cell, &Unit);
	return true;
}

bool UEGBoardNavigationSubsystem::LandingCell(AEGChessUnit& Unit, FVector Destination, FIntPoint& Result) const
{
	if (!Grid.IsValid() || !Unit.IsFighting() || Destination.ContainsNaN())
	{
		return false;
	}
	double Best = DBL_MAX;
	for (int32 Y = 0; Y < Grid->Rows; ++Y)
	{
		for (int32 X = 0; X < Grid->Columns; ++X)
		{
			const FIntPoint Cell(X, Y);
			const double Cost = FVector::DistSquared2D(Destination, Grid->CellToWorld(Cell));
			if (Cost < Best && IsOpen(Cell, &Unit))
			{
				Best = Cost;
				Result = Cell;
			}
		}
	}
	return Best < DBL_MAX;
}

bool UEGBoardNavigationSubsystem::Ride(AEGChessUnit& Rider, AEGChessUnit& Carrier, FVector Start, float Alpha)
{
	if (!Grid.IsValid() || !Carrier.IsFighting() || !Rider.IsFighting() || Rider.Round() != Carrier.Round() ||
		Rider.Id() != Carrier.Spec().OwnerId || !Find(Carrier) || Start.ContainsNaN() || !FMath::IsFinite(Alpha) ||
		!Rider.GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateRider))
	{
		return false;
	}
	// The carrier is the sole participant in avoidance, reservations and occupancy.
	if (Find(Rider))
	{
		UnregisterAgent(Rider);
	}
	const FVector To = Carrier.GroundPosition();
	Rider.Face(To);
	Rider.Warp(TEGWriteKey<UEGBoardNavigationSubsystem>(), FMath::Lerp(Start, To, FMath::Clamp(Alpha, 0.f, 1.f)));
	return true;
}

bool UEGBoardNavigationSubsystem::Relocate(AEGChessUnit& Unit, FVector Location)
{
	FIntPoint Cell;
	if (!Find(Unit) || !LandingCell(Unit, Location, Cell))
	{
		return false;
	}
	Stop(Unit);
	Release(Unit);
	Unit.Warp(TEGWriteKey<UEGBoardNavigationSubsystem>(), Grid->CellToWorld(Cell));
	FEGCombatEffects::Cue(Unit, Unit, EGTags::GameplayCueBoardTeleport, 1.f, Unit.GroundPosition());
	return true;
}

void UEGBoardNavigationSubsystem::Release(AEGChessUnit& Unit)
{
	for (auto It = Claims.CreateIterator(); It; ++It)
	{
		if (!It.Value().IsValid() || It.Value().Get() == &Unit)
		{
			It.RemoveCurrent();
		}
	}
}

UEGBoardNavigationSubsystem::FAgent* UEGBoardNavigationSubsystem::Find(AEGChessUnit& Unit)
{
	return Agents.FindByPredicate([&](const FAgent& Entry) { return Entry.Unit.Get() == &Unit; });
}

void UEGBoardNavigationSubsystem::RegisterAgent(AEGChessUnit& Unit)
{
	if (Find(Unit) || !Unit.IsFighting() || Unit.GetWorld() != GetWorld())
	{
		return;
	}
	auto& Agent = Agents.AddDefaulted_GetRef();
	Agent.Unit = &Unit;
}

void UEGBoardNavigationSubsystem::UnregisterAgent(AEGChessUnit& Unit)
{
	Release(Unit);
	Agents.RemoveAll([&](const FAgent& Entry) { return !Entry.Unit.IsValid() || Entry.Unit.Get() == &Unit; });
	for (auto& Agent : Agents)
	{
		if (Agent.Target.Get() == &Unit)
		{
			Agent.Destination = FIntPoint::NoneValue;
		}
	}
}

void UEGBoardNavigationSubsystem::MoveTo(AEGChessUnit& Unit, FVector Position, float StopDistance)
{
	if (auto* Agent = Find(Unit); Agent && Grid.IsValid() && !Position.ContainsNaN())
	{
		Agent->ClearRoute();
		Agent->Goal = Grid->ClampToSurface(Position, Unit.Radius());
		Agent->Range = FMath::Max(0.f, StopDistance);
		Agent->bActive = true;
	}
}

void UEGBoardNavigationSubsystem::Stop(AEGChessUnit& Unit)
{
	if (auto* Agent = Find(Unit))
	{
		Agent->ClearRoute();
	}
	// Ability landings are owned by Reserve/Release, not by a locomotion stop.
}
