#include "Board/EGBoardNavigationSubsystem.h"
#include "EGGameplayTags.h"
#include "AbilitySystemComponent.h"

#include "Actor/EGBoardORCA.h"
#include "GAS/EGAttributeSet.h"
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
	Dividers.Reset();
	Occupied.Reset();
	Agents.Reset();
	Claims.Reset();
	Grid.Reset();
}

void UEGBoardNavigationSubsystem::Deinitialize()
{
	Dividers.Reset();
	Occupied.Reset();
	Agents.Reset();
	Claims.Reset();
	Grid.Reset();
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
		return FMath::Max(X, Y) * 10 + FMath::Min(X, Y) * 4;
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
		int32 Best = 0;
		for (int32 I = 1; I < Open.Num(); ++I)
		{
			if (Node(Open[I]).Cost + Distance(Open[I], Goal) < Node(Open[Best]).Cost + Distance(Open[Best], Goal))
			{
				Best = I;
			}
		}
		const FIntPoint From = Open[Best];
		Open.RemoveAt(Best);
		if (From == Goal)
		{
			for (FIntPoint Cell = Goal; Cell != Start; Cell = Node(Cell).Parent)
			{
				Path.Insert(Cell, 0);
			}
			return true;
		}
		Node(From).bClosed = true;
		for (int32 Dy = -1; Dy <= 1; ++Dy)
		{
			for (int32 Dx = -1; Dx <= 1; ++Dx)
			{
				const FIntPoint To = From + FIntPoint(Dx, Dy);
				const bool bDiagonal = Dx != 0 && Dy != 0;
				if (!Clear(To) || Node(To).bClosed)
				{
					continue;
				}
				if (bDiagonal && (!Clear({To.X, From.Y}) || !Clear({From.X, To.Y})))
				{
					continue;
				}
				const int32 Cost = Node(From).Cost + (bDiagonal ? 14 : 10);
				if (Cost >= Node(To).Cost)
				{
					continue;
				}
				Node(To).Cost = Cost;
				Node(To).Parent = From;
				Open.AddUnique(To);
			}
		}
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

FVector UEGBoardNavigationSubsystem::Preferred(const FAgent& Agent, const AEGChessUnit& Unit, float Dt) const
{
	if (!Agent.bActive || !Unit.CanMove())
	{
		return FVector::ZeroVector;
	}
	const FVector Delta = Agent.Goal - Unit.GroundPosition();
	const double Gap = Delta.Size2D() - Agent.Range;
	return Gap <= .01 ? FVector::ZeroVector
					  : Delta.GetSafeNormal2D() * FMath::Min(double(Unit.Attributes().GetMoveSpeed()), Gap / Dt);
}

void UEGBoardNavigationSubsystem::Step(float DeltaTime)
{
	TArray<FEGORCAAgent> Data;
	Data.Reserve(Agents.Num());
	TArray<TArray<FEGORCALine>> Walls;
	Walls.SetNum(Agents.Num());
	const auto Extent = Grid->Extent();
	const auto Transform = Grid->GetActorTransform();
	for (int32 I = 0; I < Agents.Num(); ++I)
	{
		auto& Entry = Agents[I];
		auto& Actor = *Entry.Unit.Get();
		if (Entry.Next != FIntPoint::NoneValue && !Actor.CanMove())
		{
			// Keep the two ends of a paused edge, but don't hoard a distant attack slot.
			Entry.Destination = FIntPoint::NoneValue;
		}
		auto& A = Data.AddDefaulted_GetRef();
		A.Position = FVector2D(Transform.InverseTransformPosition(Actor.GroundPosition()));
		A.Velocity = FVector2D(Transform.InverseTransformVectorNoScale(Actor.Motion()));
		A.PreferredVelocity = FVector2D(Transform.InverseTransformVectorNoScale(Preferred(Entry, Actor, DeltaTime)));
		A.Radius = Actor.Radius();
		A.bMovable = Actor.CanMove() && Entry.bActive && !A.PreferredVelocity.IsNearlyZero();
		A.MaxSpeed = A.bMovable ? Actor.Attributes().GetMoveSpeed() : 0.;
		A.TieBreakerId = I + 1;
		const auto Limit = Extent - FVector2D(A.Radius, A.Radius);
		const double T = FMath::Max(.12, double(DeltaTime));
		Walls[I].Add({FVector2D((Limit.X - A.Position.X) / T, 0), FVector2D(0, 1)});
		Walls[I].Add({FVector2D((-Limit.X - A.Position.X) / T, 0), FVector2D(0, -1)});
		Walls[I].Add({FVector2D(0, (Limit.Y - A.Position.Y) / T), FVector2D(-1, 0)});
		Walls[I].Add({FVector2D(0, (-Limit.Y - A.Position.Y) / T), FVector2D(1, 0)});
		for (const auto& Divider : Dividers)
		{
			if (!Divider.Owner.IsValid())
			{
				continue;
			}
			const double Sign = Actor.Team() == EEGTeam::Allies ? 1. : -1.;
			const double LimitY = Divider.Y - Sign * (Divider.Depth + A.Radius);
			Walls[I].Add({FVector2D(0, (LimitY - A.Position.Y) / T), FVector2D(-Sign, 0)});
		}
	}
	TArray<FVector2D> Velocity;
	EGBoardORCA::ComputeVelocities(Data, Walls, DeltaTime, Velocity);
	for (int32 I = 0; I < Agents.Num(); ++I)
	{
		auto& Entry = Agents[I];
		auto& Actor = *Entry.Unit.Get();
		const bool bStep = Entry.Next != FIntPoint::NoneValue;
		if (bStep)
		{
			// Reserved edges cannot cross. Constrain avoidance to braking along this edge.
			const FVector2D Desired = Data[I].PreferredVelocity;
			const FVector2D Forward = Desired.GetSafeNormal();
			Velocity[I] = Forward * FMath::Clamp(FVector2D::DotProduct(Velocity[I], Forward), 0., Desired.Size());
		}
		const FVector V = Transform.TransformVectorNoScale(FVector(Velocity[I], 0));
		const auto Destination = Grid->ClampToSurface(Actor.GroundPosition() + V * DeltaTime, Actor.Radius());
		const auto Safe = Constrain(Actor.Team(), Destination, Actor.Radius());
		Actor.Advance(TEGWriteKey<UEGBoardNavigationSubsystem>(), Safe, (Safe - Actor.GroundPosition()) / DeltaTime);
		if (bStep && FVector::DistSquared2D(Actor.GroundPosition(), Entry.Goal) < .01)
		{
			if (Entry.Destination == Entry.Next)
			{
				Entry.Destination = FIntPoint::NoneValue;
			}
			Entry.From = Entry.Next = FIntPoint::NoneValue;
			Entry.bActive = false;
		}
	}
}

void UEGBoardNavigationSubsystem::Tick(float DeltaTime)
{
	if (bHalted || !Grid.IsValid() || DeltaTime <= 0.f || Agents.IsEmpty())
	{
		return;
	}
	Dividers.RemoveAll([](const auto& D) { return !D.Owner.IsValid(); });
	Agents.RemoveAll([](const auto& A) { return !A.Unit.IsValid() || !A.Unit->IsFighting(); });
	for (auto It = Claims.CreateIterator(); It; ++It)
	{
		if (!It.Value().IsValid() || !It.Value()->IsFighting())
		{
			It.RemoveCurrent();
		}
	}
	const int32 Steps = FMath::Clamp(FMath::CeilToInt(DeltaTime / .033f), 1, 8);
	for (int32 I = 0; I < Steps && Agents.Num(); ++I)
	{
		Step(DeltaTime / Steps);
	}
}

TStatId UEGBoardNavigationSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UEGBoardNavigationSubsystem, STATGROUP_Tickables);
}
