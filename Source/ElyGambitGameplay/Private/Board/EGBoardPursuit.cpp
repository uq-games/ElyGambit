#include "Board/EGBoardNavigationSubsystem.h"
#include "Board/EGChessBoard.h"
#include "Board/EGBoardTraversal.h"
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
		// Only the starting tile uses the actor's actual (possibly off-centre) position.
		double Gap(const AEGChessBoard& Board, FIntPoint Cell, const FVector* Current) const
		{
			if (bMelee && !bLine)
			{
				const int32 Steps = FMath::Abs(Cell.X - Center.X) + FMath::Abs(Cell.Y - Center.Y);
				return FMath::Max(0, Steps - 1) * double(Board.CellWidth);
			}
			const auto World = Current ? *Current : Board.CellToWorld(Cell);
			if (bLine)
			{
				const double Depth = FMath::Abs(FVector::DotProduct(World - Point, Board.GetActorRightVector()));
				return FMath::Max(0., Depth - Range - 1.);
			}
			return FMath::Max(0., FVector::Dist2D(World, Point) - Range - 1.);
		}
	};

	// One decision owns one flood. Distant claims block endpoints, not corridors.
	struct FReachableArea
	{
		struct FTile
		{
			FIntPoint First = FIntPoint::NoneValue;
			int32 Cost = MAX_int32;
			bool bBlocked = false;
			bool bClaimed = false;
		};
		explicit FReachableArea(const AEGChessBoard& InBoard) : Board(InBoard)
		{
			Tiles.SetNum(Board.Columns * Board.Rows);
		}
		FTile& Tile(FIntPoint Cell) { return Tiles[Cell.Y * Board.Columns + Cell.X]; }

		void Flood(FIntPoint Start)
		{
			auto Clear = [&](FIntPoint Cell) { return Board.IsCell(Cell) && !Tile(Cell).bBlocked; };
			TArray<FIntPoint, TInlineAllocator<64>> Open;
			Tile(Start).Cost = 0;
			Open.Add(Start);
			while (!Open.IsEmpty())
			{
				const int32 Best =
					EGBoardTraversal::CheapestIndex(Open, [&](FIntPoint Cell) { return Tile(Cell).Cost; });
				const auto From = Open[Best];
				Open.RemoveAtSwap(Best);
				Ordered.Add(From);
				EGBoardTraversal::VisitSteps(From, Clear,
											 [&](FIntPoint To, int32 Step)
											 {
												 auto& Next = Tile(To);
												 const int32 Cost = Tile(From).Cost + Step;
												 if (Cost >= Next.Cost)
												 {
													 return;
												 }
												 if (Next.Cost == MAX_int32)
												 {
													 Open.Add(To);
												 }
												 Next.Cost = Cost;
												 Next.First = From == Start ? To : Tile(From).First;
											 });
			}
		}

		const AEGChessBoard& Board;
		TArray<FTile, TInlineAllocator<64>> Tiles;
		TArray<FIntPoint, TInlineAllocator<64>> Ordered;
	};
} // namespace

bool UEGBoardNavigationSubsystem::InAttackRange(const AEGChessUnit& Unit, const AEGChessUnit& Target) const
{
	const auto Origin = Unit.GroundPosition();
	FIntPoint Cell;
	if (!Grid.IsValid() || !Unit.IsFighting() || !Target.CanBeTargeted() || Unit.Round() != Target.Round() ||
		&Unit == &Target || !Grid->WorldToCell(Origin, Cell))
	{
		return false;
	}
	const FAttackArea Area(*Grid.Get(), Unit, Target, Contact(Unit, Target));
	return Grid->IsCell(Area.Center) && Area.Gap(*Grid.Get(), Cell, &Origin) == 0.;
}

bool UEGBoardNavigationSubsystem::InTransit(const AEGChessUnit& Unit) const
{
	return Agents.ContainsByPredicate([&](const FAgent& Agent)
									  { return Agent.Unit.Get() == &Unit && Agent.Next != FIntPoint::NoneValue; });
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
	const auto Origin = Unit.GroundPosition();
	FIntPoint Start;
	if (!Agent || !Grid.IsValid() || !Grid->WorldToCell(Origin, Start) || Agent->Next != FIntPoint::NoneValue)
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
				const double D = FVector::DistSquared2D(Origin, Enemy->GroundPosition());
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

	const auto& Board = *Grid.Get();
	FReachableArea Routes(Board);
	// Keep both ends occupied until the visible pawn arrives.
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
			Routes.Tile(Here).bBlocked = true;
		}
		if (Board.IsCell(Other.Next))
		{
			Routes.Tile(Other.From).bBlocked = Routes.Tile(Other.Next).bBlocked = true;
		}
		if (Board.IsCell(Other.Destination))
		{
			Routes.Tile(Other.Destination).bClaimed = true;
		}
	}
	for (const auto& Claim : Claims)
	{
		if (Claim.Value.IsValid() && Claim.Value.Get() != &Unit)
		{
			Routes.Tile(Claim.Key).bBlocked = true;
		}
	}
	// Test each divider at most once per cell, not once per edge or target.
	if (!Dividers.IsEmpty())
	{
		for (int32 Y = 0; Y < Board.Rows; ++Y)
		{
			for (int32 X = 0; X < Board.Columns; ++X)
			{
				const FIntPoint Cell(X, Y);
				if (!Allows(Unit.Team(), Board.CellToWorld(Cell), Unit.Radius()))
				{
					Routes.Tile(Cell).bBlocked = true;
				}
			}
		}
	}
	Routes.Flood(Start);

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
		for (const auto Cell : Routes.Ordered)
		{
			if (Routes.Tile(Cell).bClaimed && Cell != Start)
			{
				continue;
			}
			const double Gap = Area.Gap(Board, Cell, Cell == Start ? &Origin : nullptr);
			// Require a full step of improvement to abandon an otherwise reachable focus.
			const int32 Cost = Routes.Tile(Cell).Cost + (&Enemy != &Target ? 9 : 0);
			if (Gap < BestGap || (Gap == BestGap && Cost < BestCost))
			{
				BestGap = Gap;
				BestCost = Cost;
				Focus = &Enemy;
				Destination = Cell;
			}
			if (Gap == 0.)
			{
				break; // Cells are ordered by travel cost.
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
		Agent->Next = Routes.Tile(Destination).First;
		Agent->Destination = Destination;
		Agent->Goal = Board.CellToWorld(Agent->Next);
		Agent->Range = 0.f;
		Agent->bActive = true;
	}
	return Focus;
}
