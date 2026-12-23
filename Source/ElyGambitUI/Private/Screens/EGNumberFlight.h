#pragma once

#include "Screens/EGWorldIndicators.h"

namespace EGNumbers
{
	// A mass elimination can cover an entire row with simultaneous gold
	// totals. Count distinct victims of this pulse, never the ticks of a
	// combo. Compute once at birth, before reserving the ink rectangle.
	inline float GroupScale(const FEGFloatingValue& Value, TConstArrayView<FEGFloatingValue> Values)
	{
		if (!(Value.bHeavy || Value.bCritical) || Value.bConcentrated || Values.Num() < 4) return 1.f;
		TArray<FGuid, TInlineAllocator<8>> Subjects;
		for (const auto& Other : Values)
		{
			if (Other.Birth != Value.Birth || !(Other.bHeavy || Other.bCritical)) continue;
			Subjects.AddUnique(Other.Subject);
			if (Subjects.Num() >= 7) return .74f;
		}
		return 1.f - .065f * FMath::Max(0, Subjects.Num() - 3);
	}

	// A short burst can add a digit after its first frame. Fit the complete
	// updated amount inside the original column without changing its centre.
	inline float WidthFit(double Limit, double Ink)
	{
		return Limit > 0. && Ink > Limit ? float(Limit / Ink) : 1.f;
	}

	// A subtotal crossing 999 or 9999 is re-typeset at a smaller
	// point size. Keep its original vertical clearance throughout
	// the rise and hold, even after the text has been remeasured.
	inline FVector2D HeldInk(FVector2D Initial, FVector2D Current)
	{
		return FVector2D(FMath::Min(Initial.X, Current.X), Initial.Y);
	}

	// Reserve actual glyphs, not the empty 320 px UMG canvas. The allocation is fixed at birth;
	// motion and alpha are entirely time based. Every predicted interval uses the render curve.
	struct FFlight
	{
		static constexpr float Times[] = {0.f, .07f, .14f, .21f, .29f, .39f, .52f, .68f, .78f, .89f};
		static constexpr int32 Count = UE_ARRAY_COUNT(Times);
		static constexpr int32 Peak = 2;
		// The same cutoff applies to a future sample and to an
		// earlier flight in the actual frame. Keep a margin beyond
		// half alpha (.88) to cover the next frame.
		static constexpr float Release = .92f;
		FVector2D Center[Count];
		FVector2D Half[Count];
		double Ceiling = 0.;
		double PeakHeight = 0.;
		bool bMeter = false;

		explicit FFlight(const FBox2D& Meter) : bMeter(true)
		{
			for (int32 K = 0; K < Count; ++K)
			{
				Center[K] = Meter.GetCenter();
				Half[K] = Meter.GetExtent();
			}
		}

		FFlight(const FEGFloatingValue& Value, FVector2D Anchor, FVector2D Ink)
		{
			auto Sample = Value;
			Sample.Progress = Times[Peak];
			PeakHeight = Ink.Y * UEGDamageNumber::PopScale(Sample);
			for (int32 K = 0; K < Count; ++K)
			{
				Sample.Progress = FMath::Min(1.f, Value.Progress + Times[K]);
				Center[K] = Anchor + UEGDamageNumber::Travel(Sample);
				Half[K] = Ink * UEGDamageNumber::PopScale(Sample);
				// A hit can still have half opacity at .88. Keep the following
				// sample reserved to cover crossings between time steps.
				if (Sample.Progress >= Release) Half[K].X = 0.;
			}
		}

		// Flatten only the lift approaching the far viewport edge. The same continuous
		// trajectory is used for collision reservations, so the flight never changes lanes.
		FVector2D Position(int32 K, FVector2D Delta, double Edge) const
		{
			FVector2D C = Center[K] + Delta;
			// A changing glyph size must never push the centre back down. Use the peak
			// height even while the font is just appearing or has already settled.
			const double Stop = FMath::Max(Ceiling, Edge) + PeakHeight;
			C.Y = FMath::Max(C.Y, Stop);
			return C;
		}

		void FitInk(float Factor)
		{
			PeakHeight *= Factor;
			for (FVector2D& Extent : Half) Extent *= Factor;
		}

		void Offset(FVector2D Delta, double Edge)
		{
			for (int32 K = 0; K < Count; ++K) Center[K] = Position(K, Delta, Edge);
		}

		double Overlap(FVector2D Shift, TConstArrayView<FFlight> Earlier, double Edge) const
		{
			double Penalty = 0.;
			for (const auto& Other : Earlier)
			{
				if (FMath::Abs(Other.Center[0].X - Center[0].X) > 900. ||
					FMath::Abs(Other.Center[0].Y - Center[0].Y) > 425.) continue;
				for (int32 K = 0; K < Count; ++K)
				{
					if (Other.Half[K].X == 0. || Half[K].X == 0.) continue;
					const auto Delta = Position(K, Shift, Edge) - Other.Center[K];
					const auto Extent = Half[K] + Other.Half[K] + FVector2D(5., 4.);
					Penalty += FMath::Max(0., Extent.X - FMath::Abs(Delta.X)) *
							   FMath::Max(0., Extent.Y - FMath::Abs(Delta.Y));
				}
			}
			return Penalty;
		}

		double Score(FVector2D Shift, TConstArrayView<FFlight> Earlier, double Edge) const
		{
			return (Shift.Y * Shift.Y + Shift.X * Shift.X * 3.) * .0085 + Overlap(Shift, Earlier, Edge);
		}

		// An intercepted hit produces two independent values. Reserve the two
		// columns together or the absorption can land over a different unit.
		bool PlanBreak(const FFlight& Shield, TConstArrayView<FFlight> Earlier, FVector2D Bounds,
					   const FBox2D& Meter, FVector2D& DamageShift, FVector2D& AbsorbShift, float& Fit)
		{
			if (!Meter.bIsValid) return false;

			const double Edge = Bounds.Y * .051;
			double Limit = Edge;
			const FVector2D Anchor = Meter.GetCenter();
			for (const auto& Bar : Earlier)
			{
				if (!Bar.bMeter || FMath::Abs(Bar.Center[0].X - Anchor.X) >
					Half[Peak].X + Shield.Half[Peak].X + Bar.Half[0].X + 52.) continue;
				const double Bottom = Bar.Center[0].Y + Bar.Half[0].Y;
				if (Bottom < Meter.Min.Y) Limit = FMath::Max(Limit, Bottom + 5.);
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
				if (FMath::Max(X, Gap - X) > 139.) continue;
				bool bOnScreen = true;
				for (int32 K = 0; K < Count; ++K)
				{
					bOnScreen &= Right.Center[K].X + X + Right.Half[K].X <= Bounds.X &&
								 Left.Center[K].X + X - Gap - Left.Half[K].X >= 0.;
				}
				if (!bOnScreen) continue;
				for (const double Lift : {0., -12., -22., -32., -46., -62., -84.})
				{
					const FVector2D A(X, Lift), B(X - Gap, Lift);
					if (Right.Overlap(A, Earlier, Edge) > .01 || Left.Overlap(B, Earlier, Edge) > .01) continue;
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
				if (R - Anchor.X > 144. || Anchor.X - L > 144. ||
					L < Left.Half[Peak].X || R + Right.Half[Peak].X > Bounds.X) continue;
				for (double Step : {0., -6., -12., -18.})
				{
					const double Y = Meter.Max.Y + Step;
					if (Y - Limit < FMath::Max(Right.PeakHeight, Left.PeakHeight) + 10. ||
						Y + FMath::Max(Right.PeakHeight, Left.PeakHeight) > Bounds.Y) continue;
					const FVector2D A = FVector2D(R, Y) - Right.Center[0];
					const FVector2D B = FVector2D(L, Y) - Left.Center[0];
					if (Right.Overlap(A, Earlier, Edge) > .01 || Left.Overlap(B, Earlier, Edge) > .01) continue;
					DamageShift = A;
					AbsorbShift = B;
					Fit = Scale;
					*this = Right;
					return true;
				}
			}
			return false;
		}

		// Keep the bottom of the rising text just clear of its own gauge. When another
		// row is directly above, use the gap between the two gauges. Test at the actual
		// impact first. Only an occupied column can displace a label sideways.
		TOptional<FVector2D> OverOwner(TConstArrayView<FFlight> Earlier, FVector2D Bounds,
									  const FBox2D& Meter, const FEGFloatingValue& Value, float& Fit)
		{
			if (!Meter.bIsValid || PeakHeight <= 0.) return {};
			const double Edge = Bounds.Y * .051;
			const double Span = Meter.GetSize().X * .54;
			const float Minimum = Value.bCritical || Value.bHeavy ? .665f : .76f;
			double Best = TNumericLimits<double>::Max();
			TOptional<FVector2D> Result;
			double Cap = 0.;
			for (double Column : {0., -.29, .29, -.54, .54, -.8, .8, -1., 1.})
			{
				const double X = Column * Span;
				if (X * X * 3. >= Best) continue;
				const double Middle = Center[0].X + X;
				const double Width = Half[Peak].X;
				double Top = Edge;
				double Bottom = Meter.Min.Y - 5.;
				for (const auto& Obstacle : Earlier)
				{
					if (!Obstacle.bMeter || FMath::Abs(Obstacle.Center[0].X - Middle) >
								Width + Obstacle.Half[0].X + 6.) continue;
					const double End = Obstacle.Center[0].Y + Obstacle.Half[0].Y;
					if (End < Meter.Min.Y) Top = FMath::Max(Top, End + 5.);
				}
				const float Largest = float(FMath::Min(1., (Bottom - Top - .1) / (2. * PeakHeight)));
				if (Largest < Minimum) continue;
				for (float Scale : {Largest, .92f, .84f, .76f, .69f, .665f})
				{
					if (Scale > Largest || Scale < Minimum) continue;
					const double Cost = 3. * X * X + FMath::Square((1. - Scale) * 318.);
					if (Cost >= Best) break;
					FFlight Try = *this;
					Try.Ceiling = Top;
					Try.FitInk(Scale);
					if (Middle < Try.Half[Peak].X || Middle + Try.Half[Peak].X > Bounds.X) continue;
					double Raise = 0.;
					for (int32 K = 0; K < Count; ++K)
					{
						Raise = FMath::Min(Raise, Bottom - Try.Center[K].Y - Try.Half[K].Y);
					}
					const FVector2D At(X, Raise);
					if (Try.Overlap(At, Earlier, Edge) > .01) continue;
					Fit = Scale;
					Cap = Top;
					Best = Cost;
					Result = At;
					break;
				}
				if (Best == 0.) break;
			}
			if (Result)
			{
				Ceiling = Cap;
				FitInk(Fit);
			}
			return Result;
		}

		// Reserve a left and right column for the two fast channels. Keep
		// enough space above them for the larger finishers, even if those
		// arrive on a later frame. A short lift is preferable to a long
		// jump away from the owner or a label stranded among other units.
		TOptional<FVector2D> FocusRows(TConstArrayView<FFlight> Earlier, FVector2D Bounds,
									  const FEGFloatingValue& Value, const FBox2D& Meter, float& Fit)
		{
			const bool bUpper = Value.bHeavy || Value.bCritical || Value.Kind == EEGFeedbackKind::Shield;
			const double Edge = Bounds.Y * .051;
			const double Floor = Meter.Min.Y - 5.;
			// Two rows at the back of the board share a stable divider.
			// As the victim advances, bring the upper row forward too
			// instead of leaving gold damage under the match clock.
			// Existing hits keep their original stop throughout.
			const double Header = Edge + FMath::Min(Bounds.Y / 15., (Floor - Edge) * .51);
			const double Split = FMath::Max(Header, Floor - 96.);
			const double Top = bUpper ? Edge : Split + 2.;
			const double Bottom = bUpper ? Split - 2. : Floor;
			const double Axis = Meter.GetCenter().X;
			const double Sign = Value.Kind == EEGFeedbackKind::Strike ? -1. : 1.;
			const double Offset = Axis - Center[0].X;
			for (float Scale : {.84f, .79f, .74f, .70f, .66f, .62f, .58f, .56f})
			{
				FFlight Candidate = *this;
				Candidate.Ceiling = Top;
				Candidate.FitInk(Scale);
				if (2. * Candidate.PeakHeight + .1 > Bottom - Top) continue;
				const double Width = Candidate.Half[Peak].X;
				if (!bUpper && Width > 76.) continue;
				double Raise = TNumericLimits<double>::Max();
				for (int32 I = 0; I < Count; ++I)
					Raise = FMath::Min(Raise, Bottom - Candidate.Center[I].Y - Candidate.Half[I].Y);
				const double Target = bUpper ? 0. : Sign * FMath::Max(61., Width + 3.);
				for (const double Nudge : {0., 8., -8., 17., -17., 28., -28., 44., -44.})
				{
					const double X = Target + Nudge;
					if (FMath::Abs(X) > 103. || (!bUpper && Sign * X < Width + 3.) ||
						Axis + X < Width || Axis + X + Width > Bounds.X) continue;
					const FVector2D At(X + Offset, Raise);
					if (Candidate.Overlap(At, Earlier, Edge) > .01) continue;
					if (Candidate.Position(0, At, Edge).Y - Candidate.Position(Count - 1, At, Edge).Y < 9.) continue;
					*this = Candidate;
					Fit = Scale;
					return At;
				}
			}
			return {};
		}

		// Continuous focus fire is anchored to one meter. Bias the two common
		// channels to opposite sides while leaving the middle to a finisher.
		// Use the gap above the victim before looking for space across the board.
		TOptional<FVector2D> FocusFire(TConstArrayView<FFlight> Earlier, FVector2D Bounds,
									  const FEGFloatingValue& Value, const FBox2D& Meter, float& Fit)
		{
			if (!Meter.bIsValid) return {};
			if (auto Rows = FocusRows(Earlier, Bounds, Value, Meter, Fit)) return Rows;
			const double Edge = Bounds.Y * .051;
			const double Floor = Meter.Min.Y - 5.;
			const bool bAccent = Value.bHeavy || Value.bCritical;
			const double Side = Value.Kind == EEGFeedbackKind::Strike ? -1. : 1.;
			const double Aim = bAccent || Value.Kind == EEGFeedbackKind::Shield ? 0. : Side * 82.;
			const double Offset = Meter.GetCenter().X - Center[0].X;
			const float Ideal = bAccent ? .78f : .84f;
			double Best = TNumericLimits<double>::Max();
			TOptional<FVector2D> Result;
			for (float Scale : {Ideal, .74f, .67f, .61f, .56f})
			{
				FFlight Check = *this;
				Check.FitInk(Scale);
				if (2. * Check.PeakHeight > Floor - Edge) continue;
				const double Width = Check.Half[Peak].X;
				double Bottom = -TNumericLimits<double>::Max();
				for (int32 K = 0; K < Count; ++K)
				{
					Bottom = FMath::Max(Bottom, Check.Center[K].Y + Check.Half[K].Y);
				}
				const double SizeCost = FMath::Square(234. * (Ideal - Scale));
				if (SizeCost >= Best) break;
				for (const double Height : {0., 12., 24., 36., 48., 60.})
				{
					const double Raise = Floor - Bottom - Height;
					if (Check.Center[0].Y + Raise < Edge + Check.PeakHeight - 10.) break;
					const double RowCost = SizeCost + Height * Height;
					if (RowCost >= Best) continue;
					for (int32 Column = -10; Column <= 10; ++Column)
					{
						const double X = Column * 13.;
						const double ScoreAt = RowCost + FMath::Square(X - Aim) + FMath::Square(X) * .32;
						if (ScoreAt >= Best || Center[0].X + Offset + X < Width ||
							Center[0].X + Offset + X > Bounds.X - Width) continue;
						const FVector2D Shift(X + Offset, Raise);
						if (Check.Overlap(Shift, Earlier, Edge) > .01) continue;
						Best = ScoreAt;
						Result = Shift;
						Fit = Scale;
					}
				}
			}
			if (Result)
			{
				Ceiling = Edge;
				FitInk(Fit);
			}
			return Result;
		}

		// Incoming damage and support can be sandwiched between opposing
		// front lines. Try a short side column before crossing the enemy
		// rank or moving the readout down to an empty square.
		TOptional<FVector2D> BesideOwner(TConstArrayView<FFlight> Earlier, FVector2D Bounds,
										const FEGFloatingValue& Value, const FBox2D& Meter, float& Fit)
		{
			if (!Meter.bIsValid || Value.bConcentrated || (Value.Kind != EEGFeedbackKind::Received &&
				Value.Kind != EEGFeedbackKind::Shield && Value.Kind != EEGFeedbackKind::Healing)) return {};
			const double Edge = Bounds.Y * .051;
			const double Side = Meter.GetCenter().X < Bounds.X * .5 ? -1. : 1.;
			const float Minimum = Value.bCritical || Value.bHeavy ? .67f : .61f;
			for (const float Scale : {.96f, .88f, .81f, .76f, .71f, .67f, .61f})
			{
				if (Scale < Minimum) continue;
				FFlight Trial = *this;
				Trial.FitInk(Scale);
				const double Width = Trial.Half[Peak].X;
				const double Span = Meter.GetExtent().X + Width + 6.;
				if (Span > 144.) continue;
				for (const double Delta : {-8., -18., 0., -30.})
				{
					const double Y = Meter.Max.Y + Delta;
					if (Y < Edge + Trial.PeakHeight + 12. || Y + Trial.PeakHeight > Bounds.Y) continue;
					Trial.Ceiling = FMath::Max(Edge, Y - 20. - Trial.PeakHeight);
					for (double Direction : {Side, -Side})
					{
						const double X = Meter.GetCenter().X + Direction * Span;
						if (X < Width || X + Width > Bounds.X) continue;
						const auto At = FVector2D(X, Y) - Trial.Center[0];
						if (Trial.Overlap(At, Earlier, Edge) > .01) continue;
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
		TOptional<FVector2D> Compact(TConstArrayView<FFlight> Earlier, FVector2D Bounds,
									const FEGFloatingValue& Value, float& Fit, double Radius = 144.)
		{
			// Scan from the origin to just over one row above it.
			double Steps[54];
			for (int32 I = 0; I < UE_ARRAY_COUNT(Steps); ++I) Steps[I] = 36. - 5. * I;
			for (float Scale : {1.f, .92f, .84f, .76f, .70f, .64f, .59f, .56f})
			{
				FFlight Try = *this;
				Try.FitInk(Scale);
				for (double Lift : {22., 10.})
				{
					const auto Lane = Try.OpenLane(Earlier, Bounds, Value, Steps, 0., false, Lift, Radius);
					if (!Lane.IsSet()) continue;
					Try.Ceiling = Try.Center[0].Y + Lane.GetValue().Y - Lift - Try.PeakHeight;
					Fit = Scale;
					*this = Try;
					return Lane;
				}
			}
			return {};
		}

		FVector2D Plan(TConstArrayView<FFlight> Earlier, FVector2D Bounds, const FEGFloatingValue& Value,
					   const FBox2D& Meter, float& Fit)
		{
			Fit = 1.f;
			if (Value.bConcentrated)
			{
				if (const auto Seat = FocusFire(Earlier, Bounds, Value, Meter, Fit)) return Seat.GetValue();
			}
			if (const auto Seat = OverOwner(Earlier, Bounds, Meter, Value, Fit)) return Seat.GetValue();
			const auto Default = Choose(Earlier, Bounds, Value);
			const double Edge = Bounds.Y * .051;
			const bool bClear = Overlap(Default, Earlier, Edge) <= .01;
			if (bClear && FMath::Abs(Default.X) <= 68. && Default.Y <= 0.) return Default;
			if (const auto Side = BesideOwner(Earlier, Bounds, Value, Meter, Fit)) return Side.GetValue();
			// A second number can occupy a second band above the first. Test the whole
			// curve in both bands and reserve the one closest to the owner's column.
			static constexpr double Above[] = {-12., -26., -42., -57., -72., -86., -101., -116., -130., -146., -162., -180.};
			const bool bFarRow = Meter.bIsValid && Meter.Min.Y - Edge < 2.75 * PeakHeight;
			const bool bDistant = bFarRow && (!bClear || Default.Y > 0. || FMath::Abs(Default.X) > 124.);
			const float Minimum = Value.bCritical || Value.bHeavy ? .67f : .76f;
			for (const float Size : {1.f, .92f, .84f, .76f, .67f})
			{
				if (Size < Minimum || (!bDistant && Size < .76f)) break;
				FFlight Test = *this;
				Test.FitInk(Size);
				const auto Free = Test.OpenLane(Earlier, Bounds, Value, Above, 0.);
				if (!Free.IsSet()) continue;
				const auto At = Free.GetValue();
				// A compact second hit in the adjacent half column reads with
				// the first one. Keep both near the bar before trying below.
				const double Reach = bDistant ? (Size > Minimum ? 124. : 140.) : (Size == 1.f ? 144. : 88.);
				if (FMath::Abs(At.X + UEGDamageNumber::Travel(Value).X) > Reach) continue;
				if (bClear && Size == 1.f && At.SizeSquared() >= Default.SizeSquared() &&
					Default.Y <= 0. && FMath::Abs(Default.X) < 100.) return Default;
				*this = Test;
				Fit = Size;
				return At;
			}
			// An amount wider than two gauges needs its full lettering if a clear
			// path already exists. For ordinary readouts, prioritise the local gap.
			const bool bWideRun = Meter.bIsValid && Half[Peak].X > Meter.GetSize().X;
			if (!bClear || (!bWideRun && (Default.Y > 36. || FMath::Abs(Default.X) > 140.)))
			{
				if (const auto Near = Compact(Earlier, Bounds, Value, Fit)) return Near.GetValue();
			}
			// No completely local path. Exhaust the adjacent space at
			// gauge height before looking below the row of characters.
			if (Value.bConcentrated && (!bClear || Default.Y > 36.))
			{
				if (const auto Near = Compact(Earlier, Bounds, Value, Fit, 196.)) return Near.GetValue();
			}
			if (!bClear)
			{
				if (const auto Free = FindSpace(Earlier, Bounds, Value, Fit)) return Free.GetValue();
			}
			return Default;
		}

		// When a whole volley leaves only a shallow strip, also try an arc
		// that stops inside it. Compute the cap once at launch. An in-flight
		// label never follows another unit's meter, even if that unit moves.
		double BandTop(double Rise) const
		{
			return FMath::Max(Ceiling, Center[Peak].Y + Rise - Half[Peak].Y - 10.);
		}

		TOptional<FVector2D> OpenLane(TConstArrayView<FFlight> Earlier, FVector2D Bounds,
									  const FEGFloatingValue& Value, TConstArrayView<double> Lifts,
									  double Clearance, bool bShortArc = false, double LocalRise = 0., double Radius = 144.) const
		{
			FVector2D Best = FVector2D::ZeroVector;
			double Cost = TNumericLimits<double>::Max();
			const double Edge = Bounds.Y * .051;
			const double Side = Value.Lane == 0 ? (Center[0].X < Bounds.X * .5 ? -1. : 1.) :
								Value.Lane == 1 ? -1. : 1.;
			// Subtract the intervals blocked by earlier labels. Never reroute a visible hit
			// to make room for a later one.
			// A full three-digit crit clears a 144 px meter by half its ink plus
			// half the meter. A fixed 182 px search could end inside that obstacle.
			const double Reach = LocalRise > 0. ? Radius : FMath::Clamp(Half[Peak].X + 80., 136., 234.);
			// Use the same local interval regardless of which lane won the tie.
			// Travel already contains a small offset to the left or right.
			const double Bias = LocalRise > 0. ? UEGDamageNumber::Travel(Value).X : 0.;
			double MinX = -FMath::Min(Reach, Bounds.X * .125) - Bias;
			double MaxX =  FMath::Min(Reach, Bounds.X * .125) - Bias;
			for (int32 K = 0; K < Count; ++K)
			{
				MinX = FMath::Max(MinX, Half[K].X - Center[K].X);
				MaxX = FMath::Min(MaxX, Bounds.X - Center[K].X - Half[K].X);
			}
			if (MaxX < MinX) return {};
			bool bClear = false;
			TArray<FVector2D, TInlineAllocator<32>> Blocks;
			for (double Rise : Lifts)
			{
				double Limit = bShortArc ? FMath::Max(Edge, BandTop(Rise)) : Edge;
				if (LocalRise > 0.)
				{
					Limit = Center[0].Y + Rise - LocalRise - PeakHeight;
					if (Limit < Edge) continue;
				}
				double Y[Count];
				bool bFits = true;
				for (int32 K = 0; K < Count; ++K)
				{
					Y[K] = Position(K, FVector2D(0., Rise), Limit).Y;
					bFits &= Y[K] + Half[K].Y <= Bounds.Y;
				}
				if (!bFits) continue;
				Blocks.Reset();
				for (const auto& Other : Earlier)
				{
					double Left = MaxX + 1., Right = MinX - 1.;
					for (int32 K = 0; K < Count; ++K)
					{
						if (Half[K].X == 0. || Other.Half[K].X == 0.) continue;
						const auto Gap = Half[K] + Other.Half[K] + FVector2D(7., 5.);
						const double Down = Y[K] - Other.Center[K].Y;
						if (Down < -Gap.Y || Down > Gap.Y + (Other.bMeter ? Clearance : 0.)) continue;
						const double Mid = Other.Center[K].X - Center[K].X;
						Left = FMath::Min(Left, Mid - Gap.X);
						Right = FMath::Max(Right, Mid + Gap.X);
					}
					if (Right >= MinX && Left <= MaxX) Blocks.Emplace(Left, Right);
				}
				Blocks.Sort([](FVector2D L, FVector2D R) { return L.X < R.X; });
				const double High = FMath::Max(0., Edge + Half[Peak].Y - Center[Peak].Y - Rise);
				const double LiftCost = Rise * Rise * 1.35 + 2. * High * High;
				auto TryGap = [&](double Left, double Right)
				{
					if (Left > Right) return;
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
			if (bClear) return Best;
			return {};
		}

		// When a wave of hits fills the strip above the far row, avoid sending
		// every new value to the same edge. Search for an open arc beside the
		// formation, including space below the initial point. First preserve
		// the strip just under each meter for the character's head.
		TOptional<FVector2D> FindSpace(TConstArrayView<FFlight> Earlier, FVector2D Bounds,
										const FEGFloatingValue& Value, float& Fit)
		{
			static constexpr double Lifts[] = {0., -36., -72., 14., 44., 76., 108., 140., 172.,
											   204., 236., 268., 300., 332., 364., 396., 428.};
			const float Minimum = Value.bCritical || Value.bHeavy ? .67f : .76f;
			for (const double Clearance : {76., 0.})
			{
				double Best = TNumericLimits<double>::Max();
				TOptional<FVector2D> Space;
				double Top = Ceiling;
				for (const float Scale : {1.f, .92f, .84f, .76f, .67f})
				{
					if (Scale < Minimum) break;
					const double SizeCost = FMath::Square(590. * (1. - Scale));
					if (SizeCost > Best) break;
					FFlight Candidate = *this;
					Candidate.FitInk(Scale);
					for (bool bShortArc : {false, true})
					{
						const double FixedCost = SizeCost + (bShortArc ? 85. * 85. : 0.);
						if (FixedCost >= Best) continue;
						const auto Opening = Candidate.OpenLane(Earlier, Bounds, Value, Lifts, Clearance, bShortArc);
						if (!Opening.IsSet()) continue;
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

		FVector2D Choose(TConstArrayView<FFlight> Earlier, FVector2D Bounds, const FEGFloatingValue& Value) const
		{
			FVector2D Best = FVector2D::ZeroVector;
			const double Edge = Bounds.Y * .051;
			double Cost = Score(Best, Earlier, Edge);
			if (Cost <= 0.) return Best;
			const double Side = Value.Lane == 0 ? (Center[0].X < Bounds.X * .5 ? -1. : 1.) :
								Value.Lane == 1 ? -1. : 1.;
			static constexpr double Lifts[] = {0., -36., -72., -102., 14.};
			const auto Clear = OpenLane(Earlier, Bounds, Value, Lifts, 0.);
			if (Clear.IsSet()) return Clear.GetValue();
			// If the far rim is already occupied, the space below the row can
			// accommodate full-size ink in the same column. Reserve face clearance
			// below each meter before trying any smaller typography.
			static constexpr double Nearby[] = {38., 65., 92., 119., 146., 173., 200., 227., 254.};
			const auto Under = OpenLane(Earlier, Bounds, Value, Nearby, 76.);
			if (Under.IsSet()) return Under.GetValue();
			// With every free interval exhausted, minimize occluded area without losing
			// the link between the label and its target.
			for (double Rise : {0., -36., -72., -102., 14.})
			{
				for (double Distance : {0., 44., -44., 82., -82., 116., -116., 152., -152.,
									   172., -172.})
				{
					const FVector2D Shift(Side * Distance, Rise);
					if (Shift.SizeSquared() * .0085 >= Cost) continue;
					const FVector2D Apex = Center[Peak] + Shift;
					if (Apex.X < Half[Peak].X || Apex.X > Bounds.X - Half[Peak].X || Apex.Y < Half[Peak].Y) continue;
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
	};
}
