#pragma once

#include "Screens/EGWorldIndicators.h"

namespace EGNumbers
{
	constexpr double TopEdge(FVector2D Bounds)
	{
		return Bounds.Y * .051;
	}
	float GroupScale(const FEGFloatingValue& Value, TConstArrayView<FEGFloatingValue> Values);
	float WidthFit(double Limit, double Ink);
	FVector2D HeldInk(FVector2D Initial, FVector2D Current);

	// With no new launch there is nothing to collide against. Evaluate only
	// the current point, including the original peak height and stop.
	FVector2D CurrentCenter(const FEGFloatingValue& Value, FVector2D Anchor, FVector2D Delta, double Ceiling,
							double Edge, double HalfHeight, float Fit);

	// Reserve actual glyphs, not the empty 320 px UMG canvas. The allocation is fixed at birth;
	// motion and alpha are entirely time based. Every predicted interval uses the render curve.
	struct FFlight
	{
		static constexpr float Times[] = {0.f,	.07f, UEGDamageNumber::PeakTime, .21f, .29f, .39f, .52f, .68f,
										  .78f, .89f};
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

		explicit FFlight(const FBox2D& Meter);
		FFlight(const FEGFloatingValue& Value, FVector2D Anchor, FVector2D Ink);
		FVector2D Position(int32 K, FVector2D Delta, double Edge) const;
		void FitInk(float Factor);
		void Offset(FVector2D Delta, double Edge);

		// Plan fixes the launch offset, fit and stop for the rest of the event.
		FVector2D Plan(TConstArrayView<FFlight> Earlier, FVector2D Bounds, const FEGFloatingValue& Value,
					   const FBox2D& Meter, float& Fit);
		bool PlanBreak(const FFlight& Shield, TConstArrayView<FFlight> Earlier, FVector2D Bounds, const FBox2D& Meter,
					   FVector2D& DamageShift, FVector2D& AbsorbShift, float& Fit);
		FVector2D Choose(TConstArrayView<FFlight> Earlier, FVector2D Bounds, const FEGFloatingValue& Value) const;
		double Overlap(FVector2D Shift, TConstArrayView<FFlight> Earlier, double Edge,
					   double StopAfter = TNumericLimits<double>::Max()) const;

	private:
		// Travel is vertical after birth. Record the largest *active* horizontal
		// extent so every lane search can reject distant obstacles in one test.
		double MaxHalfWidth = 0.;
		double PreferredSide(const FEGFloatingValue& Value, FVector2D Bounds) const;
		bool Intersects(FVector2D Shift, TConstArrayView<FFlight> Earlier, double Edge) const;
		double Score(FVector2D Shift, TConstArrayView<FFlight> Earlier, double Edge) const;
		double BandTop(double Rise) const;
		TOptional<FVector2D> OpenLane(TConstArrayView<FFlight> Earlier, FVector2D Bounds, const FEGFloatingValue& Value,
									  TConstArrayView<double> Lifts, double Clearance, bool bShortArc = false,
									  double LocalRise = 0., double Radius = 144.) const;
		TOptional<FVector2D> FindSpace(TConstArrayView<FFlight> Earlier, FVector2D Bounds,
									   const FEGFloatingValue& Value, float& Fit);
		TOptional<FVector2D> OverOwner(TConstArrayView<FFlight> Earlier, FVector2D Bounds, const FBox2D& Meter,
									   const FEGFloatingValue& Value, float& Fit);
		TOptional<FVector2D> BesideOwner(TConstArrayView<FFlight> Earlier, FVector2D Bounds,
										 const FEGFloatingValue& Value, const FBox2D& Meter, float& Fit);
		TOptional<FVector2D> FocusRows(TConstArrayView<FFlight> Earlier, FVector2D Bounds,
									   const FEGFloatingValue& Value, const FBox2D& Meter, float& Fit);
		TOptional<FVector2D> FocusFire(TConstArrayView<FFlight> Earlier, FVector2D Bounds,
									   const FEGFloatingValue& Value, const FBox2D& Meter, float& Fit);
		TOptional<FVector2D> Compact(TConstArrayView<FFlight> Earlier, FVector2D Bounds, const FEGFloatingValue& Value,
									 float& Fit, double Radius = 144.);
	};
} // namespace EGNumbers
