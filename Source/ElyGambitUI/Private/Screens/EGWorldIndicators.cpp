#include "Screens/EGWorldIndicators.h"

#include "Screens/EGNumberFlight.h"
#include "Screens/EGGaugeClearance.h"
#include "CommonTextBlock.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/SlateRenderer.h"
#include "Components/DynamicEntryBox.h"
#include "Components/CanvasPanel.h"
#include "Components/Image.h"
#include "Components/ProgressBar.h"
#include "EGViewportProjection.h"
#include "GameFramework/PlayerController.h"
#include "Screens/EGBoardScreens.h"
#include "ViewModels/EGViewText.h"

namespace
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

	FBox2D WidgetBounds(const UWidget& Widget, const UWidget& Surface)
	{
		const auto& Space = Surface.GetCachedGeometry();
		const auto& Panel = Widget.GetCachedGeometry();
		return FBox2D(Space.AbsoluteToLocal(Panel.LocalToAbsolute(FVector2D::ZeroVector)),
					  Space.AbsoluteToLocal(Panel.LocalToAbsolute(Panel.GetLocalSize())));
	}

	double Clearance(const UWidget& Header, const UWidget& Surface, double Left, double Width)
	{
		const auto Rect = WidgetBounds(Header, Surface);
		return Left + Width > Rect.Min.X && Left < Rect.Max.X ? Rect.Max.Y : 0.;
	}

	bool ProjectAnchor(APlayerController* Player, const UDynamicEntryBox& Surface, FVector WorldPoint, FVector2D& Local)
	{
		const FGeometry& Geometry = Surface.GetCachedGeometry();
		const FVector2D Bounds = Geometry.GetLocalSize();
		FVector2D Position;
		if (Bounds.X <= 0. || Bounds.Y <= 0. || !EGViewportProjection::TryProject(Player, WorldPoint, Position))
		{
			return false;
		}
		Local = Geometry.AbsoluteToLocal(Position);
		return Local.X >= 0 && Local.Y >= 0 && Local.X <= Bounds.X && Local.Y <= Bounds.Y;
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

float UEGDamageNumber::PopScale(const FEGFloatingValue& Data)
{
	const float T = Data.Progress;
	const bool bGold = Data.bHeavy || Data.bCritical;
	const bool bSkill = Data.Kind == EEGFeedbackKind::Skill;
	const float Peak = bGold ? 1.60f : bSkill ? 1.46f : 1.32f;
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

void UEGBoardHUD::SetMeters(const TArray<FEGUnitGauge>& Gauges)
{
	const auto Earlier = MoveTemp(MeterBounds);
	if (!Vitals || !MatchEntries<UEGUnitVitals>(*Vitals, Gauges.Num()))
	{
		return;
	}
	TArray<FBox2D, TInlineAllocator<32>> Placed;
	const FVector2D Surface = Vitals->GetCachedGeometry().GetLocalSize();
	// Project once, then use the same points for both the position and the
	// adjacent-column test, independent of the order the units were spawned.
	TArray<TOptional<FVector2D>, TInlineAllocator<32>> Heads;
	Heads.SetNum(Gauges.Num());
	TArray<TOptional<FVector2D>, TInlineAllocator<32>> Faces;
	Faces.SetNum(Gauges.Num());
	for (int32 I = 0; I < Gauges.Num(); ++I)
	{
		FVector2D Head, Crown;
		if (!ProjectAnchor(GetOwningPlayer(), *Vitals, Gauges[I].Anchor, Head)) continue;
		if (Gauges[I].Top && ProjectAnchor(GetOwningPlayer(), *Vitals, Gauges[I].Top.GetValue(), Crown))
		{
			Head.Y = FMath::Min(Head.Y, Crown.Y);
		}
		Heads[I] = Head;
		FVector2D Face;
		if (Gauges[I].Face && ProjectAnchor(GetOwningPlayer(), *Vitals, Gauges[I].Face.GetValue(), Face))
		{
			Faces[I] = Face;
		}
	}
	for (int32 I = 0; I < Gauges.Num(); ++I)
	{
		auto* Gauge = CastChecked<UEGUnitVitals>(Vitals->GetAllEntries()[I]);
		if (!Heads[I])
		{
			Gauge->SetVisibility(ESlateVisibility::Hidden);
			continue;
		}
		const FVector2D Anchor = Heads[I].GetValue();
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
				if (Gauges[J].bAlly || !Heads[J].IsSet()) continue;
				const FVector2D Gap = Anchor - Heads[J].GetValue();
				const double Share = (1. - FMath::SmoothStep(.08, .60, FMath::Abs(Gap.X) / Size.X)) *
									 (1. - FMath::SmoothStep(.96, 2., FMath::Abs(Gap.Y) / Size.Y));
				Stagger = FMath::Max(Stagger, Share * Size.X * .385);
			}
		}
		const double Outward = FMath::Clamp((Anchor.X - Surface.X * .5) / 94., -1., 1.) * Stagger;
		TArray<FVector2D, TInlineAllocator<32>> Nearby;
		for (int32 J = 0; J < Faces.Num(); ++J)
		{
			if (J == I || !Faces[J].IsSet()) continue;
			const FVector2D Gap = Faces[J].GetValue() - Anchor;
			if (FMath::Abs(Gap.X) < Size.X * 1.35 && FMath::Abs(Gap.Y) < Size.Y + Size.X * .2)
				Nearby.Add(Faces[J].GetValue());
		}
		const auto* Old = Earlier.Find(Gauges[I].Id);
		const double Previous = Old ? Old->GetCenter().X - Anchor.X : Outward;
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
		Point.Y = FMath::Max(Clearance(*Phase, *Vitals, Point.X, Size.X) - Offset.Y, Point.Y);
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
			if (Shift != 0. && Clearance(*Phase, *Vitals, Point.X + Shift, Size.X) <= Current.Min.Y)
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

void UEGBoardHUD::SetHits(const TArray<FEGFloatingValue>& Values)
{
	if (!FloatingNumbers || !MatchEntries<UEGDamageNumber>(*FloatingNumbers, Values.Num()))
	{
		return;
	}
	if (Values.IsEmpty())
	{
		NumberOffsets.Reset();
		return;
	}
	const FVector2D Bounds = FloatingNumbers->GetCachedGeometry().GetLocalSize();
	if (!NumberSurface.Equals(Bounds))
	{
		NumberOffsets.Reset();
		NumberSurface = Bounds;
	}
	const auto ToNumbers = [this](const FBox2D& Meter)
	{
		const auto& Source = Vitals->GetCachedGeometry();
		const auto& Target = FloatingNumbers->GetCachedGeometry();
		return FBox2D(Target.AbsoluteToLocal(Source.LocalToAbsolute(Meter.Min)),
					  Target.AbsoluteToLocal(Source.LocalToAbsolute(Meter.Max)));
	};
	TArray<EGNumbers::FFlight, TInlineAllocator<16>> Placed;
	for (auto It = NumberOffsets.CreateIterator(); It; ++It)
	{
		It.Value().Held = FBox2D(ForceInit);
		if (!Values.ContainsByPredicate([Key = It.Key()](const auto& Item) { return Item.Seed == Key; }))
			It.RemoveCurrent();
	}
	struct FLaunch
	{
		int32 Index;
		FVector2D Anchor;
		bool bReserved;
	};
	TArray<FLaunch, TInlineAllocator<16>> Launches;
	for (int32 I = 0; I < Values.Num(); ++I)
	{
		const auto& Value = Values[I];
		auto* Number = CastChecked<UEGDamageNumber>(FloatingNumbers->GetAllEntries()[I]);
		FVector2D Anchor;
		if (!ProjectAnchor(GetOwningPlayer(), *FloatingNumbers, Value.Anchor, Anchor))
		{
			Number->SetVisibility(ESlateVisibility::Hidden);
			continue;
		}
		// Freeze the origin at the real, staggered bar, not a nominal board cell.
		// With a lethal hit the gauge may already be gone; use the last confirmed head position.
		const auto* Seat = NumberOffsets.Find(Value.Seed);
		if (Seat)
		{
			Anchor = Seat->Origin;
		}
		else if (const auto* Live = MeterBounds.Find(Value.Subject); Live && Vitals)
		{
			const auto Panel = ToNumbers(*Live);
			Anchor = FVector2D(Panel.GetCenter().X, Panel.Max.Y);
		}
		Launches.Add({I, Anchor, Seat != nullptr});
	}
	// Simultaneous area hits must not depend on the order in which the ASC visited units.
	// Keep existing reservations first, then allocate the far row before the flanks.
	Launches.Sort([](const FLaunch& A, const FLaunch& B)
	{
		if (A.bReserved != B.bReserved) return A.bReserved;
		if (A.Anchor.Y != B.Anchor.Y) return A.Anchor.Y < B.Anchor.Y;
		return A.Index < B.Index;
	});
	bool bReservedBars = false;
	for (const auto& Launch : Launches)
	{
		const auto& Value = Values[Launch.Index];
		const auto& Anchor = Launch.Anchor;
		auto* Number = CastChecked<UEGDamageNumber>(FloatingNumbers->GetAllEntries()[Launch.Index]);
		Number->SetVisibility(ESlateVisibility::HitTestInvisible);
		Number->SetValue(Value);
		const FVector2D Size = Number->GetDesiredSize();
		auto* Spread = NumberOffsets.Find(Value.Seed);
		const FVector2D Measured = Number->PlanningInk(Value);
		const auto Reserved = Spread ? EGNumbers::HeldInk(Spread->Reservation, Measured) : Measured;
		EGNumbers::FFlight Flight(Value, Anchor, Reserved);
		if (!Spread)
		{
			// Reserve every visible bar once per batch. Older flights keep their
			// assigned positions, including when the unit or the bar stack moves.
			if (!bReservedBars && Vitals)
			{
				bReservedBars = true;
				Placed.Reserve(Launches.Num() + MeterBounds.Num() + 5);
				for (const auto& Pair : MeterBounds) Placed.Emplace(ToNumbers(Pair.Value));
				// Respect the actual Slate layout, including DPI scaling. Keep
				// the uppermost draw order and preserve all input hit tests.
				auto Protect = [&](const UWidget* Widget)
				{
					if (!Widget || !Widget->IsVisible()) return;
					const FBox2D Rect = WidgetBounds(*Widget, *FloatingNumbers);
					if (Rect.GetArea() > 0.) Placed.Emplace_GetRef(Rect).bMeter = false;
				};
				Protect(Boss);
				Protect(PauseGame);
				Protect(OpenStats);
				Protect(QuickVolume);
				Protect(SignetIcons);
			}
			const auto* Meter = Vitals ? MeterBounds.Find(Value.Subject) : nullptr;
			FNumberSeat Seat;
			Seat.Origin = Anchor;
			Seat.Reservation = Reserved;
			const FBox2D Panel = Meter ? ToNumbers(*Meter) : FBox2D(ForceInit);
			const int32 OtherIndex = Launch.Index + 1;
			const bool bLoss = Value.Kind == EEGFeedbackKind::Strike || Value.Kind == EEGFeedbackKind::Received ||
							   Value.Kind == EEGFeedbackKind::Skill;
			bool bPaired = false;
			if (bLoss && Panel.bIsValid && Values.IsValidIndex(OtherIndex))
			{
				const auto& Guard = Values[OtherIndex];
				if (Guard.Kind == EEGFeedbackKind::Shield && Value.Subject == Guard.Subject &&
					Guard.Birth == Value.Birth && !NumberOffsets.Contains(Guard.Seed))
				{
					auto* Text = CastChecked<UEGDamageNumber>(FloatingNumbers->GetAllEntries()[OtherIndex]);
					Text->SetValue(Guard);
					EGNumbers::FFlight Absorbed(Guard, Anchor, Text->PlanningInk(Guard));
					FNumberSeat Partner;
					bPaired = Flight.PlanBreak(Absorbed, Placed, Bounds, Panel, Seat.Shift, Partner.Shift, Seat.Fit);
					if (bPaired)
					{
						Partner.Origin = Anchor;
						Partner.Reservation = Text->PlanningInk(Guard);
						Partner.Fit = Seat.Fit;
						Partner.Ceiling = Flight.Ceiling;
						NumberOffsets.Add(Guard.Seed, Partner);
					}
				}
			}
			if (!bPaired)
			{
				const float Group = EGNumbers::GroupScale(Value, Values);
				Flight.FitInk(Group);
				Seat.Shift = Flight.Plan(Placed, Bounds, Value, Panel, Seat.Fit);
				Seat.Fit *= Group;
			}
			Seat.Ceiling = Flight.Ceiling;
			Spread = &NumberOffsets.Add(Value.Seed, Seat);
#if WITH_DEV_AUTOMATION_TESTS
			if (GIsAutomationTesting)
			{
				UE_LOG(LogTemp, Log, TEXT("EG ink tick=%llu seed=%d value=%d kind=%d heavy=%d crit=%d boss=%d ")
					TEXT("anchor=%.2f,%.2f panel=%.2f,%.2f shift=%.2f,%.2f fit=%.3f top=%.2f half=%.2f,%.2f"),
					GFrameCounter, Value.Seed, Value.Number, int32(Value.Kind), int32(Value.bHeavy),
					int32(Value.bCritical), int32(Value.bConcentrated), Anchor.X, Anchor.Y,
					Panel.bIsValid ? Panel.GetCenter().X : -1., Panel.bIsValid ? Panel.Min.Y : -1.,
					Seat.Shift.X, Seat.Shift.Y, Seat.Fit, Seat.Ceiling, Flight.Half[Flight.Peak].X, Flight.PeakHeight);
			}
#endif
		}
		else
		{
			Flight.Ceiling = Spread->Ceiling;
			Flight.FitInk(Spread->Fit);
		}
#if WITH_DEV_AUTOMATION_TESTS
		Number->LaunchPoint = Spread->Origin;
#endif
		const float Scale = UEGDamageNumber::PopScale(Value) * Spread->Fit *
							EGNumbers::WidthFit(Spread->Reservation.X, Number->HalfInk().X);
		Number->SetRenderScale(FVector2D(Scale));
		Flight.Offset(Spread->Shift, Bounds.Y * .051);
		FVector2D Center = Flight.Center[0];
		const FVector2D Half = Number->HalfInk() * Scale;
		const double X = FMath::Min(Bounds.X * .5, Half.X);
		const double Y = FMath::Min(Bounds.Y * .5, Half.Y);
		Center.X = FMath::Clamp(Center.X, X, Bounds.X - X);
		Center.Y = FMath::Clamp(Center.Y, Y, Bounds.Y - Y);
		if (Value.Progress < EGNumbers::FFlight::Release) Placed.Add(Flight);
		if (Vitals && Value.Progress >= .26f && Value.Progress < .88f)
		{
			const auto& Source = FloatingNumbers->GetCachedGeometry();
			const auto& Target = Vitals->GetCachedGeometry();
			Spread->Subject = Value.Subject;
			Spread->Held = FBox2D(Target.AbsoluteToLocal(Source.LocalToAbsolute(Center - Half)),
								  Target.AbsoluteToLocal(Source.LocalToAbsolute(Center + Half)));
		}
		const FVector2D Point = Center - Size * .5;
		Number->SetRenderTranslation(Point);
	}
}
