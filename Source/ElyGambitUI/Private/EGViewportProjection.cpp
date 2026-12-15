#include "EGViewportProjection.h"

#include "Components/Widget.h"
#include "Engine/GameViewportClient.h"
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

bool EGViewportProjection::FromPixels(APlayerController* Controller, FVector2D Pixels, FVector2D& OutAbsolute)
{
	UWorld* World = IsValid(Controller) ? Controller->GetWorld() : nullptr;
	UGameViewportClient* Client = World ? World->GetGameViewport() : nullptr;
	if (!IsValid(Client) || Pixels.ContainsNaN())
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

	const FGeometry& Geometry = View->GetCachedGeometry();
	const FVector2D Size = Geometry.GetLocalSize();
	if (Size.X <= 0 || Size.Y <= 0)
	{
		return false;
	}
	const FVector2D Absolute = Geometry.LocalToAbsolute(Pixels * Size / FVector2D(Width, Height));
	if (Absolute.ContainsNaN())
	{
		return false;
	}
	OutAbsolute = Absolute;
	return true;
}

FVector2D EGViewportProjection::WorldScreenPosition(APlayerController* Controller, FVector Position)
{
	FVector2D Absolute = FVector2D::ZeroVector;
	TryProject(Controller, Position, Absolute);
	return Absolute;
}
