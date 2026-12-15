#pragma once

#include "CoreMinimal.h"
#include "Components/SlateWrapperTypes.h"

namespace EGView
{
	inline ESlateVisibility Label(bool bVisible)
	{
		return bVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
	}
	inline ESlateVisibility Group(bool bVisible)
	{
		return bVisible ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed;
	}
	inline ESlateVisibility Action(bool bVisible)
	{
		return bVisible ? ESlateVisibility::Visible : ESlateVisibility::Collapsed;
	}
	inline FText Number(int32 Value)
	{
		return FText::AsNumber(Value, &FNumberFormattingOptions::DefaultNoGrouping());
	}
	inline FText Fraction(int32 Current, int32 Max)
	{
		return FText::FromString(FString::Printf(TEXT("%d / %d"), Current, Max));
	}
	inline float Ratio(float Value, float Max)
	{
		return Max > 0.f ? FMath::Clamp(Value / Max, 0.f, 1.f) : 0.f;
	}
} // namespace EGView
