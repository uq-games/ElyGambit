#pragma once

#include "Components/DynamicEntryBox.h"
#include "EGViewportProjection.h"

namespace EGIndicators
{
	template <typename T> bool MatchEntries(UDynamicEntryBox& Surface, int32 DesiredCount)
	{
		while (Surface.GetAllEntries().Num() > DesiredCount)
		{
			Surface.RemoveEntry(Surface.GetAllEntries().Last());
		}
		while (Surface.GetAllEntries().Num() < DesiredCount)
		{
			auto* Entry = Surface.CreateEntry<T>();
			if (!ensure(Entry))
			{
				return false;
			}
			Entry->SetVisibility(ESlateVisibility::HitTestInvisible);
			Entry->ForceLayoutPrepass();
		}
		return true;
	}

	inline FBox2D ConvertRect(const FBox2D& Rect, const UWidget& Source, const UWidget& Target)
	{
		const FGeometry& From = Source.GetCachedGeometry();
		const FGeometry& To = Target.GetCachedGeometry();
		return FBox2D(To.AbsoluteToLocal(From.LocalToAbsolute(Rect.Min)),
					  To.AbsoluteToLocal(From.LocalToAbsolute(Rect.Max)));
	}

	inline FBox2D WidgetBounds(const UWidget& Widget, const UWidget& Surface)
	{
		const FVector2D Size = Widget.GetCachedGeometry().GetLocalSize();
		return ConvertRect(FBox2D(FVector2D::ZeroVector, Size), Widget, Surface);
	}

	inline bool ProjectAnchor(const EGViewportProjection::FBatch& View, const UDynamicEntryBox& Surface,
							  FVector WorldPoint, FVector2D& Local)
	{
		const FGeometry& Geometry = Surface.GetCachedGeometry();
		const FVector2D Bounds = Geometry.GetLocalSize();
		FVector2D Position;
		if (Bounds.X <= 0. || Bounds.Y <= 0. || !View.Project(WorldPoint, Position))
		{
			return false;
		}
		Local = Geometry.AbsoluteToLocal(Position);
		return Local.X >= 0 && Local.Y >= 0 && Local.X <= Bounds.X && Local.Y <= Bounds.Y;
	}
} // namespace EGIndicators
