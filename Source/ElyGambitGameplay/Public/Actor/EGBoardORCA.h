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
    ELYGAMBITGAMEPLAY_API void ComputeVelocities(const TArray<FEGORCAAgent>& Agents,
        const TArray<TArray<FEGORCALine>>& PerAgentStaticLines, double DeltaTime,
        TArray<FVector2D>& OutVelocities, double TimeHorizon = .65, double TimeHorizonObst = .25);
}
