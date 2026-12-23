#include "Screens/EGNumberFlight.h"

namespace EGNumbers
{
	// A mass elimination can cover an entire row with simultaneous gold
	// totals. Count distinct victims of this pulse, never the ticks of a
	// combo. Compute once at birth, before reserving the ink rectangle.
	float GroupScale(const FEGFloatingValue& Value, TConstArrayView<FEGFloatingValue> Values)
	{
		if (!(Value.bHeavy || Value.bCritical) || Value.bConcentrated || Values.Num() < 4)
		{
			return 1.f;
		}
		TArray<FGuid, TInlineAllocator<8>> Subjects;
		for (const auto& Other : Values)
		{
			if (Other.Birth != Value.Birth || !(Other.bHeavy || Other.bCritical))
			{
				continue;
			}
			Subjects.AddUnique(Other.Subject);
			if (Subjects.Num() >= 7)
			{
				return .74f;
			}
		}
		return 1.f - .065f * FMath::Max(0, Subjects.Num() - 3);
	}

	// A short burst can add a digit after its first frame. Fit the complete
	// updated amount inside the original column without changing its centre.
	float WidthFit(double Limit, double Ink)
	{
		return Limit > 0. && Ink > Limit ? float(Limit / Ink) : 1.f;
	}

	// A subtotal crossing 999 or 9999 is re-typeset at a smaller
	// point size. Keep its original vertical clearance throughout
	// the rise and hold, even after the text has been remeasured.
	FVector2D HeldInk(FVector2D Initial, FVector2D Current)
	{
		return FVector2D(FMath::Min(Initial.X, Current.X), Initial.Y);
	}

	// Reduced font size or a late subtotal must not push the centre down.
	static FVector2D StopAt(FVector2D Center, double Ceiling, double Edge, double PeakHeight)
	{
		Center.Y = FMath::Max(Center.Y, FMath::Max(Ceiling, Edge) + PeakHeight);
		return Center;
	}

	FVector2D CurrentCenter(const FEGFloatingValue& Value, FVector2D Anchor, FVector2D Delta, double Ceiling,
							double Edge, double HalfHeight, float Fit)
	{
		const double PeakHeight = HalfHeight * UEGDamageNumber::PeakScale(Value) * Fit;
		return StopAt(Anchor + UEGDamageNumber::Travel(Value) + Delta, Ceiling, Edge, PeakHeight);
	}

	FFlight::FFlight(const FBox2D& Meter) : bMeter(true), MaxHalfWidth(Meter.GetExtent().X)
	{
		for (int32 K = 0; K < Count; ++K)
		{
			Center[K] = Meter.GetCenter();
			Half[K] = Meter.GetExtent();
		}
	}

	FFlight::FFlight(const FEGFloatingValue& Value, FVector2D Anchor, FVector2D Ink)
	{
		auto Sample = Value;
		PeakHeight = Ink.Y * UEGDamageNumber::PeakScale(Value);
		for (int32 K = 0; K < Count; ++K)
		{
			Sample.Progress = FMath::Min(1.f, Value.Progress + Times[K]);
			Center[K] = Anchor + UEGDamageNumber::Travel(Sample);
			Half[K] = Ink * UEGDamageNumber::PopScale(Sample);
			// A hit can still have half opacity at .88. Keep the following
			// sample reserved to cover crossings between time steps.
			if (Sample.Progress >= Release)
			{
				Half[K].X = 0.;
			}
			MaxHalfWidth = FMath::Max(MaxHalfWidth, Half[K].X);
		}
	}

	// Flatten only the lift approaching the far viewport edge. The same continuous
	// trajectory is used for collision reservations, so the flight never changes lanes.
	FVector2D FFlight::Position(int32 K, FVector2D Delta, double Edge) const
	{
		return StopAt(Center[K] + Delta, Ceiling, Edge, PeakHeight);
	}

	void FFlight::FitInk(float Factor)
	{
		PeakHeight *= Factor;
		MaxHalfWidth *= Factor;
		for (FVector2D& Extent : Half)
		{
			Extent *= Factor;
		}
	}

	void FFlight::Offset(FVector2D Delta, double Edge)
	{
		for (int32 K = 0; K < Count; ++K)
		{
			Center[K] = Position(K, Delta, Edge);
		}
	}

	double FFlight::Overlap(FVector2D Shift, TConstArrayView<FFlight> Earlier, double Edge, double StopAfter) const
	{
		double Penalty = 0.;
		for (const auto& Other : Earlier)
		{
			if (FMath::Abs(Other.Center[0].X - Center[0].X) > 900. ||
				FMath::Abs(Other.Center[0].Y - Center[0].Y) > 425. ||
				FMath::Abs(Other.Center[0].X - (Center[0].X + Shift.X)) >= MaxHalfWidth + Other.MaxHalfWidth + 5.)
			{
				continue;
			}
			for (int32 K = 0; K < Count; ++K)
			{
				if (Other.Half[K].X == 0. || Half[K].X == 0.)
				{
					continue;
				}
				const auto Delta = Position(K, Shift, Edge) - Other.Center[K];
				const auto Extent = Half[K] + Other.Half[K] + FVector2D(5., 4.);
				Penalty +=
					FMath::Max(0., Extent.X - FMath::Abs(Delta.X)) * FMath::Max(0., Extent.Y - FMath::Abs(Delta.Y));
				if (Penalty > StopAfter)
				{
					return Penalty;
				}
			}
		}
		return Penalty;
	}

	bool FFlight::Intersects(FVector2D Shift, TConstArrayView<FFlight> Earlier, double Edge) const
	{
		constexpr double Tolerance = .01;
		return Overlap(Shift, Earlier, Edge, Tolerance) > Tolerance;
	}

	double FFlight::Score(FVector2D Shift, TConstArrayView<FFlight> Earlier, double Edge) const
	{
		return (Shift.Y * Shift.Y + Shift.X * Shift.X * 3.) * .0085 + Overlap(Shift, Earlier, Edge);
	}
} // namespace EGNumbers
