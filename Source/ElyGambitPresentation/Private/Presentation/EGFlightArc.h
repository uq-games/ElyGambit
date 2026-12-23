#pragma once

#include "CoreMinimal.h"
#include "Math/RotationMatrix.h"

namespace EGFlightArc
{
	struct FSample
	{
		FVector Location;
		FVector Tangent;
	};

	// Cosmetic sample of a quadratic path. The derivative is measured over
	// normalized time, so orientation is independent of the previous frame.
	inline FSample Evaluate(const FVector& Start, const FVector& End, double Progress, double Rise)
	{
		const double T = FMath::Clamp(Progress, 0., 1.);
		const double K = 4. * Rise;
		return {FMath::Lerp(Start, End, T) + FVector::UpVector * (K * T * (1. - T)),
				End - Start + FVector::UpVector * (K * (1. - 2. * T))};
	}

	// Roll about the true path tangent. Project the eye into its normal plane so
	// that a curving trajectory can't turn a wing to a line on the board.
	inline FQuat WingFrame(const FVector& Axis, const FVector& ToView, double RollDegrees, double BankLimit)
	{
		const FVector Face = FVector::VectorPlaneProject(ToView, Axis);
		const FQuat Basis = Face.IsNearlyZero() ? Axis.ToOrientationQuat()
											   : FRotationMatrix::MakeFromXZ(Axis, Face).ToQuat();
		// Preserve the authored angular speed at zero, ease to either limit.
		const double Bank = BankLimit > 0. ? BankLimit * FMath::Sin(RollDegrees / BankLimit) : 0.;
		return Basis * FQuat(FVector::ForwardVector, FMath::DegreesToRadians(Bank));
	}
} // namespace EGFlightArc
