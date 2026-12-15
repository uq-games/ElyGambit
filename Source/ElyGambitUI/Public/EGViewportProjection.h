#pragma once

#include "CoreMinimal.h"

class APlayerController;
class UWidget;

namespace EGViewportProjection
{
	ELYGAMBITUI_API FVector2D WidgetScreenPosition(UWidget* Widget, FVector2D Normalized);
	ELYGAMBITUI_API FVector2D WidgetLocalSize(UWidget* Widget);
	ELYGAMBITUI_API bool FromPixels(APlayerController* Controller, FVector2D Pixels, FVector2D& OutAbsolute);
	ELYGAMBITUI_API bool TryProject(APlayerController* Controller, FVector Position, FVector2D& OutAbsolute);
	ELYGAMBITUI_API FVector2D WorldScreenPosition(APlayerController* Controller, FVector Position);
} // namespace EGViewportProjection
