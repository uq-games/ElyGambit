#include "EGViewportProjection.h"

#include "Components/Widget.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "SceneView.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Widgets/SViewport.h"

FVector2D EGViewportProjection::WidgetScreenPosition(UWidget* Widget, FVector2D Normalized)
{
	if (!IsValid(Widget))
	{
		return FVector2D::ZeroVector;
	}
	const FGeometry& Geometry = Widget->GetCachedGeometry();
	return Geometry.LocalToAbsolute(Geometry.GetLocalSize() * Normalized);
}

FVector2D EGViewportProjection::WidgetLocalSize(UWidget* Widget)
{
	return IsValid(Widget) ? Widget->GetCachedGeometry().GetLocalSize() : FVector2D::ZeroVector;
}

bool EGViewportProjection::TryProject(APlayerController* Controller, FVector Position, FVector2D& OutAbsolute)
{
	FVector2D Pixels;
	return IsValid(Controller) && !Position.ContainsNaN() &&
		   Controller->ProjectWorldLocationToScreen(Position, Pixels) && FromPixels(Controller, Pixels, OutAbsolute);
}

namespace
{
	bool CaptureViewport(APlayerController* Controller, FGeometry& Geometry, FVector2D& Pixels)
	{
		UWorld* World = IsValid(Controller) ? Controller->GetWorld() : nullptr;
		UGameViewportClient* Client = World ? World->GetGameViewport() : nullptr;
		if (!IsValid(Client))
		{
			return false;
		}
		const auto View = Client->GetGameViewportWidget();
		if (!View.IsValid())
		{
			return false;
		}
		int32 Width = 0;
		int32 Height = 0;
		Controller->GetViewportSize(Width, Height);
		if (Width <= 0 || Height <= 0)
		{
			return false;
		}
		Geometry = View->GetCachedGeometry();
		Pixels = FVector2D(Width, Height);
		const FVector2D Size = Geometry.GetLocalSize();
		return Size.X > 0. && Size.Y > 0.;
	}

	bool ToAbsolute(const FGeometry& Geometry, FVector2D Resolution, FVector2D Point, FVector2D& OutAbsolute)
	{
		if (Point.ContainsNaN())
		{
			return false;
		}
		const FVector2D Size = Geometry.GetLocalSize();
		const FVector2D Absolute = Geometry.LocalToAbsolute(Point * Size / Resolution);
		if (Absolute.ContainsNaN())
		{
			return false;
		}
		OutAbsolute = Absolute;
		return true;
	}
} // namespace

bool EGViewportProjection::FromPixels(APlayerController* Controller, FVector2D Pixels, FVector2D& OutAbsolute)
{
	FGeometry Geometry;
	FVector2D Resolution;
	return CaptureViewport(Controller, Geometry, Resolution) && ToAbsolute(Geometry, Resolution, Pixels, OutAbsolute);
}

EGViewportProjection::FBatch::FBatch(APlayerController* Controller)
{
	if (!CaptureViewport(Controller, ViewGeometry, Pixels))
	{
		return;
	}
	ULocalPlayer* Local = Controller->GetLocalPlayer();
	if (!Local || !Local->ViewportClient || !Local->ViewportClient->Viewport)
	{
		return;
	}
	FSceneViewProjectionData Data;
	if (Local->GetProjectionData(Local->ViewportClient->Viewport, Data))
	{
		ViewProjection = Data.ComputeViewProjectionMatrix();
		ViewRect = Data.GetConstrainedViewRect();
		Player = Controller;
	}
}

bool EGViewportProjection::FBatch::Project(FVector WorldPoint, FVector2D& OutAbsolute) const
{
	// Same constrained, non-player-relative projection as ProjectWorldLocationToScreen.
	// Per-point controller overrides still run, even with a shared camera matrix.
	const APlayerController* Controller = Player.Get();
	FVector2D Point;
	return Controller && !WorldPoint.ContainsNaN() &&
		   FSceneView::ProjectWorldToScreen(WorldPoint, ViewRect, ViewProjection, Point) &&
		   Controller->PostProcessWorldToScreen(WorldPoint, Point, false) &&
		   ToAbsolute(ViewGeometry, Pixels, Point, OutAbsolute);
}

FVector2D EGViewportProjection::WorldScreenPosition(APlayerController* Controller, FVector Position)
{
	FVector2D Absolute = FVector2D::ZeroVector;
	TryProject(Controller, Position, Absolute);
	return Absolute;
}
