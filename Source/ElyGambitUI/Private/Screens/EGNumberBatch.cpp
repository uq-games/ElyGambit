#include "Screens/EGBoardScreens.h"

#include "Components/CanvasPanel.h"
#include "GameFramework/PlayerController.h"
#include "Screens/EGIndicatorGeometry.h"
#include "Screens/EGNumberFlight.h"

using EGNumbers::FFlight;

// Stack-only state for one MVVM notification. Seats belong to the HUD
// and survive entry recycling. Widgets are owned by the dynamic entry box.
struct UEGBoardHUD::FNumberBatch
{
	struct FLaunch
	{
		int32 Index;
		FVector2D Origin;
		bool bReserved;
	};

	UEGBoardHUD& HUD;
	TConstArrayView<FEGFloatingValue> Values;
	UDynamicEntryBox& Surface;
	const FVector2D Bounds;
	TArray<FLaunch, TInlineAllocator<16>> Launches;
	TArray<FFlight, TInlineAllocator<16>> Placed;
	bool bPlanning = false;
	bool bReservedBars = false;

	FNumberBatch(UEGBoardHUD& Owner, TConstArrayView<FEGFloatingValue> Hits)
		: HUD(Owner), Values(Hits), Surface(*Owner.FloatingNumbers), Bounds(Surface.GetCachedGeometry().GetLocalSize())
	{
	}

	UEGDamageNumber& Entry(int32 Index) const { return *CastChecked<UEGDamageNumber>(Surface.GetAllEntries()[Index]); }

	void Collect()
	{
		if (!HUD.NumberSurface.Equals(Bounds))
		{
			HUD.NumberOffsets.Reset();
			HUD.NumberSurface = Bounds;
		}
		for (auto It = HUD.NumberOffsets.CreateIterator(); It; ++It)
		{
			It.Value().Held = FBox2D(ForceInit);
			if (!Values.ContainsByPredicate([Key = It.Key()](const auto& Item) { return Item.Seed == Key; }))
			{
				It.RemoveCurrent();
			}
		}
		const EGViewportProjection::FBatch View(HUD.GetOwningPlayer());
		for (int32 I = 0; I < Values.Num(); ++I)
		{
			const auto& Value = Values[I];
			FVector2D Origin;
			if (!EGIndicators::ProjectAnchor(View, Surface, Value.Anchor, Origin))
			{
				Entry(I).SetVisibility(ESlateVisibility::Hidden);
				continue;
			}
			// Freeze at the actual staggered bar. If a lethal hit removed the
			// bar, use the last confirmed head position instead.
			const auto* Seat = HUD.NumberOffsets.Find(Value.Seed);
			if (Seat)
			{
				Origin = Seat->Origin;
			}
			else
			{
				bPlanning = true;
				const auto Panel = HUD.MeterBoundsIn(Value.Subject, Surface);
				if (Panel.bIsValid)
				{
					Origin = FVector2D(Panel.GetCenter().X, Panel.Max.Y);
				}
			}
			Launches.Add({I, Origin, Seat != nullptr});
		}
	}

	void ReserveBars()
	{
		bReservedBars = true;
		if (!HUD.Vitals)
		{
			return;
		}
		Placed.Reserve(Launches.Num() + HUD.MeterBounds.Num() + 5);
		for (const auto& Pair : HUD.MeterBounds)
		{
			Placed.Emplace(EGIndicators::ConvertRect(Pair.Value, *HUD.Vitals, Surface));
		}
		// Respect the Slate layout at its current DPI, without changing hit tests.
		auto Protect = [&](const UWidget* Widget)
		{
			if (!Widget || !Widget->IsVisible())
			{
				return;
			}
			const FBox2D Rect = EGIndicators::WidgetBounds(*Widget, Surface);
			if (Rect.GetArea() > 0.)
			{
				Placed.Emplace_GetRef(Rect).bMeter = false;
			}
		};
		Protect(HUD.Boss);
		Protect(HUD.PauseGame);
		Protect(HUD.OpenStats);
		Protect(HUD.QuickVolume);
		Protect(HUD.SignetIcons);
	}

	bool PairShield(int32 Index, const FBox2D& Panel, FFlight& Flight, FNumberSeat& Seat)
	{
		const auto& Value = Values[Index];
		const bool bLoss = Value.Kind == EEGFeedbackKind::Strike || Value.Kind == EEGFeedbackKind::Received ||
						   Value.Kind == EEGFeedbackKind::Skill;
		if (!bLoss || !Panel.bIsValid || !Values.IsValidIndex(Index + 1))
		{
			return false;
		}
		const auto& Guard = Values[Index + 1];
		if (Guard.Kind != EEGFeedbackKind::Shield || Value.Subject != Guard.Subject || Guard.Birth != Value.Birth ||
			HUD.NumberOffsets.Contains(Guard.Seed))
		{
			return false;
		}

		UEGDamageNumber& Text = Entry(Index + 1);
		Text.SetValue(Guard);
		FNumberSeat Partner;
		Partner.Origin = Seat.Origin;
		Partner.Reservation = Text.PlanningInk(Guard);
		const FFlight Absorbed(Guard, Partner.Origin, Partner.Reservation);
		if (!Flight.PlanBreak(Absorbed, Placed, Bounds, Panel, Seat.Shift, Partner.Shift, Seat.Fit))
		{
			return false;
		}
		Partner.Fit = Seat.Fit;
		Partner.Ceiling = Flight.Ceiling;
		HUD.NumberOffsets.Add(Guard.Seed, Partner);
		return true;
	}

	FNumberSeat& Allocate(const FLaunch& Launch, FVector2D Ink, FFlight& Flight)
	{
		if (!bReservedBars)
		{
			ReserveBars();
		}
		const auto& Value = Values[Launch.Index];
		const FBox2D Panel = HUD.MeterBoundsIn(Value.Subject, Surface);
		FNumberSeat Seat;
		Seat.Origin = Launch.Origin;
		Seat.Reservation = Ink;
		if (!PairShield(Launch.Index, Panel, Flight, Seat))
		{
			const float Group = EGNumbers::GroupScale(Value, Values);
			Flight.FitInk(Group);
			Seat.Shift = Flight.Plan(Placed, Bounds, Value, Panel, Seat.Fit);
			Seat.Fit *= Group;
		}
		Seat.Ceiling = Flight.Ceiling;
#if WITH_DEV_AUTOMATION_TESTS
		if (GIsAutomationTesting)
		{
			UE_LOG(LogTemp, Log,
				   TEXT("EG ink tick=%llu seed=%d value=%d kind=%d heavy=%d crit=%d boss=%d ")
					   TEXT("anchor=%.2f,%.2f panel=%.2f,%.2f shift=%.2f,%.2f fit=%.3f top=%.2f half=%.2f,%.2f"),
				   GFrameCounter, Value.Seed, Value.Number, int32(Value.Kind), int32(Value.bHeavy),
				   int32(Value.bCritical), int32(Value.bConcentrated), Seat.Origin.X, Seat.Origin.Y,
				   Panel.bIsValid ? Panel.GetCenter().X : -1., Panel.bIsValid ? Panel.Min.Y : -1., Seat.Shift.X,
				   Seat.Shift.Y, Seat.Fit, Seat.Ceiling, Flight.Half[Flight.Peak].X, Flight.PeakHeight);
		}
#endif
		return HUD.NumberOffsets.Add(Value.Seed, Seat);
	}

	FVector2D Locate(const FLaunch& Launch, const UEGDamageNumber& Number, FNumberSeat*& Seat)
	{
		const auto& Value = Values[Launch.Index];
		const double Edge = EGNumbers::TopEdge(Bounds);
		if (!bPlanning)
		{
			check(Seat);
			return EGNumbers::CurrentCenter(Value, Launch.Origin, Seat->Shift, Seat->Ceiling, Edge, Seat->Reservation.Y,
											Seat->Fit);
		}

		const FVector2D Measured = Number.PlanningInk(Value);
		const auto Ink = Seat ? EGNumbers::HeldInk(Seat->Reservation, Measured) : Measured;
		FFlight Flight(Value, Launch.Origin, Ink);
		if (Seat)
		{
			Flight.Ceiling = Seat->Ceiling;
			Flight.FitInk(Seat->Fit);
		}
		else
		{
			Seat = &Allocate(Launch, Ink, Flight);
		}
		Flight.Offset(Seat->Shift, Edge);
		if (Value.Progress < FFlight::Release)
		{
			Placed.Add(Flight);
		}
		return Flight.Center[0];
	}

	void Draw(const FLaunch& Launch)
	{
		const auto& Value = Values[Launch.Index];
		UEGDamageNumber& Number = Entry(Launch.Index);
		Number.SetVisibility(ESlateVisibility::HitTestInvisible);
		Number.SetValue(Value);
		FNumberSeat* Seat = HUD.NumberOffsets.Find(Value.Seed);
		FVector2D Center = Locate(Launch, Number, Seat);
#if WITH_DEV_AUTOMATION_TESTS
		Number.LaunchPoint = Seat->Origin;
#endif
		const float Scale =
			UEGDamageNumber::PopScale(Value) * Seat->Fit * EGNumbers::WidthFit(Seat->Reservation.X, Number.HalfInk().X);
		Number.SetRenderScale(FVector2D(Scale));
		const FVector2D Half = Number.HalfInk() * Scale;
		const double X = FMath::Min(Bounds.X * .5, Half.X);
		const double Y = FMath::Min(Bounds.Y * .5, Half.Y);
		Center.X = FMath::Clamp(Center.X, X, Bounds.X - X);
		Center.Y = FMath::Clamp(Center.Y, Y, Bounds.Y - Y);
		if (HUD.Vitals && Value.Progress >= .26f && Value.Progress < .88f)
		{
			Seat->Subject = Value.Subject;
			Seat->Held = EGIndicators::ConvertRect(FBox2D(Center - Half, Center + Half), Surface, *HUD.Vitals);
		}
		Number.SetRenderTranslation(Center - Number.GetDesiredSize() * .5);
	}

	void Update()
	{
		Collect();
		if (bPlanning)
		{
			// Existing paths first, then the far row. Simultaneous hits must
			// not depend on the order in which the ASC visited its targets.
			Launches.Sort(
				[](const FLaunch& A, const FLaunch& B)
				{
					if (A.bReserved != B.bReserved)
					{
						return A.bReserved;
					}
					if (A.Origin.Y != B.Origin.Y)
					{
						return A.Origin.Y < B.Origin.Y;
					}
					return A.Index < B.Index;
				});
		}
		for (const auto& Launch : Launches)
		{
			Draw(Launch);
		}
	}
};

void UEGBoardHUD::SetHits(const TArray<FEGFloatingValue>& Values)
{
	if (!FloatingNumbers || !EGIndicators::MatchEntries<UEGDamageNumber>(*FloatingNumbers, Values.Num()))
	{
		return;
	}
	if (Values.IsEmpty())
	{
		NumberOffsets.Reset();
		return;
	}
	FNumberBatch(*this, Values).Update();
}
