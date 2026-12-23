#include "Screens/EGWorldIndicators.h"

#include "Screens/EGIndicatorGeometry.h"
#include "Screens/EGGaugeClearance.h"
#include "CommonTextBlock.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/SlateRenderer.h"
#include "Components/CanvasPanel.h"
#include "Components/Image.h"
#include "Components/ProgressBar.h"
#include "GameFramework/PlayerController.h"
#include "Screens/EGBoardScreens.h"
#include "ViewModels/EGViewText.h"

namespace
{
	double Clearance(const FBox2D& Rect, double Left, double Width)
	{
		return Left + Width > Rect.Min.X && Left < Rect.Max.X ? Rect.Max.Y : 0.;
	}
} // namespace

void UEGUnitVitals::SetGauge(const FEGUnitGauge& Data)
{
	if (LastLevel != Data.Level)
	{
		LastLevel = Data.Level;
		Level->SetText(EGView::Number(Data.Level));
	}
	if (!Status->GetText().EqualTo(Data.State))
	{
		Status->SetText(Data.State);
	}
	Status->SetVisibility(EGView::Label(!Data.State.IsEmpty()));
	Ascended->SetVisibility(EGView::Label(Data.bAwakened));
	FriendlyLife->SetVisibility(EGView::Label(Data.bAlly));
	HostileLife->SetVisibility(EGView::Label(!Data.bAlly));
	(Data.bAlly ? FriendlyLife : HostileLife)->SetPercent(Data.Life);
	Energy->SetPercent(Data.Mana);
	Protection->SetVisibility(EGView::Label(Data.Shield > 0.f));
	Protection->SetPercent(Data.Shield);
}

float UEGDamageNumber::PeakScale(const FEGFloatingValue& Data)
{
	return Data.bHeavy || Data.bCritical ? 1.60f : Data.Kind == EEGFeedbackKind::Skill ? 1.46f : 1.32f;
}

float UEGDamageNumber::PopScale(const FEGFloatingValue& Data)
{
	const float T = Data.Progress;
	const bool bGold = Data.bHeavy || Data.bCritical;
	const bool bSkill = Data.Kind == EEGFeedbackKind::Skill;
	const float Peak = PeakScale(Data);
	const float Rest = (bGold ? 1.10f : bSkill ? 1.04f : 1.f) + .06f * Data.Intensity;
	if (T < PeakTime)
	{
		return FMath::InterpEaseOut(.35f, Peak, T / PeakTime, 2.3f);
	}
	return FMath::Lerp(Peak, Rest, FMath::SmoothStep(PeakTime, .32f, T));
}

FVector2D UEGDamageNumber::Travel(const FEGFloatingValue& Data)
{
	// The lane only breaks ties at birth. World X, the pop scale, hit power and frame
	// rate have no influence on the trajectory. Fade in place after the short rise.
	const double Column = Data.Lane == 1 ? -4. : Data.Lane == 2 ? 4. : 0.;
	const double Remaining = 1. - FMath::Clamp(double(Data.Progress) / .30, 0., 1.);
	return FVector2D(Column, -36. - 40. * (1. - Remaining * Remaining));
}

void UEGDamageNumber::SetValue(const FEGFloatingValue& Data)
{
	UCommonTextBlock* Label = nullptr;
	switch (Data.Kind)
	{
		case EEGFeedbackKind::Evade:
			Label = Evade;
			break;
		case EEGFeedbackKind::Healing:
			Label = Heal;
			break;
		case EEGFeedbackKind::Received:
			Label = Received;
			break;
		case EEGFeedbackKind::Shield:
			Label = Absorb;
			break;
		case EEGFeedbackKind::Skill:
			Label = Skill;
			break;
		default:
			Label = Hit;
			break;
	}
	if (Caption.Get() != Label)
	{
		if (Caption.IsValid())
		{
			Caption->SetFont(NormalFont);
			Caption->SetColorAndOpacity(NormalColor);
			Caption->SetVisibility(ESlateVisibility::Hidden);
		}
		Caption = Label;
		NormalFont = Label->GetFont();
		NormalColor = Label->GetColorAndOpacity();
		bEmphasized = false;
		LastNumber = INDEX_NONE;
		Label->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	const bool bGold = Data.bHeavy || Data.bCritical;
	// A four-digit finisher can land on three neighbours on the same frame.
	// Preserve the overshoot curve and remeasure at a smaller point size for the longer run.
	const int32 HeavySize = Data.Number >= 10000 ? 46 : Data.Number >= 1000 ? 50 : 55;
	if (bGold != bEmphasized || (bGold && Label->GetFont().Size != HeavySize))
	{
		bEmphasized = bGold;
		FSlateFontInfo Typeface = NormalFont;
		if (bGold)
		{
			Typeface.Size = HeavySize;
			Typeface.OutlineSettings.OutlineSize = 4;
		}
		Label->SetFont(Typeface);
		Label->SetColorAndOpacity(bGold ? FSlateColor(Label == Received ? FLinearColor(1.f,.255f,.155f) :
														 FLinearColor(1.f,.64f,.102f)) : NormalColor);
		LastNumber = INDEX_NONE;
	}
	// Heavy damage and a critical can have exactly the same amount and font.
	// A pooled widget must still remeasure when the star comes or goes.
	if (LastNumber != Data.Number || bStarred != Data.bCritical || bLongBatch != Data.bConcentrated)
	{
		LastNumber = Data.Number;
		bStarred = Data.bCritical;
		bLongBatch = Data.bConcentrated;
		const auto Formatted = [this, Label](int32 Amount)
		{
			const FText Value = EGView::Number(Amount);
			if (Label == Heal)
				return FText::Format(NSLOCTEXT("EGNumber", "Heal", "+{0}"), Value);
			if (Label == Absorb)
				return FText::Format(NSLOCTEXT("EGNumber", "Absorb", "吸收 {0}"), Value);
			return bStarred ? FText::Format(NSLOCTEXT("EGNumber", "Heavy", "★{0}"), Value) : Value;
		};
		if (Label != Evade) Label->SetText(Formatted(Data.Number));
		const auto& Font = Label->GetFont();
		const auto Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
		const FVector2D Run(Measure->Measure(Label->GetText(), Font));
		// Side bearings, dark outline, two-pixel shadow and a safety margin for the glyphs.
		Ink = FVector2D(Run.X * .5 + 6., Font.Size * .55 + 6.);
		BatchHalfWidth = Ink.X;
		// A small tick and a finisher may aggregate before the peak. Reserve
		// the formatted run in the actual font, including shield/crit prefixes.
		// Keep the full amount and the same vertical path.
		// The long focus subtotal can reach four digits. A short burst has
		// a fixed ink reservation and scales a late extra digit to fit.
		const bool bLongSkill = Data.bConcentrated;
		if (Label != Evade && Data.Number < (bLongSkill ? 1000 : 100))
		{
			const auto Wide = Measure->Measure(Formatted(bLongSkill ? 8888 : 888), Font);
			BatchHalfWidth = FMath::Max(Ink.X, Wide.X * .5 + 7.);
		}
	}
	const float T = Data.Progress;
	SetRenderTransformPivot(FVector2D(.5, .5));
	SetRenderOpacity(1.f - FMath::SmoothStep(.76f, 1.f, T));
}

FBox2D UEGBoardHUD::MeterBoundsIn(const FGuid& Subject, const UWidget& Surface) const
{
	if (const auto* Meter = MeterBounds.Find(Subject); Meter && Vitals)
	{
		return EGIndicators::ConvertRect(*Meter, *Vitals, Surface);
	}
	return FBox2D(ForceInit);
}

void UEGBoardHUD::SetMeters(const TArray<FEGUnitGauge>& Gauges)
{
	using namespace EGIndicators;
	if (!Phase || !Vitals || !MatchEntries<UEGUnitVitals>(*Vitals, Gauges.Num()) || Gauges.IsEmpty())
	{
		MeterBounds.Reset();
		return;
	}
	TArray<FBox2D, TInlineAllocator<32>> Placed;
	const FVector2D Surface = Vitals->GetCachedGeometry().GetLocalSize();
	const auto HeaderBounds = WidgetBounds(*Phase, *Vitals);
	const EGViewportProjection::FBatch View(GetOwningPlayer());
	struct FGaugeProjection
	{
		TOptional<FVector2D> Head;
		TOptional<FVector2D> Face;
		TOptional<double> PreviousX;
	};
	// Collect before replacing the map, so a reordered gauge still gets
	// the correct previous column without allocating a new map every frame.
	TArray<FGaugeProjection, TInlineAllocator<32>> Markers;
	for (const auto& Gauge : Gauges)
	{
		auto& Marker = Markers.Emplace_GetRef();
		FVector2D Head, Crown;
		if (!ProjectAnchor(View, *Vitals, Gauge.Anchor, Head))
		{
			continue;
		}
		if (Gauge.Top && ProjectAnchor(View, *Vitals, Gauge.Top.GetValue(), Crown))
		{
			Head.Y = FMath::Min(Head.Y, Crown.Y);
		}
		Marker.Head = Head;
		FVector2D Face;
		if (Gauge.Face && ProjectAnchor(View, *Vitals, Gauge.Face.GetValue(), Face))
		{
			Marker.Face = Face;
		}
		if (const auto* Old = MeterBounds.Find(Gauge.Id))
		{
			Marker.PreviousX = Old->GetCenter().X;
		}
	}
	MeterBounds.Reset();
	for (int32 I = 0; I < Gauges.Num(); ++I)
	{
		auto* Gauge = CastChecked<UEGUnitVitals>(Vitals->GetAllEntries()[I]);
		if (!Markers[I].Head)
		{
			Gauge->SetVisibility(ESlateVisibility::Hidden);
			continue;
		}
		const FVector2D Anchor = Markers[I].Head.GetValue();
		Gauge->SetVisibility(ESlateVisibility::HitTestInvisible);
		Gauge->SetGauge(Gauges[I]);
		const auto Size = Gauge->GetDesiredSize();
		// Give the firing lane space when an ally stands immediately in
		// front of a foe. Ease in by separation so walking does not make
		// the gauge jump. Keep the footprint over its owner's column.
		double Stagger = Gauges[I].RiderId.IsValid() ? Size.X * .47 : 0.;
		if (Gauges[I].bAlly && Size.X > 0. && Size.Y > 0.)
		{
			for (int32 J = 0; J < Gauges.Num(); ++J)
			{
				if (Gauges[J].bAlly || !Markers[J].Head.IsSet()) continue;
				const FVector2D Gap = Anchor - Markers[J].Head.GetValue();
				const double Share = (1. - FMath::SmoothStep(.08, .60, FMath::Abs(Gap.X) / Size.X)) *
									 (1. - FMath::SmoothStep(.96, 2., FMath::Abs(Gap.Y) / Size.Y));
				Stagger = FMath::Max(Stagger, Share * Size.X * .385);
			}
		}
		const double Outward = FMath::Clamp((Anchor.X - Surface.X * .5) / 94., -1., 1.) * Stagger;
		TArray<FVector2D, TInlineAllocator<32>> Nearby;
		for (int32 J = 0; J < Markers.Num(); ++J)
		{
			if (J == I || !Markers[J].Face.IsSet()) continue;
			const FVector2D Gap = Markers[J].Face.GetValue() - Anchor;
			if (FMath::Abs(Gap.X) < Size.X * 1.35 && FMath::Abs(Gap.Y) < Size.Y + Size.X * .2)
				Nearby.Add(Markers[J].Face.GetValue());
		}
		const auto& Old = Markers[I].PreviousX;
		const double Previous = Old ? Old.GetValue() - Anchor.X : Outward;
		const double Bias = EGGauges::ClearHeads(Anchor, Size, Outward, Nearby, Previous, Surface.X);
		FVector2D Point = Anchor - Size * FVector2D(.5, 1.) + FVector2D(Bias, 0.);
		Point.X = FMath::Clamp(Point.X, 0., FMath::Max(0., Surface.X - Size.X));
		// A crowded formation may project several health bars onto the same pixels.
		// Move the later gauge, never the unit or its hit target.
		const FVector2D Offset(0., Gauges[I].State.IsEmpty() ? Size.Y * .45 : 0.);
		FBox2D Target(Point + Offset, Point + Size);
		for (int32 Step = 0; Step < 3; ++Step)
		{
			const auto* Other = Placed.FindByPredicate([&](const FBox2D& Item) { return Item.Intersect(Target); });
			if (!Other || Other->Min.Y < Size.Y)
			{
				break;
			}
			// Adjacent rows can graze the wider badge by just a few pixels.
			// A short lateral nudge keeps both meters above the correct heads.
			const double Adjacent = Point.X < Other->Min.X ? Other->Min.X - Size.X - 2. : Other->Max.X + 2.;
			if (Adjacent >= 0. && Adjacent + Size.X <= Surface.X && FMath::Abs(Adjacent - Point.X) <= Size.X * .20)
			{
				const FVector2D Side(Adjacent, Point.Y);
				const FBox2D Candidate(Side + Offset, Side + Size);
				if (!Placed.ContainsByPredicate([&](const FBox2D& Item){ return Item.Intersect(Candidate); }))
				{
					Point = Side;
					break;
				}
			}
			Point.Y = Other->Min.Y - Size.Y - 1.;
			Target = FBox2D(Point + Offset, Point + Size);
		}
		Point.Y = FMath::Max(Clearance(HeaderBounds, Point.X, Size.X) - Offset.Y, Point.Y);
		TArray<FBox2D, TInlineAllocator<8>> Held;
		for (const auto& Number : NumberOffsets)
		{
			const auto& Seat = Number.Value;
			if (Seat.Held.bIsValid && Seat.Subject != Gauges[I].Id)
				Held.Add(Seat.Held);
		}
		if (!Held.IsEmpty())
		{
			const FBox2D Current(Point + Offset, Point + Size);
			const double Shift = EGGauges::ClearHeld(Current, Anchor.X, Surface.X, Held, Placed, Nearby);
			if (Shift != 0. && Clearance(HeaderBounds, Point.X + Shift, Size.X) <= Current.Min.Y)
				Point.X += Shift;
		}
		Placed.Emplace(Point + Offset, Point + Size);
		if (Size.X > 0. && Size.Y > 0.)
		{
			MeterBounds.Add(Gauges[I].Id, Placed.Last());
		}
		Gauge->SetRenderTranslation(Point);
	}
}
