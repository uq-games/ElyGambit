#pragma once

#include "Presentation/EGCombatCue.h"

namespace EGStroke
{
	struct FSample
	{
		FVector Center;
		FVector Axis;
		double Length;
		double Width;
	};

	// Lightning grows out of a point directly above the moving target, a brush
	// paints the board plane and a chord unfolds from the selected gun barrel.
	// Longer shots slide the tail forward only after reaching the art budget.
	inline FSample Evaluate(EEGShotPath Path, FVector Start, FVector Aim, double T, double Limit, double Spin)
	{
		T = FMath::Clamp(T, 0., 1.);
		double Progress = T;
		double Width = 1.;
		if (Path == EEGShotPath::Skyfall)
		{
			Start = Aim + FVector::UpVector * Limit;
			// Three quick steps of the leader. Preserve both endpoints and monotonicity.
			const double Leader = T * (1.44 - .44 * T);
			Progress = Leader + .021 * FMath::Sin(6. * UE_DOUBLE_PI * Leader);
			Width = .84 + .14 * FMath::Cos(8. * UE_DOUBLE_PI * T);
		}
		else if (Path == EEGShotPath::Paint)
		{
			Aim.Z = Start.Z;
			Progress = T * (1.32 - .32 * T);
			Width = 1. + .09 * FMath::Sin(FMath::DegreesToRadians(Spin) * 8.);
		}
		else if (Path == EEGShotPath::Chord)
		{
			// The onset is fast enough to clear the shooter's meter. A slower
			// final vibration on the staff still ends exactly at the hit time.
			Progress = .47 * T + .53 * (1. - FMath::Pow(1. - T, 7.));
			Width = 1. + .13 * FMath::Sin(4. * UE_DOUBLE_PI * T);
		}

		const FVector Axis = (Aim - Start).GetSafeNormal(SMALL_NUMBER, FVector::ForwardVector);
		const double Reach = FVector::Distance(Aim, Start) * Progress;
		const double Length = FMath::Min(Reach, Limit);
		Width *= FMath::Sqrt(FMath::Clamp(Length / 395., .0025, 1.));
		return {Start + Axis * (Reach - .5 * Length), Axis, Length, Width};
	}

	// The projectile can confirm before or after the cue subsystem ticks. The
	// interval ending at contact belongs to the flight, never to the afterimage.
	inline bool AdvanceContact(float& Remaining, uint64 ContactFrame, uint64 Frame, float Seconds, bool bSuspended)
	{
		if (!bSuspended && Frame != ContactFrame) Remaining -= Seconds;
		return Remaining <= 0.f;
	}

	// Hold the just-completed silhouette for the contact flash, then contract
	// towards the centre line. No target reference is retained during decay.
	inline double Fade(double NormalizedAge)
	{
		return (1. + .13 * FMath::Sin(UE_DOUBLE_PI * FMath::Clamp(NormalizedAge * 3., 0., 1.))) *
			   (1. - FMath::SmoothStep(.34, 1., NormalizedAge));
	}
} // namespace EGStroke
