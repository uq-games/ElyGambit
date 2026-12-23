#include "Screens/EGNumberFlight.h"

namespace EGNumbers
{
	double FFlight::PreferredSide(const FEGFloatingValue& Value, FVector2D Bounds) const
	{
		if (Value.Lane == 0)
		{
			return Center[0].X < Bounds.X * .5 ? -1. : 1.;
		}
		return Value.Lane == 1 ? -1. : 1.;
	}

	// When a whole volley leaves only a shallow strip, also try an arc
	// that stops inside it. Compute the cap once at launch. An in-flight
	// label never follows another unit's meter, even if that unit moves.
	double FFlight::BandTop(double Rise) const
	{
		return FMath::Max(Ceiling, Center[Peak].Y + Rise - Half[Peak].Y - 10.);
	}

	TOptional<FVector2D> FFlight::OpenLane(TConstArrayView<FFlight> Earlier, FVector2D Bounds,
										   const FEGFloatingValue& Value, TConstArrayView<double> Lifts,
										   double Clearance, bool bShortArc, double LocalRise, double Radius) const
	{
		FVector2D Best = FVector2D::ZeroVector;
		double Cost = TNumericLimits<double>::Max();
		const double Edge = TopEdge(Bounds);
		const double Side = PreferredSide(Value, Bounds);
		// Subtract the intervals blocked by earlier labels. Never reroute a visible hit
		// to make room for a later one.
		// A full three-digit crit clears a 144 px meter by half its ink plus
		// half the meter. A fixed 182 px search could end inside that obstacle.
		const double Reach = LocalRise > 0. ? Radius : FMath::Clamp(Half[Peak].X + 80., 136., 234.);
		// Use the same local interval regardless of which lane won the tie.
		// Travel already contains a small offset to the left or right.
		const double Bias = LocalRise > 0. ? UEGDamageNumber::Travel(Value).X : 0.;
		double MinX = -FMath::Min(Reach, Bounds.X * .125) - Bias;
		double MaxX = FMath::Min(Reach, Bounds.X * .125) - Bias;
		for (int32 K = 0; K < Count; ++K)
		{
			MinX = FMath::Max(MinX, Half[K].X - Center[K].X);
			MaxX = FMath::Min(MaxX, Bounds.X - Center[K].X - Half[K].X);
		}
		if (MaxX < MinX)
		{
			return {};
		}
		bool bClear = false;
		TArray<FVector2D, TInlineAllocator<32>> Blocks;
		// The horizontal travel is constant for the entire flight. Exclude
		// obstacles outside this search window once for all candidate heights.
		struct FObstacle
		{
			const FFlight& Path;
			double Mid;
			double Top;
			double Bottom;
		};
		TArray<FObstacle, TInlineAllocator<32>> Nearby;
		for (const auto& Other : Earlier)
		{
			const double Mid = Other.Center[0].X - Center[0].X;
			const double Span = MaxHalfWidth + Other.MaxHalfWidth + 7.;
			if (Mid + Span >= MinX && Mid - Span <= MaxX)
			{
				// Both curves rise monotonically. Leave an extra pixel of slack for
				// rounding, then check the exact simultaneous samples on a near miss.
				const double Height = PeakHeight + FMath::Max(Other.PeakHeight, Other.Half[0].Y) + 6.;
				Nearby.Add({Other, Mid, Other.Center[Count - 1].Y - Height,
							Other.Center[0].Y + Height + (Other.bMeter ? Clearance : 0.)});
			}
		}
		for (double Rise : Lifts)
		{
			// The remaining terms of the cost are non-negative. A tie
			// keeps the first gap and therefore the original lane order.
			const double High = FMath::Max(0., Edge + Half[Peak].Y - Center[Peak].Y - Rise);
			const double LiftCost = Rise * Rise * 1.35 + 2. * High * High;
			if (LiftCost >= Cost)
			{
				continue;
			}
			double Limit = bShortArc ? FMath::Max(Edge, BandTop(Rise)) : Edge;
			if (LocalRise > 0.)
			{
				Limit = Center[0].Y + Rise - LocalRise - PeakHeight;
				if (Limit < Edge)
				{
					continue;
				}
			}
			const double Stop = FMath::Max(Ceiling, Limit) + PeakHeight;
			double Y[Count];
			bool bFits = true;
			for (int32 K = 0; K < Count; ++K)
			{
				Y[K] = FMath::Max(Center[K].Y + Rise, Stop);
				bFits &= Y[K] + Half[K].Y <= Bounds.Y;
			}
			if (!bFits)
			{
				continue;
			}
			Blocks.Reset();
			bool bBlocked = false;
			for (const FObstacle& Obstacle : Nearby)
			{
				if (Y[0] < Obstacle.Top || Y[Count - 1] > Obstacle.Bottom)
				{
					continue;
				}
				const FFlight& Other = Obstacle.Path;
				// Every blocking interval has the same midpoint. The widest
				// simultaneous intersection covers all the narrower ones.
				double Span = 0.;
				const double Below = Other.bMeter ? Clearance : 0.;
				for (int32 K = 0; K < Count; ++K)
				{
					if (Half[K].X == 0. || Other.Half[K].X == 0.)
					{
						continue;
					}
					const double Height = Half[K].Y + Other.Half[K].Y + 5.;
					const double Down = Y[K] - Other.Center[K].Y;
					if (Down >= -Height && Down <= Height + Below)
					{
						Span = FMath::Max(Span, Half[K].X + Other.Half[K].X + 7.);
					}
				}
				if (Span == 0.)
				{
					continue;
				}
				const double Left = Obstacle.Mid - Span;
				const double Right = Obstacle.Mid + Span;
				if (Left < MinX && Right > MaxX)
				{
					bBlocked = true;
					break;
				}
				if (Right >= MinX && Left <= MaxX)
				{
					Blocks.Emplace(Left, Right);
				}
			}
			if (bBlocked)
			{
				continue;
			}
			Blocks.Sort([](FVector2D L, FVector2D R) { return L.X < R.X; });
			auto TryGap = [&](double Left, double Right)
			{
				if (Left > Right)
				{
					return;
				}
				const double X = FMath::Clamp(0., Left, Right);
				const double Dist = 7. * X * X + LiftCost + (X * Side < 0. ? 16. : 0.);
				if (!bClear || Dist < Cost)
				{
					bClear = true;
					Cost = Dist;
					Best = FVector2D(X, Rise);
				}
			};
			double Next = MinX;
			for (const auto& Block : Blocks)
			{
				TryGap(Next, Block.X);
				Next = FMath::Max(Next, Block.Y);
			}
			TryGap(Next, MaxX);
		}
		if (bClear)
		{
			return Best;
		}
		return {};
	}

	// When a wave of hits fills the strip above the far row, avoid sending
	// every new value to the same edge. Search for an open arc beside the
	// formation, including space below the initial point. First preserve
	// the strip just under each meter for the character's head.
	TOptional<FVector2D> FFlight::FindSpace(TConstArrayView<FFlight> Earlier, FVector2D Bounds,
											const FEGFloatingValue& Value, float& Fit)
	{
		static constexpr double Lifts[] = {0.,	 -36., -72., 14.,  44.,	 76.,  108., 140., 172.,
										   204., 236., 268., 300., 332., 364., 396., 428.};
		const float Minimum = Value.bCritical || Value.bHeavy ? .67f : .76f;
		for (const double Clearance : {76., 0.})
		{
			double Best = TNumericLimits<double>::Max();
			TOptional<FVector2D> Space;
			double Top = Ceiling;
			for (const float Scale : {1.f, .92f, .84f, .76f, .67f})
			{
				if (Scale < Minimum)
				{
					break;
				}
				const double SizeCost = FMath::Square(590. * (1. - Scale));
				if (SizeCost > Best)
				{
					break;
				}
				FFlight Candidate = *this;
				Candidate.FitInk(Scale);
				for (bool bShortArc : {false, true})
				{
					const double FixedCost = SizeCost + (bShortArc ? 85. * 85. : 0.);
					if (FixedCost >= Best)
					{
						continue;
					}
					const auto Opening = Candidate.OpenLane(Earlier, Bounds, Value, Lifts, Clearance, bShortArc);
					if (!Opening.IsSet())
					{
						continue;
					}
					const auto At = Opening.GetValue();
					const double Cost = At.SizeSquared() + .5 * FMath::Square(At.Y) + FixedCost;
					if (Cost < Best)
					{
						Best = Cost;
						Space = At;
						Fit = Scale;
						Top = bShortArc ? Candidate.BandTop(At.Y) : Ceiling;
					}
				}
			}
			if (Space.IsSet())
			{
				Ceiling = Top;
				FitInk(Fit);
				return Space;
			}
		}
		return {};
	}

	FVector2D FFlight::Choose(TConstArrayView<FFlight> Earlier, FVector2D Bounds, const FEGFloatingValue& Value) const
	{
		FVector2D Best = FVector2D::ZeroVector;
		const double Edge = TopEdge(Bounds);
		double Cost = Score(Best, Earlier, Edge);
		if (Cost <= 0.)
		{
			return Best;
		}
		const double Side = PreferredSide(Value, Bounds);
		static constexpr double Lifts[] = {0., -36., -72., -102., 14.};
		const auto Clear = OpenLane(Earlier, Bounds, Value, Lifts, 0.);
		if (Clear.IsSet())
		{
			return Clear.GetValue();
		}
		// If the far rim is already occupied, the space below the row can
		// accommodate full-size ink in the same column. Reserve face clearance
		// below each meter before trying any smaller typography.
		static constexpr double Nearby[] = {38., 65., 92., 119., 146., 173., 200., 227., 254.};
		const auto Under = OpenLane(Earlier, Bounds, Value, Nearby, 76.);
		if (Under.IsSet())
		{
			return Under.GetValue();
		}
		// With every free interval exhausted, minimize occluded area without losing
		// the link between the label and its target.
		for (double Rise : Lifts)
		{
			for (double Distance : {0., 44., -44., 82., -82., 116., -116., 152., -152., 172., -172.})
			{
				const FVector2D Shift(Side * Distance, Rise);
				if (Shift.SizeSquared() * .0085 >= Cost)
				{
					continue;
				}
				const FVector2D Apex = Center[Peak] + Shift;
				if (Apex.X < Half[Peak].X || Apex.X > Bounds.X - Half[Peak].X || Apex.Y < Half[Peak].Y)
				{
					continue;
				}
				// Near the far edge spend horizontal space first. Never clamp numbers to a HUD panel.
				const double HighCost = Rise < 0. ? FMath::Max(0., Half[Peak].Y + 55. - Apex.Y) : 0.;
				const double Candidate = Score(Shift, Earlier, Edge) + HighCost * HighCost * 3.;
				if (Candidate + 1. < Cost)
				{
					Cost = Candidate;
					Best = Shift;
				}
			}
		}
		return Best;
	}
} // namespace EGNumbers
