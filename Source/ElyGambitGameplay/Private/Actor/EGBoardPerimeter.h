#pragma once
#include "CoreMinimal.h"

namespace EGBoardGeometry
{
	struct FEGBoardPerimeterSegment
	{
		FVector2D Start;
		FVector2D End;
	};
	struct FEGBoardPerimeterGeometry
	{
		TArray<FEGBoardPerimeterSegment> Segments;
		FVector2D FriendlyCenter = FVector2D::ZeroVector;
		FVector2D EnemyCenter = FVector2D::ZeroVector;
	};

	inline FEGBoardPerimeterGeometry BuildPerimeter(int32 InColumns, int32 InRows, float InCellWidth, float InCellDepth,
													bool bIncreasingColumnIsScreenRight)
	{
		FEGBoardPerimeterGeometry Result;
		if (InColumns < 1 || InRows < 1 || !FMath::IsFinite(InCellWidth) || !FMath::IsFinite(InCellDepth) ||
			InCellWidth <= 0.f || InCellDepth <= 0.f)
		{
			return Result;
		}
		const float W = InColumns * InCellWidth, D = InRows * InCellDepth;
		const float S = bIncreasingColumnIsScreenRight ? 1.f : -1.f;
		const float XP = -S * W * .5f, XE = S * W * .5f, Near = -D * .5f, Far = D * .5f;
		const float Radius = FMath::Min(InCellWidth, InCellDepth) * .4f;
		Result.FriendlyCenter = FVector2D(XP - S * InCellWidth * .5f, Near + InCellDepth * .5f);
		Result.EnemyCenter = FVector2D(XE + S * InCellWidth * .5f, Far - InCellDepth * .5f);
		auto Add = [&](FVector2D A, FVector2D B) { Result.Segments.Add({A, B}); };
		Result.Segments.Reserve(26);
		// Four straight sides, with diagonal corners reserved for the two arcs.
		Add({XP, Near}, {XP, Far - Radius});
		Add({XE, Near + Radius}, {XE, Far});
		Add({XP, Near}, {XE - S * Radius, Near});
		Add({XP + S * Radius, Far}, {XE, Far});
		constexpr int32 ArcSteps = 8;
		for (int32 Arc = 0; Arc < 2; ++Arc)
		{
			auto Point = [&](float T)
			{
				const float Angle = T * PI * .5f;
				return Arc == 0 ? FVector2D(XP + S * Radius * (1.f - FMath::Cos(Angle)),
											Far - Radius + Radius * FMath::Sin(Angle))
								: FVector2D(XE - S * Radius * (1.f - FMath::Cos(Angle)),
											Near + Radius - Radius * FMath::Sin(Angle));
			};
			for (int32 I = 0; I < ArcSteps; ++I)
			{
				Add(Point(static_cast<float>(I) / ArcSteps), Point(static_cast<float>(I + 1) / ArcSteps));
			}
		}
		// The outer three sides of each station meet the square corner and its
		// existing side; the fourth side is shared with the playable perimeter.
		const float PlayerOuter = XP - S * InCellWidth, EnemyOuter = XE + S * InCellWidth;
		Add({XP, Near}, {PlayerOuter, Near});
		Add({PlayerOuter, Near}, {PlayerOuter, Near + InCellDepth});
		Add({PlayerOuter, Near + InCellDepth}, {XP, Near + InCellDepth});
		Add({XE, Far}, {EnemyOuter, Far});
		Add({EnemyOuter, Far}, {EnemyOuter, Far - InCellDepth});
		Add({EnemyOuter, Far - InCellDepth}, {XE, Far - InCellDepth});
		return Result;
	}
} // namespace EGBoardGeometry
