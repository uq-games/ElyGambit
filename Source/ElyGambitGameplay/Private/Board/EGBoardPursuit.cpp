#include "Board/EGBoardNavigationSubsystem.h"
#include "Board/EGChessBoard.h"
#include "Board/EGChessUnit.h"
#include "GAS/EGAttributeSet.h"

namespace
{
	// A one-cell basic attack uses shared edges. Ranged attacks retain authored world units.
	// The barrier is an entire line, so every column can engage its nearest legal row.
	struct FAttackArea
	{
		FIntPoint Center;
		FVector Point;
		double Range;
		bool bLine;
		bool bMelee;

		FAttackArea(const AEGChessBoard& Board, const AEGChessUnit& Unit, const AEGChessUnit& Enemy, FVector Contact)
			: Point(Contact), Range(Unit.Attributes().GetAttackRange()),
			  bLine(!Contact.Equals(Enemy.GroundPosition(), .01)),
			  bMelee(Range < FMath::Min(Board.CellWidth, Board.CellDepth))
		{
			Board.WorldToCell(Enemy.GroundPosition(), Center);
			if (bLine)
			{
				Range = FMath::Max(Range, double(Board.CellDepth + Unit.Radius()));
			}
		}

		// Zero means in reach. Positive values order waiting positions outside that area.
		double Gap(const AEGChessBoard& Board, FIntPoint Cell, FVector World) const
		{
			if (bLine)
			{
				const double Depth = FMath::Abs(FVector::DotProduct(World - Point, Board.GetActorRightVector()));
				return FMath::Max(0., Depth - Range - 1.);
			}
			if (bMelee)
			{
				const int32 Steps = FMath::Abs(Cell.X - Center.X) + FMath::Abs(Cell.Y - Center.Y);
				return FMath::Max(0, Steps - 1) * double(Board.CellWidth);
			}
			return FMath::Max(0., FVector::Dist2D(World, Point) - Range - 1.);
		}
	};
}

bool UEGBoardNavigationSubsystem::InAttackRange(const AEGChessUnit& Unit, const AEGChessUnit& Target) const
{
	FIntPoint Cell;
	if (!Grid.IsValid() || !Unit.IsFighting() || !Target.CanBeTargeted() || Unit.Round() != Target.Round() ||
		&Unit == &Target || !Grid->WorldToCell(Unit.GroundPosition(), Cell))
	{
		return false;
	}
	const FAttackArea Area(*Grid.Get(), Unit, Target, Contact(Unit, Target));
	return Grid->IsCell(Area.Center) && Area.Gap(*Grid.Get(), Cell, Unit.GroundPosition()) == 0.;
}

bool UEGBoardNavigationSubsystem::InTransit(const AEGChessUnit& Unit) const
{
	return Agents.ContainsByPredicate([&](const FAgent& Agent)
	{
		return Agent.Unit.Get() == &Unit && Agent.Next != FIntPoint::NoneValue;
	});
}

int32 UEGBoardNavigationSubsystem::Reservations() const
{
	int32 Count = Claims.Num();
	for (const auto& Agent : Agents)
	{
		Count += Agent.Next != FIntPoint::NoneValue;
		Count += Agent.Destination != FIntPoint::NoneValue && Agent.Next != Agent.Destination;
	}
	return Count;
}

AEGChessUnit* UEGBoardNavigationSubsystem::Pursue(AEGChessUnit& Unit, AEGChessUnit& Target, bool bFixedTarget)
{
	auto* Agent = Find(Unit);
	FIntPoint Start;
	if (!Agent || !Grid.IsValid() || !Grid->WorldToCell(Unit.GroundPosition(), Start) ||
		Agent->Next != FIntPoint::NoneValue)
	{
		return &Target;
	}
	Agent->ClearRoute();
	if (!Target.CanBeTargeted() || Target.Round() != Unit.Round() || InAttackRange(Unit, Target))
	{
		return &Target;
	}
	// Do not start a detour when an alternative can already be hit.
	if (!bFixedTarget)
	{
		AEGChessUnit* Best = nullptr;
		double Distance = DBL_MAX;
		for (const auto& Other : Agents)
		{
			auto* Enemy = Other.Unit.Get();
			if (Enemy && Enemy->Team() != Unit.Team() && InAttackRange(Unit, *Enemy))
			{
				const double D = FVector::DistSquared2D(Unit.GroundPosition(), Enemy->GroundPosition());
				if (D < Distance)
				{
					Distance = D;
					Best = Enemy;
				}
			}
		}
		if (Best)
		{
			return Best;
		}
	}
	if (!Unit.CanMove() || Unit.Attributes().GetMoveSpeed() <= 0.f)
	{
		return &Target;
	}

	// One bounded flood per decision, reused across every target and every candidate cell.
	// Keep both ends of an edge occupied until the visible pawn arrives. A remote destination
	// only excludes competing endpoints: it must not wall off a corridor before anyone gets there.
	struct FTile
	{
		FIntPoint First = FIntPoint::NoneValue;
		int32 Cost = MAX_int32;
		bool bBlocked = false;
		bool bClaimed = false;
	};
	const auto& Board = *Grid.Get();
	TArray<FTile, TInlineAllocator<64>> Tiles;
	Tiles.SetNum(Board.Columns * Board.Rows);
	auto Tile = [&](FIntPoint C) -> FTile& { return Tiles[C.Y * Board.Columns + C.X]; };
	for (const auto& Other : Agents)
	{
		const auto* Body = Other.Unit.Get();
		if (!Body || Body == &Unit || !Body->IsFighting())
		{
			continue;
		}
		FIntPoint Here;
		if (Board.WorldToCell(Body->GroundPosition(), Here))
		{
			Tile(Here).bBlocked = true;
		}
		if (Board.IsCell(Other.Next))
		{
			Tile(Other.From).bBlocked = Tile(Other.Next).bBlocked = true;
		}
		if (Board.IsCell(Other.Destination))
		{
			Tile(Other.Destination).bClaimed = true;
		}
	}
	for (const auto& Claim : Claims)
	{
		if (Claim.Value.IsValid() && Claim.Value.Get() != &Unit)
		{
			Tile(Claim.Key).bBlocked = true;
		}
	}
	auto Clear = [&](FIntPoint C)
	{
		return Board.IsCell(C) && !Tile(C).bBlocked &&
			   (Dividers.IsEmpty() || Allows(Unit.Team(), Board.CellToWorld(C), Unit.Radius()));
	};
	TArray<FIntPoint, TInlineAllocator<64>> Open, Reachable;
	Tile(Start).Cost = 0;
	Open.Add(Start);
	while (Open.Num())
	{
		int32 Cheapest = 0;
		for (int32 I = 1; I < Open.Num(); ++I)
		{
			if (Tile(Open[I]).Cost < Tile(Open[Cheapest]).Cost)
			{
				Cheapest = I;
			}
		}
		const auto From = Open[Cheapest];
		Open.RemoveAtSwap(Cheapest);
		Reachable.Add(From);
		for (int32 Y = -1; Y <= 1; ++Y)
		{
			for (int32 X = -1; X <= 1; ++X)
			{
				const FIntPoint To = From + FIntPoint(X, Y);
				const bool bDiagonal = X && Y;
				const int32 Cost = Tile(From).Cost + (bDiagonal ? 14 : 10);
				if (!Clear(To) || Cost >= Tile(To).Cost ||
					(bDiagonal && (!Clear({From.X, To.Y}) || !Clear({To.X, From.Y}))))
				{
					continue;
				}
				if (Tile(To).Cost == MAX_int32)
				{
					Open.Add(To);
				}
				Tile(To).Cost = Cost;
				Tile(To).First = From == Start ? To : Tile(From).First;
			}
		}
	}

	AEGChessUnit* Focus = &Target;
	FIntPoint Destination = Start;
	double BestGap = DBL_MAX;
	int32 BestCost = MAX_int32;
	auto Consider = [&](AEGChessUnit& Enemy)
	{
		FAttackArea Area(Board, Unit, Enemy, Contact(Unit, Enemy));
		// Plan against the committed arrival, not the cell the enemy is leaving. Otherwise
		// two diagonally adjacent fighters can endlessly exchange opposite corners.
		if (const auto* Moving = Find(Enemy);
			Moving && Moving->Next != FIntPoint::NoneValue && Enemy.CanMove() && !Area.bLine)
		{
			Area.Center = Moving->Next;
			Area.Point = Moving->Goal;
		}
		if (!Board.IsCell(Area.Center))
		{
			return;
		}
		for (const auto Cell : Reachable)
		{
			if (Tile(Cell).bClaimed && Cell != Start)
			{
				continue;
			}
			const double Gap = Area.Gap(Board, Cell, Cell == Start ? Unit.GroundPosition() : Board.CellToWorld(Cell));
			// Require a full step of improvement to abandon an otherwise reachable focus.
			const int32 Cost = Tile(Cell).Cost + (&Enemy != &Target ? 9 : 0);
			if (Gap < BestGap || (Gap == BestGap && Cost < BestCost))
			{
				BestGap = Gap;
				BestCost = Cost;
				Focus = &Enemy;
				Destination = Cell;
			}
			if (Gap == 0.)
			{
				break; // Reachable is ordered by travel cost.
			}
		}
	};
	Consider(Target);
	if (!bFixedTarget)
	{
		for (const auto& Other : Agents)
		{
			auto* Enemy = Other.Unit.Get();
			if (Enemy && Enemy != &Target && Enemy->Team() != Unit.Team() && Enemy->Round() == Unit.Round() &&
				Enemy->CanBeTargeted())
			{
				Consider(*Enemy);
			}
		}
	}
	if (Destination != Start)
	{
		Agent->Target = Focus;
		Agent->From = Start;
		Agent->Next = Tile(Destination).First;
		Agent->Destination = Destination;
		Agent->Goal = Board.CellToWorld(Agent->Next);
		Agent->Range = 0.f;
		Agent->bActive = true;
	}
	return Focus;
}
