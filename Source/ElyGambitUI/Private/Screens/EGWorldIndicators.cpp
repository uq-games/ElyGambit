#include "Screens/EGWorldIndicators.h"

#include "CommonTextBlock.h"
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

	double Clearance(const UWidget& Header, const UWidget& Surface, double Left, double Width)
	{
		const auto& Space = Surface.GetCachedGeometry();
		const auto& Cap = Header.GetCachedGeometry();
		const auto Min = Space.AbsoluteToLocal(Cap.LocalToAbsolute(FVector2D::ZeroVector));
		const auto Max = Space.AbsoluteToLocal(Cap.LocalToAbsolute(Cap.GetLocalSize()));
		return Left + Width > Min.X && Left < Max.X ? Max.Y : 0.;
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
			Caption->SetVisibility(ESlateVisibility::Collapsed);
		}
		Caption = Label;
		LastNumber = INDEX_NONE;
		Label->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	if (Label != Evade && Data.Number != LastNumber)
	{
		LastNumber = Data.Number;
		const auto Value = EGView::Number(Data.Number);
		if (Label == Heal)
		{
			Label->SetText(FText::Format(NSLOCTEXT("EGNumber", "Heal", "+{0}"), Value));
		}
		else if (Label == Absorb)
		{
			Label->SetText(FText::Format(NSLOCTEXT("EGNumber", "Absorb", "吸收 {0}"), Value));
		}
		else
		{
			Label->SetText(Value);
		}
	}
	SetRenderOpacity(FMath::Clamp((1.f - Data.Progress) * 3.f, 0.f, 1.f));
}

void UEGBoardHUD::SetMeters(const TArray<FEGUnitGauge>& Gauges)
{
	if (!Vitals || !MatchEntries<UEGUnitVitals>(*Vitals, Gauges.Num()))
	{
		return;
	}
	TArray<FBox2D, TInlineAllocator<32>> Placed;
	const FVector2D Surface = Vitals->GetCachedGeometry().GetLocalSize();
	for (int32 I = 0; I < Gauges.Num(); ++I)
	{
		auto* Gauge = CastChecked<UEGUnitVitals>(Vitals->GetAllEntries()[I]);
		FVector2D Anchor;
		if (!ProjectAnchor(GetOwningPlayer(), *Vitals, Gauges[I].Anchor, Anchor))
		{
			Gauge->SetVisibility(ESlateVisibility::Hidden);
			continue;
		}
		Gauge->SetVisibility(ESlateVisibility::HitTestInvisible);
		Gauge->SetGauge(Gauges[I]);
		const auto Size = Gauge->GetDesiredSize();
		FVector2D Point = Anchor - Size * FVector2D(.5, 1.);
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
			Point.Y = Other->Min.Y - Size.Y - 1.;
			Target = FBox2D(Point + Offset, Point + Size);
		}
		Point.Y = FMath::Max(Clearance(*Phase, *Vitals, Point.X, Size.X) - Offset.Y, Point.Y);
		Placed.Emplace(Point + Offset, Point + Size);
		Gauge->SetRenderTranslation(Point);
	}
}

void UEGBoardHUD::SetHits(const TArray<FEGFloatingValue>& Values)
{
	if (!FloatingNumbers || !MatchEntries<UEGDamageNumber>(*FloatingNumbers, Values.Num()))
	{
		return;
	}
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
		Number->SetVisibility(ESlateVisibility::HitTestInvisible);
		Number->SetValue(Value);
		const double Rise = FMath::InterpEaseOut(0., 1., double(Value.Progress), 2.);
		const double Side = Value.Lane == 0 ? 0. : Value.Lane == 1 ? -1. : 1.;
		const auto Size = Number->GetDesiredSize();
		FVector2D Point = Anchor - Size * FVector2D(.5 - Side * (.21 + .13 * Rise), 1.36 + 1.63 * Rise);
		const double Cap = Clearance(*Phase, *FloatingNumbers, Point.X, Size.X);
		if (Anchor.Y - Cap < Size.Y * 3.)
		{
			// At the top edge use the free side of the target instead of crossing the clock.
			const double Horizontal =
				Side != 0. ? Side : (Anchor.X < FloatingNumbers->GetCachedGeometry().GetLocalSize().X * .5 ? -1. : 1.);
			Point.X = Anchor.X + Size.X * (Horizontal * (.52 + .34 * Rise) - .5);
			Point.Y = FMath::Max(Cap, Anchor.Y - Size.Y * (.13 + .69 * Rise));
		}
		Number->SetRenderTranslation(Point);
	}
}
