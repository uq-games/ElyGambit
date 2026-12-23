#include "Screens/EGNumberFlight.h"

namespace EGNumbers
{
	FVector2D FFlight::Plan(TConstArrayView<FFlight> Earlier, FVector2D Bounds, const FEGFloatingValue& Value,
							const FBox2D& Meter, float& Fit)
	{
		Fit = 1.f;
		if (Value.bConcentrated)
		{
			if (const auto Seat = FocusFire(Earlier, Bounds, Value, Meter, Fit))
			{
				return Seat.GetValue();
			}
		}
		if (const auto Seat = OverOwner(Earlier, Bounds, Meter, Value, Fit))
		{
			return Seat.GetValue();
		}
		const auto Default = Choose(Earlier, Bounds, Value);
		const double Edge = TopEdge(Bounds);
		const bool bClear = !Intersects(Default, Earlier, Edge);
		if (bClear && FMath::Abs(Default.X) <= 68. && Default.Y <= 0.)
		{
			return Default;
		}
		if (const auto Side = BesideOwner(Earlier, Bounds, Value, Meter, Fit))
		{
			return Side.GetValue();
		}
		// A second number can occupy a second band above the first. Test the whole
		// curve in both bands and reserve the one closest to the owner's column.
		static constexpr double Above[] = {-12.,  -26.,	 -42.,	-57.,  -72.,  -86.,
										   -101., -116., -130., -146., -162., -180.};
		const bool bFarRow = Meter.bIsValid && Meter.Min.Y - Edge < 2.75 * PeakHeight;
		const bool bDistant = bFarRow && (!bClear || Default.Y > 0. || FMath::Abs(Default.X) > 124.);
		const float Minimum = Value.bCritical || Value.bHeavy ? .67f : .76f;
		for (const float Size : {1.f, .92f, .84f, .76f, .67f})
		{
			if (Size < Minimum || (!bDistant && Size < .76f))
			{
				break;
			}
			FFlight Test = *this;
			Test.FitInk(Size);
			const auto Free = Test.OpenLane(Earlier, Bounds, Value, Above, 0.);
			if (!Free.IsSet())
			{
				continue;
			}
			const auto At = Free.GetValue();
			// A compact second hit in the adjacent half column reads with
			// the first one. Keep both near the bar before trying below.
			const double Reach = bDistant ? (Size > Minimum ? 124. : 140.) : (Size == 1.f ? 144. : 88.);
			if (FMath::Abs(At.X + UEGDamageNumber::Travel(Value).X) > Reach)
			{
				continue;
			}
			if (bClear && Size == 1.f && At.SizeSquared() >= Default.SizeSquared() && Default.Y <= 0. &&
				FMath::Abs(Default.X) < 100.)
			{
				return Default;
			}
			*this = Test;
			Fit = Size;
			return At;
		}
		// An amount wider than two gauges needs its full lettering if a clear
		// path already exists. For ordinary readouts, prioritise the local gap.
		const bool bWideRun = Meter.bIsValid && Half[Peak].X > Meter.GetSize().X;
		if (!bClear || (!bWideRun && (Default.Y > 36. || FMath::Abs(Default.X) > 140.)))
		{
			if (const auto Near = Compact(Earlier, Bounds, Value, Fit))
			{
				return Near.GetValue();
			}
		}
		// No completely local path. Exhaust the adjacent space at
		// gauge height before looking below the row of characters.
		if (Value.bConcentrated && (!bClear || Default.Y > 36.))
		{
			if (const auto Near = Compact(Earlier, Bounds, Value, Fit, 196.))
			{
				return Near.GetValue();
			}
		}
		if (!bClear)
		{
			if (const auto Free = FindSpace(Earlier, Bounds, Value, Fit))
			{
				return Free.GetValue();
			}
		}
		return Default;
	}

	// Keep the bottom of the rising text just clear of its own gauge. When another
	// row is directly above, use the gap between the two gauges. Test at the actual
	// impact first. Only an occupied column can displace a label sideways.
	TOptional<FVector2D> FFlight::OverOwner(TConstArrayView<FFlight> Earlier, FVector2D Bounds, const FBox2D& Meter,
											const FEGFloatingValue& Value, float& Fit)
	{
		if (!Meter.bIsValid || PeakHeight <= 0.)
		{
			return {};
		}
		const double Edge = TopEdge(Bounds);
		const double Span = Meter.GetSize().X * .54;
		const float Minimum = Value.bCritical || Value.bHeavy ? .665f : .76f;
		double Best = TNumericLimits<double>::Max();
		TOptional<FVector2D> Result;
		double Cap = 0.;
		for (double Column : {0., -.29, .29, -.54, .54, -.8, .8, -1., 1.})
		{
			const double X = Column * Span;
			if (X * X * 3. >= Best)
			{
				continue;
			}
			const double Middle = Center[0].X + X;
			const double Width = Half[Peak].X;
			double Top = Edge;
			double Bottom = Meter.Min.Y - 5.;
			for (const auto& Obstacle : Earlier)
			{
				if (!Obstacle.bMeter || FMath::Abs(Obstacle.Center[0].X - Middle) > Width + Obstacle.Half[0].X + 6.)
				{
					continue;
				}
				const double End = Obstacle.Center[0].Y + Obstacle.Half[0].Y;
				if (End < Meter.Min.Y)
				{
					Top = FMath::Max(Top, End + 5.);
				}
			}
			const float Largest = float(FMath::Min(1., (Bottom - Top - .1) / (2. * PeakHeight)));
			if (Largest < Minimum)
			{
				continue;
			}
			for (float Scale : {Largest, .92f, .84f, .76f, .69f, .665f})
			{
				if (Scale > Largest || Scale < Minimum)
				{
					continue;
				}
				const double Cost = 3. * X * X + FMath::Square((1. - Scale) * 318.);
				if (Cost >= Best)
				{
					break;
				}
				FFlight Try = *this;
				Try.Ceiling = Top;
				Try.FitInk(Scale);
				if (Middle < Try.Half[Peak].X || Middle + Try.Half[Peak].X > Bounds.X)
				{
					continue;
				}
				double Raise = 0.;
				for (int32 K = 0; K < Count; ++K)
				{
					Raise = FMath::Min(Raise, Bottom - Try.Center[K].Y - Try.Half[K].Y);
				}
				const FVector2D At(X, Raise);
				if (Try.Intersects(At, Earlier, Edge))
				{
					continue;
				}
				Fit = Scale;
				Cap = Top;
				Best = Cost;
				Result = At;
				break;
			}
			if (Best == 0.)
			{
				break;
			}
		}
		if (Result)
		{
			Ceiling = Cap;
			FitInk(Fit);
		}
		return Result;
	}

	// Incoming damage and support can be sandwiched between opposing
	// front lines. Try a short side column before crossing the enemy
	// rank or moving the readout down to an empty square.
	TOptional<FVector2D> FFlight::BesideOwner(TConstArrayView<FFlight> Earlier, FVector2D Bounds,
											  const FEGFloatingValue& Value, const FBox2D& Meter, float& Fit)
	{
		if (!Meter.bIsValid || Value.bConcentrated ||
			(Value.Kind != EEGFeedbackKind::Received && Value.Kind != EEGFeedbackKind::Shield &&
			 Value.Kind != EEGFeedbackKind::Healing))
		{
			return {};
		}
		const double Edge = TopEdge(Bounds);
		const double Side = Meter.GetCenter().X < Bounds.X * .5 ? -1. : 1.;
		const float Minimum = Value.bCritical || Value.bHeavy ? .67f : .61f;
		for (const float Scale : {.96f, .88f, .81f, .76f, .71f, .67f, .61f})
		{
			if (Scale < Minimum)
			{
				continue;
			}
			FFlight Trial = *this;
			Trial.FitInk(Scale);
			const double Width = Trial.Half[Peak].X;
			const double Span = Meter.GetExtent().X + Width + 6.;
			if (Span > 144.)
			{
				continue;
			}
			for (const double Delta : {-8., -18., 0., -30.})
			{
				const double Y = Meter.Max.Y + Delta;
				if (Y < Edge + Trial.PeakHeight + 12. || Y + Trial.PeakHeight > Bounds.Y)
				{
					continue;
				}
				Trial.Ceiling = FMath::Max(Edge, Y - 20. - Trial.PeakHeight);
				for (double Direction : {Side, -Side})
				{
					const double X = Meter.GetCenter().X + Direction * Span;
					if (X < Width || X + Width > Bounds.X)
					{
						continue;
					}
					const auto At = FVector2D(X, Y) - Trial.Center[0];
					if (Trial.Intersects(At, Earlier, Edge))
					{
						continue;
					}
					*this = Trial;
					Fit = Scale;
					return At;
				}
			}
		}
		return {};
	}

	// An eliminated frontliner may no longer have a meter, while the
	// neighbouring ones still occupy both sides. Search the remaining
	// space over the last known head before leaving its column. Limit
	// the rise using one fixed stop for every sample of this flight.
	TOptional<FVector2D> FFlight::Compact(TConstArrayView<FFlight> Earlier, FVector2D Bounds,
										  const FEGFloatingValue& Value, float& Fit, double Radius)
	{
		// Scan from the origin to just over one row above it.
		double Steps[54];
		for (int32 I = 0; I < UE_ARRAY_COUNT(Steps); ++I)
		{
			Steps[I] = 36. - 5. * I;
		}
		for (float Scale : {1.f, .92f, .84f, .76f, .70f, .64f, .59f, .56f})
		{
			FFlight Try = *this;
			Try.FitInk(Scale);
			for (double Lift : {22., 10.})
			{
				const auto Lane = Try.OpenLane(Earlier, Bounds, Value, Steps, 0., false, Lift, Radius);
				if (!Lane.IsSet())
				{
					continue;
				}
				Try.Ceiling = Try.Center[0].Y + Lane.GetValue().Y - Lift - Try.PeakHeight;
				Fit = Scale;
				*this = Try;
				return Lane;
			}
		}
		return {};
	}

	// An intercepted hit produces two independent values. Reserve the two
	// columns together or the absorption can land over a different unit.
	bool FFlight::PlanBreak(const FFlight& Shield, TConstArrayView<FFlight> Earlier, FVector2D Bounds,
							const FBox2D& Meter, FVector2D& DamageShift, FVector2D& AbsorbShift, float& Fit)
	{
		if (!Meter.bIsValid)
		{
			return false;
		}

		const double Edge = TopEdge(Bounds);
		double Limit = Edge;
		const FVector2D Anchor = Meter.GetCenter();
		for (const auto& Bar : Earlier)
		{
			if (!Bar.bMeter ||
				FMath::Abs(Bar.Center[0].X - Anchor.X) > Half[Peak].X + Shield.Half[Peak].X + Bar.Half[0].X + 52.)
			{
				continue;
			}
			const double Bottom = Bar.Center[0].Y + Bar.Half[0].Y;
			if (Bottom < Meter.Min.Y)
			{
				Limit = FMath::Max(Limit, Bottom + 5.);
			}
		}
		for (const float Scale : {1.f, .92f, .84f, .76f})
		{
			FFlight Right = *this, Left = Shield;
			Right.Ceiling = Left.Ceiling = Limit;
			Right.FitInk(Scale);
			Left.FitInk(Scale);
			double Gap = 0.;
			for (int32 K = 0; K < Count; ++K)
			{
				Gap = FMath::Max(Gap, Right.Half[K].X + Left.Half[K].X + 8. + Left.Center[K].X - Right.Center[K].X);
			}
			const double X = Gap * .5 + (Left.Half[Peak].X - Right.Half[Peak].X) * .23;
			if (FMath::Max(X, Gap - X) > 139.)
			{
				continue;
			}
			bool bOnScreen = true;
			for (int32 K = 0; K < Count; ++K)
			{
				bOnScreen &= Right.Center[K].X + X + Right.Half[K].X <= Bounds.X &&
							 Left.Center[K].X + X - Gap - Left.Half[K].X >= 0.;
			}
			if (!bOnScreen)
			{
				continue;
			}
			for (const double Lift : {0., -12., -22., -32., -46., -62., -84.})
			{
				const FVector2D A(X, Lift), B(X - Gap, Lift);
				if (Right.Intersects(A, Earlier, Edge) || Left.Intersects(B, Earlier, Edge))
				{
					continue;
				}
				DamageShift = A;
				AbsorbShift = B;
				Fit = Scale;
				*this = Right;
				return true;
			}
		}
		// In the front row the neighbouring team's meters sometimes leave
		// less than one line above us. Keep the two values on either side
		// of this meter, with a short rise that stops below the row above.
		// The two labels must still clear every other bar and flight.
		for (const float Scale : {.84f, .80f, .76f, .72f, .68f, .64f, .60f, .56f})
		{
			FFlight Right = *this, Left = Shield;
			Right.Ceiling = Left.Ceiling = Limit;
			Right.FitInk(Scale);
			Left.FitInk(Scale);
			const double R = Meter.Max.X + 6. + Right.Half[Peak].X;
			const double L = Meter.Min.X - 6. - Left.Half[Peak].X;
			if (R - Anchor.X > 144. || Anchor.X - L > 144. || L < Left.Half[Peak].X ||
				R + Right.Half[Peak].X > Bounds.X)
			{
				continue;
			}
			for (double Step : {0., -6., -12., -18.})
			{
				const double Y = Meter.Max.Y + Step;
				if (Y - Limit < FMath::Max(Right.PeakHeight, Left.PeakHeight) + 10. ||
					Y + FMath::Max(Right.PeakHeight, Left.PeakHeight) > Bounds.Y)
				{
					continue;
				}
				const FVector2D A = FVector2D(R, Y) - Right.Center[0];
				const FVector2D B = FVector2D(L, Y) - Left.Center[0];
				if (Right.Intersects(A, Earlier, Edge) || Left.Intersects(B, Earlier, Edge))
				{
					continue;
				}
				DamageShift = A;
				AbsorbShift = B;
				Fit = Scale;
				*this = Right;
				return true;
			}
		}
		return false;
	}
} // namespace EGNumbers
