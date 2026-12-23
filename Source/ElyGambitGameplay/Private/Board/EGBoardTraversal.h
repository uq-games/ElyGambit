#pragma once

#include "CoreMinimal.h"

namespace EGBoardTraversal
{
	constexpr int32 Straight = 10;
	constexpr int32 Diagonal = 14;

	// Both path queries and combat pursuit visit neighbours in row-major order.
	// Diagonal travel needs two free shoulders, even if the target is open.
	template <typename IsPassable, typename Visitor>
	void VisitSteps(FIntPoint From, IsPassable&& Clear, Visitor&& Visit)
	{
		for (int32 Y = -1; Y <= 1; ++Y)
		{
			for (int32 X = -1; X <= 1; ++X)
			{
				const FIntPoint To = From + FIntPoint(X, Y);
				if (To == From || !Clear(To))
				{
					continue;
				}
				const bool bDiagonal = X != 0 && Y != 0;
				if (bDiagonal && (!Clear({From.X, To.Y}) || !Clear({To.X, From.Y})))
				{
					continue;
				}
				Visit(To, bDiagonal ? Diagonal : Straight);
			}
		}
	}

	// With a 7x7 board a linear scan keeps equal-cost choices stable. The two
	// callers retain their own frontier removal order and cost heuristic.
	template <typename Score> int32 CheapestIndex(TConstArrayView<FIntPoint> Open, Score&& Cost)
	{
		check(!Open.IsEmpty());
		int32 Best = 0;
		int32 Minimum = Cost(Open[0]);
		for (int32 I = 1; I < Open.Num(); ++I)
		{
			const int32 Candidate = Cost(Open[I]);
			if (Candidate < Minimum)
			{
				Minimum = Candidate;
				Best = I;
			}
		}
		return Best;
	}
} // namespace EGBoardTraversal
