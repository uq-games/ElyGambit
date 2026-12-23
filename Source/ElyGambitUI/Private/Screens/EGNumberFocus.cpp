#include "Screens/EGNumberFlight.h"

namespace EGNumbers
{
	// Continuous focus fire is anchored to one meter. Bias the two common
	// channels to opposite sides while leaving the middle to a finisher.
	// Use the gap above the victim before looking for space across the board.
	TOptional<FVector2D> FFlight::FocusFire(TConstArrayView<FFlight> Earlier, FVector2D Bounds,
											const FEGFloatingValue& Value, const FBox2D& Meter, float& Fit)
	{
		if (!Meter.bIsValid)
		{
			return {};
		}
		if (auto Rows = FocusRows(Earlier, Bounds, Value, Meter, Fit))
		{
			return Rows;
		}
		const double Edge = TopEdge(Bounds);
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
			if (2. * Check.PeakHeight > Floor - Edge)
			{
				continue;
			}
			const double Width = Check.Half[Peak].X;
			double Bottom = -TNumericLimits<double>::Max();
			for (int32 K = 0; K < Count; ++K)
			{
				Bottom = FMath::Max(Bottom, Check.Center[K].Y + Check.Half[K].Y);
			}
			const double SizeCost = FMath::Square(234. * (Ideal - Scale));
			if (SizeCost >= Best)
			{
				break;
			}
			for (const double Height : {0., 12., 24., 36., 48., 60.})
			{
				const double Raise = Floor - Bottom - Height;
				if (Check.Center[0].Y + Raise < Edge + Check.PeakHeight - 10.)
				{
					break;
				}
				const double RowCost = SizeCost + Height * Height;
				if (RowCost >= Best)
				{
					continue;
				}
				for (int32 Column = -10; Column <= 10; ++Column)
				{
					const double X = Column * 13.;
					const double ScoreAt = RowCost + FMath::Square(X - Aim) + FMath::Square(X) * .32;
					if (ScoreAt >= Best || Center[0].X + Offset + X < Width ||
						Center[0].X + Offset + X > Bounds.X - Width)
					{
						continue;
					}
					const FVector2D Shift(X + Offset, Raise);
					if (Check.Intersects(Shift, Earlier, Edge))
					{
						continue;
					}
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

	// Reserve a left and right column for the two fast channels. Keep
	// enough space above them for the larger finishers, even if those
	// arrive on a later frame. A short lift is preferable to a long
	// jump away from the owner or a label stranded among other units.
	TOptional<FVector2D> FFlight::FocusRows(TConstArrayView<FFlight> Earlier, FVector2D Bounds,
											const FEGFloatingValue& Value, const FBox2D& Meter, float& Fit)
	{
		const bool bUpper = Value.bHeavy || Value.bCritical || Value.Kind == EEGFeedbackKind::Shield;
		const double Edge = TopEdge(Bounds);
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
			if (2. * Candidate.PeakHeight + .1 > Bottom - Top)
			{
				continue;
			}
			const double Width = Candidate.Half[Peak].X;
			if (!bUpper && Width > 76.)
			{
				continue;
			}
			double Raise = TNumericLimits<double>::Max();
			for (int32 I = 0; I < Count; ++I)
			{
				Raise = FMath::Min(Raise, Bottom - Candidate.Center[I].Y - Candidate.Half[I].Y);
			}
			const double Target = bUpper ? 0. : Sign * FMath::Max(61., Width + 3.);
			for (const double Nudge : {0., 8., -8., 17., -17., 28., -28., 44., -44.})
			{
				const double X = Target + Nudge;
				if (FMath::Abs(X) > 103. || (!bUpper && Sign * X < Width + 3.) || Axis + X < Width ||
					Axis + X + Width > Bounds.X)
				{
					continue;
				}
				const FVector2D At(X + Offset, Raise);
				if (Candidate.Intersects(At, Earlier, Edge))
				{
					continue;
				}
				if (Candidate.Position(0, At, Edge).Y - Candidate.Position(Count - 1, At, Edge).Y < 9.)
				{
					continue;
				}
				*this = Candidate;
				Fit = Scale;
				return At;
			}
		}
		return {};
	}
} // namespace EGNumbers
