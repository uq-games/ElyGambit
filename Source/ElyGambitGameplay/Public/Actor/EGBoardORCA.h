#pragma once

#include "CoreMinimal.h"

// Feasible velocities are to the left of the directed line.
struct FEGORCALine
{
	FVector2D Point = FVector2D::ZeroVector;
	FVector2D Direction = FVector2D(1., 0.);
};

struct FEGORCAAgent
{
	FVector2D Position = FVector2D::ZeroVector;
	FVector2D Velocity = FVector2D::ZeroVector;
	FVector2D PreferredVelocity = FVector2D::ZeroVector;
	double Radius = 200.;
	double MaxSpeed = 300.;
	bool bMovable = true;
	uint32 TieBreakerId = 0;
};

namespace EGBoardORCA
{
	using FConstraints = TArray<FEGORCALine, TInlineAllocator<32>>;
	constexpr double AgentHorizon = .65;
	constexpr double ObstacleHorizon = .25;

	/** Build hard limits directly into the solver's scratch buffer for moving agents only.
	 * The output must have one slot per input. The writer is consumed synchronously. */
	ELYGAMBITGAMEPLAY_API void Solve(TConstArrayView<FEGORCAAgent> Agents, double DeltaTime,
									 TArrayView<FVector2D> OutVelocities,
									 TFunctionRef<void(int32, FConstraints&)> AddLimits,
									 double TimeHorizon = AgentHorizon, double TimeHorizonObst = ObstacleHorizon);

	ELYGAMBITGAMEPLAY_API void ComputeVelocities(const TArray<FEGORCAAgent>& Agents,
												 const TArray<TArray<FEGORCALine>>& PerAgentStaticLines,
												 double DeltaTime, TArray<FVector2D>& OutVelocities,
												 double TimeHorizon = AgentHorizon,
												 double TimeHorizonObst = ObstacleHorizon);
} // namespace EGBoardORCA
