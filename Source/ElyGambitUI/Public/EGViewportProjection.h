#pragma once

#include "CoreMinimal.h"
#include "Layout/Geometry.h"

class APlayerController;
class UWidget;

namespace EGViewportProjection
{
	// Capture once per synchronous HUD update. Never retain camera, DPI or
	// viewport data across frames, players or world travel.
	class ELYGAMBITUI_API FBatch final : FNoncopyable
	{
	public:
		explicit FBatch(APlayerController* Controller);
		bool Project(FVector WorldPoint, FVector2D& OutAbsolute) const;

	private:
		TWeakObjectPtr<APlayerController> Player;
		FGeometry ViewGeometry;
		FVector2D Pixels = FVector2D::ZeroVector;
		FIntRect ViewRect{0, 0, 0, 0};
		FMatrix ViewProjection = FMatrix::Identity;
	};

	ELYGAMBITUI_API FVector2D WidgetScreenPosition(UWidget* Widget, FVector2D Normalized);
	ELYGAMBITUI_API FVector2D WidgetLocalSize(UWidget* Widget);
	ELYGAMBITUI_API bool FromPixels(APlayerController* Controller, FVector2D Pixels, FVector2D& OutAbsolute);
	ELYGAMBITUI_API bool TryProject(APlayerController* Controller, FVector Position, FVector2D& OutAbsolute);
	ELYGAMBITUI_API FVector2D WorldScreenPosition(APlayerController* Controller, FVector Position);
} // namespace EGViewportProjection
