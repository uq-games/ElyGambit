#pragma once

#include "CoreMinimal.h"

namespace EGGauges
{
	/** Keep a foreground gauge out of the face of a unit one row behind.
	 *  All distances are Slate units. Bias depends on the projected pair, not screen centre. */
	inline double ClearHeads(const FVector2D& Anchor, const FVector2D& Size, double Bias,
							TConstArrayView<FVector2D> Faces, double Previous, double Surface)
	{
		if (Size.X <= 0. || Size.Y <= 0. || Surface < Size.X) return Bias;
		const double Half = Size.X * .5;
		const double Span = Size.X * .64;
		const double Vertical = Size.Y * .31;
		const double Pad = Size.X * .125;
		const FVector2D Centre = Anchor - FVector2D(0., Vertical);
		auto Score = [&](double Shift)
		{
			if (Centre.X + Shift < Half || Centre.X + Shift + Half > Surface)
				return TNumericLimits<double>::Max();
			double Cost = FMath::Abs(Shift - Bias) + .33 * FMath::Abs(Shift - Previous);
			for (const FVector2D& Face : Faces)
			{
				const double DY = FMath::Abs(Centre.Y - Face.Y);
				const double DX = FMath::Abs(Centre.X + Shift - Face.X);
				const double Cover = 1. - FMath::SmoothStep(Vertical + .40 * Pad, Vertical + 1.40 * Pad, DY);
				Cost += 6. * Cover * FMath::Clamp(Half + Pad - DX, 0., 2. * Pad);
			}
			return Cost;
		};
		double Best = Bias;
		double Lowest = Score(Bias);
		for (const FVector2D& Face : Faces)
		{
			const FVector2D Gap = Face - Centre;
			if (FMath::Abs(Gap.Y) >= Vertical + 1.4 * Pad || FMath::Abs(Gap.X - Bias) >= Half + Pad) continue;
			for (const double Side : {1., -1.})
			{
				const double Shift = FMath::Clamp(Gap.X + Side * (Half + Pad), -Span, Span);
				const double Cost = Score(Shift);
				if (Cost + .1 < Lowest)
				{
					Lowest = Cost;
					Best = Shift;
				}
			}
		}
		return Best;
	}

	// A moving neighbour can walk into the end of a number after it has
	// stopped. Give a grazing badge room without moving the readout. Never
	// swap columns or push a meter over a face to clear a crowded cluster.
	inline double ClearHeld(const FBox2D& Meter, double Owner, double Surface, TConstArrayView<FBox2D> Held,
							TConstArrayView<FBox2D> Others, TConstArrayView<FVector2D> Faces)
	{
		const double Width = Meter.GetSize().X;
		if (Width <= 0. || Surface < Width) return 0.;
		const double Gap = Width * .016;
		double Left = 0., Right = 0.;
		for (const FBox2D& Text : Held)
		{
			if (!Meter.Intersect(Text)) continue;
			Left = FMath::Min(Left, Text.Min.X - Meter.Max.X - Gap);
			Right = FMath::Max(Right, Text.Max.X - Meter.Min.X + Gap);
		}
		if (Left == 0. && Right == 0.) return 0.;
		const double Delta = Right < -Left ? Right : Left;
		if (FMath::Abs(Delta) > .25 * Width) return 0.;
		const FVector2D Move(Delta, 0.);
		const FBox2D Trial(Meter.Min + Move, Meter.Max + Move);
		if (Trial.Min.X < 0. || Trial.Max.X > Surface ||
			FMath::Abs(Trial.GetCenter().X - Owner) > Width * .74) return 0.;
		for (const FBox2D& Text : Held)
			if (Trial.Intersect(Text)) return 0.;
		for (const FBox2D& Bar : Others)
			if (Trial.Intersect(Bar)) return 0.;
		const FBox2D Padded = Trial.ExpandBy(Width * .12);
		for (const FVector2D& Face : Faces)
			if (Padded.IsInsideOrOn(Face)) return 0.;
		return Delta;
	}
}
