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
	inline void Roles(const TArray<FText>& Labels, const FText& Source, FText& First, FText& Second)
	{
		if (!Labels.IsEmpty())
		{
			First = Labels[0];
			Second = Labels.Num() > 1 ? Labels[1] : FText();
			return;
		}
		TArray<FString> Words;
		Source.ToString().ParseIntoArrayWS(Words);
		First = Words.IsEmpty() ? FText() : FText::FromString(Words[0]);
		Second = Words.Num() < 2 ? FText() : FText::FromString(Words.Last());
	}

	// Escape authored text before inserting rich runs, including decimal values and percentages.
	inline FText Highlight(const FText& Source)
	{
		const FString Plain = Source.ToString()
								  .Replace(TEXT("&"), TEXT("&amp;"))
								  .Replace(TEXT("<"), TEXT("&lt;"))
								  .Replace(TEXT(">"), TEXT("&gt;"));
		FString Markup;
		for (int32 I = 0; I < Plain.Len();)
		{
			if (!FChar::IsDigit(Plain[I]))
			{
				Markup.AppendChar(Plain[I++]);
				continue;
			}
			Markup += TEXT("<Skill>");
			do
			{
				Markup.AppendChar(Plain[I++]);
			} while (I < Plain.Len() && (FChar::IsDigit(Plain[I]) || Plain[I] == '.' || Plain[I] == '%'));
			Markup += TEXT("</>");
		}
		return FText::FromString(Markup);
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
