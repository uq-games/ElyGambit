#if WITH_DEV_AUTOMATION_TESTS

#include "Screens/EGNumberFlight.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGNumberFlights, "ElyGambit.Contract.UI.CriticalColumn",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGNumberFlights::RunTest(const FString&)
{
	using EGNumbers::FFlight;
	const FVector2D View(1920., 1080.);
	const double Edge = View.Y * .051;
	for (double X : {660., 1260.})
	{
		FEGFloatingValue First;
		First.Progress = .23f;
		First.Number = 124;
		First.Seed = 2;
		TArray<FFlight> Airborne;
		Airborne.Emplace(First, FVector2D(X, 201.), FVector2D(41., 26.));
		Airborne[0].Offset(FVector2D::ZeroVector, Edge);
		for (int32 Side : {-1, 1})
		{
			FEGFloatingValue Hit;
			Hit.bCritical = true;
			Hit.Number = Side < 0 ? 330 : 340;
			Hit.Seed = Side < 0 ? 4 : 5;
			Hit.Lane = Side < 0 ? 1 : 2;
			FFlight Flight(Hit, FVector2D(X + Side * 45., 214.), FVector2D(75., 33.));
			const FVector2D Shift = Flight.Choose(Airborne, View, Hit);
			TestTrue(TEXT("Stable launch"), Shift.Equals(Flight.Choose(Airborne, View, Hit)));
			Flight.Offset(Shift, Edge);
			for (int32 I = 0; I < FFlight::Count; ++I)
			{
				TestTrue(TEXT("Below the header"), Flight.Center[I].Y - Flight.Half[I].Y >= Edge);
				for (const auto& Other : Airborne)
				{
					const FVector2D Gap = (Flight.Center[I] - Other.Center[I]).GetAbs();
					const FVector2D Radius = Flight.Half[I] + Other.Half[I];
					TestTrue(TEXT("Neighbouring heavy numbers keep their outlines apart"),
							 Gap.X >= Radius.X || Gap.Y >= Radius.Y);
				}
			}
			Airborne.Add(Flight);
		}
	}
	// The three targets need both flanks. The earlier small impact occupies the left lane.
	FEGFloatingValue Existing;
	Existing.Progress = .29f;
	Existing.Seed = 4;
	Existing.Number = 124;
	TArray<FFlight> Group;
	Group.Emplace(Existing, FVector2D(820., 289.), FVector2D(47., 31.));
	Group[0].Offset(FVector2D(-112., 0.), Edge);
	for (int32 Column : {0, -1, 1})
	{
		FEGFloatingValue Heavy;
		Heavy.bHeavy = true;
		Heavy.Number = Column == 0 ? 340 : 330;
		Heavy.Lane = Column < 0 ? 1 : Column > 0 ? 2 : 0;
		Heavy.Seed = Column + 3;
		FFlight Next(Heavy, FVector2D(960. + 139. * Column, Column ? 292. : 185.), FVector2D(91., 40.));
		const FVector2D Delta = Next.Choose(Group, View, Heavy);
		Next.Offset(Delta, Edge);
		for (int32 K = 0; K < FFlight::Count; ++K)
		{
			for (const auto& Other : Group)
			{
				if (Other.Half[K].X == 0.) continue;
				const auto Distance = (Next.Center[K] - Other.Center[K]).GetAbs();
				const auto Total = Next.Half[K] + Other.Half[K];
				TestTrue(TEXT("Weighted attack clears the previous three-digit hit"),
						 Distance.X >= Total.X || Distance.Y >= Total.Y);
			}
		}
		Group.Add(Next);
	}
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGNumberMeterClearance, "ElyGambit.Contract.UI.NumberMeterClearance",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGNumberMeterClearance::RunTest(const FString&)
{
	using EGNumbers::FFlight;
	const FVector2D View(1920., 1080.);
	const double Edge = View.Y * .051;
	for (double Y : {202., 440., 645.})
	{
		for (double Stack : {0., 29.})
		{
			FEGFloatingValue Hit;
			Hit.Seed = 17;
			Hit.bHeavy = true;
			Hit.bCritical = true;
			Hit.Number = Y < 250. ? 340 : 42;
			const FVector2D Head(960., Y);
			const FVector2D Ink(Y < 250. ? 91. : 75., 43.);
			TArray<FFlight> Reservations;
			const FBox2D Gauge(Head - FVector2D(48., 22. + Stack), Head + FVector2D(48., -Stack));
			Reservations.Emplace(Gauge);
			FFlight Shot(Hit, Head, Ink);
			const auto Shift = Shot.Choose(Reservations, View, Hit);
			Shot.Offset(Shift, Edge);
			TestTrue(TEXT("Prominent label uses a single launch lane"), Shift.Size() < 250.);
			for (int32 I = 0; I < FFlight::Count; ++I)
			{
				const auto Gap = (Shot.Center[I] - Gauge.GetCenter()).GetAbs();
				const auto Total = Shot.Half[I] + Gauge.GetExtent();
				TestTrue(TEXT("Protected unit meter during overshoot and arc"), Gap.Y >= Total.Y || Gap.X >= Total.X);
				TestTrue(TEXT("Far-row label clears the phase strip"), Shot.Center[I].Y - Shot.Half[I].Y >= Edge);
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGNumberSharedMeters, "ElyGambit.Contract.UI.NumberSharedMeters",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGNumberSharedMeters::RunTest(const FString&)
{
	using EGNumbers::FFlight;
	const FVector2D View(1920., 1080.);
	const double Edge = View.Y * .051;
	const FVector2D Head[] = {{960.,201.}, {825.,290.}, {1095.,290.}, {1232.,258.}};
	const FVector2D Ink(91., 44.);
	for (bool bPrevious : {false, true})
	{
		TArray<FFlight> Blocked;
		for (const FVector2D& Point : Head)
		{
			Blocked.Emplace(FBox2D(Point - FVector2D(44., 23.), Point + FVector2D(44., 0.)));
		}
		if (bPrevious)
		{
			FEGFloatingValue Skill;
			Skill.Progress = .31f;
			Skill.Kind = EEGFeedbackKind::Skill;
			Skill.Number = 124;
			Skill.Seed = 4;
			Blocked.Emplace(Skill, Head[1], FVector2D(49.,32.));
			Blocked.Last().Offset(FVector2D(-112., 0.), Edge);
		}
		for (int32 I = 0; I < 3; ++I)
		{
			FEGFloatingValue Heavy;
			Heavy.bHeavy = true;
			Heavy.Number = I ? 773 : 795;
			Heavy.Seed = 3 + I;
			Heavy.Lane = (bPrevious && I == 1) ? 1 : 0;
			FFlight Next(Heavy, Head[I], Ink);
			const FBox2D Bar(Head[I] - FVector2D(44., 23.), Head[I] + FVector2D(44., 0.));
			float Fit = 0.f;
			const FVector2D Shift = Next.Plan(Blocked, View, Heavy, Bar, Fit);
			AddInfo(FString::Printf(TEXT("Row %d previous %d, launch %.2f, %.2f, fit %.4f"), I, int32(bPrevious), Shift.X, Shift.Y, Fit));
			TestTrue(TEXT("Fit only the constrained row"), I ? Fit == 1.f : Fit >= .76f && Fit < 1.f);
			if (I == 0) TestTrue(TEXT("Back row stays above the target"), FMath::Abs(Shift.X) < 40.);
			Next.Offset(Shift, Edge);
			for (int32 K = 0; K < FFlight::Count; ++K)
			{
				TestTrue(TEXT("Clear phase strip"), Next.Center[K].Y - Next.Half[K].Y >= Edge);
				for (const auto& Other : Blocked)
				{
					if (Other.Half[K].X == 0.) continue;
					const auto Gap = (Next.Center[K] - Other.Center[K]).GetAbs();
					const auto Sum = Next.Half[K] + Other.Half[K];
					TestTrue(TEXT("All neighbouring numbers and meters remain visible"), Gap.Y >= Sum.Y || Gap.X >= Sum.X);
				}
			}
			Blocked.Add(Next);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGNumberBetweenRows, "ElyGambit.Contract.UI.NumberBetweenRows",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGNumberBetweenRows::RunTest(const FString&)
{
	using EGNumbers::FFlight;
	const FVector2D View(1920., 1080.);
	const double Edge = View.Y * .051;
	const FVector2D Points[] = {{960.,201.}, {825.,290.}, {1095.,290.}, {646.,442.}, {1270.,434.}, {960.,436.}};
	TArray<FFlight> Occupied;
	for (const auto& P : Points) Occupied.Emplace(FBox2D(P - FVector2D(44., 23.), P + FVector2D(44., 0.)));
	const FBox2D Self(Points[5] - FVector2D(44., 23.), Points[5] + FVector2D(44., 0.));
	for (int32 Seed : {16,17,27,28})
	{
		FEGFloatingValue Hit;
		Hit.Seed = Seed;
		Hit.bCritical = true;
		Hit.Number = 42;
		const FVector2D Ink(75.,42.);
		FFlight Launch(Hit, Points[5], Ink);
		float Fit = 0.f;
		const FVector2D Shift = Launch.Plan(Occupied, View, Hit, Self, Fit);
		TestTrue(TEXT("Middle remains over the correct hero"), FMath::Abs(Shift.X) < 44. && Fit >= .76f);
		Launch.Offset(Shift, Edge);
		for (int32 K = 0; K < FFlight::Count; ++K)
		{
			Hit.Progress = FFlight::Times[K];
			FFlight Next(Hit, Points[5], Ink);
			Next.FitInk(Fit);
			Next.Ceiling = Launch.Ceiling;
			Next.Offset(Shift, Edge);
			TestTrue(TEXT("Flight retains its constrained arc"), Launch.Center[K].Equals(Next.Center[0], .001));
			for (const auto& Other : Occupied)
			{
				const auto Gap = (Next.Center[0] - Other.Center[0]).GetAbs();
				const auto Sum = Next.Half[0] + Other.Half[0];
				TestTrue(TEXT("Both rows visible"), Gap.X >= Sum.X || Gap.Y >= Sum.Y);
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGNumberCrowdedBreak, "ElyGambit.Contract.UI.ContestedShieldBreak",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGNumberCrowdedBreak::RunTest(const FString&)
{
	using EGNumbers::FFlight;
	const FVector2D View(1920., 1080.);
	const double Edge = View.Y * .051;
	FEGFloatingValue Damage;
	Damage.Kind = EEGFeedbackKind::Received;
	Damage.bHeavy = true;
	Damage.Number = 76;
	FEGFloatingValue Guard;
	Guard.Kind = EEGFeedbackKind::Shield;
	Guard.Lane = 1;
	Guard.Number = 190;
	const FVector2D Head(960., 372.);
	const FBox2D Panel(FVector2D(888., 337.), FVector2D(1032., 372.));
	TArray<FFlight> Placed;
	Placed.Emplace(Panel);
	for (const FVector2D& Foot : {FVector2D(960., 201.), FVector2D(825., 295.), FVector2D(1095., 295.),
								  FVector2D(645., 440.), FVector2D(1260., 443.)})
	{
		Placed.Emplace(FBox2D(Foot - FVector2D(72., 35.), Foot + FVector2D(72., 0.)));
	}
	auto Hit = FFlight(Damage, Head, FVector2D(61., 37.));
	auto Absorb = FFlight(Guard, Head, FVector2D(77., 30.));
	FVector2D A, B;
	float Scale = 0.f;
	if (!TestTrue(TEXT("Crowded front row keeps both amounts"), Hit.PlanBreak(Absorb, Placed, View, Panel, A, B, Scale)))
		return false;
	TestTrue(TEXT("Preserve the reading size of the side columns"), Scale >= .60f);
	Absorb.Ceiling = Hit.Ceiling;
	Absorb.FitInk(Scale);
	TestTrue(TEXT("Check the full pair against both teams' meters"),
		Hit.Overlap(A, Placed, Edge) <= .01 && Absorb.Overlap(B, Placed, Edge) <= .01);
	Hit.Offset(A, Edge);
	Absorb.Offset(B, Edge);
	for (int32 I = 0; I < FFlight::Count; ++I)
	{
		TestTrue(TEXT("Side columns frame the shield owner"),
			Hit.Center[I].X - Hit.Half[I].X > Panel.Max.X && Hit.Center[I].X - Head.X <= 144. &&
			Absorb.Center[I].X + Absorb.Half[I].X < Panel.Min.X && Head.X - Absorb.Center[I].X <= 144.);
		for (const auto& Readout : {&Hit, &Absorb})
			TestTrue(TEXT("No detached label above the enemy or down by the feet"),
				Readout->Center[I].Y > 306. && Readout->Center[I].Y <= Head.Y + 18.);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGNumberSplitLoss, "ElyGambit.Contract.UI.SplitShieldLoss",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGNumberSplitLoss::RunTest(const FString&)
{
	using EGNumbers::FFlight;
	const FVector2D View(1920., 1080.);
	const double Edge = View.Y * .051;
	for (int32 Seed : {1, 2, 15, 16, 31, 32})
	{
		FEGFloatingValue Damage;
		Damage.Kind = EEGFeedbackKind::Received;
		Damage.Seed = Seed;
		Damage.Number = 68;
		FEGFloatingValue Guard;
		Guard.Kind = EEGFeedbackKind::Shield;
		Guard.Seed = Seed + 1;
		Guard.Lane = 1;
		Guard.Number = 109;
		const FVector2D Head(960., 438.);
		const FBox2D Panel(FVector2D(892., 402.), FVector2D(1028., 438.));
		auto Hit = FFlight(Damage, Head, FVector2D(38., 29.));
		auto Absorb = FFlight(Guard, Head, FVector2D(87., 30.));
		TArray<FFlight> Placed;
		Placed.Emplace(Panel);
		for (const FVector2D& Foot : {FVector2D(642., 442.), FVector2D(1275., 441.), FVector2D(960., 202.),
									  FVector2D(822., 292.), FVector2D(1098., 292.)})
		{
			Placed.Emplace(FBox2D(Foot - FVector2D(68., 36.), Foot + FVector2D(68., 0.)));
		}
		FVector2D A, B;
		float Scale = 0.f;
		if (!TestTrue(TEXT("Fits simultaneous shield and health loss on this unit"),
					  Hit.PlanBreak(Absorb, Placed, View, Panel, A, B, Scale))) return false;
		Absorb.Ceiling = Hit.Ceiling;
		Absorb.FitInk(Scale);
		TestTrue(TEXT("Keep legible and near subject"),
			Scale >= .76f && Scale <= 1.f && FMath::Abs(A.X) < 140. && FMath::Abs(B.X) < 140.);
		TestTrue(TEXT("Neither arc crosses a health bar"),
			Hit.Overlap(A, Placed, Edge) <= .01 && Absorb.Overlap(B, Placed, Edge) <= .01);
		Hit.Offset(A, Edge);
		Absorb.Offset(B, Edge);
		for (int32 I = 0; I < FFlight::Count; ++I)
		{
			TestTrue(TEXT("Health right, absorption left, both outlined"),
				Hit.Center[I].X - Absorb.Center[I].X >= Hit.Half[I].X + Absorb.Half[I].X + 6.);
			for (const auto X : {Hit.Center[I].X, Absorb.Center[I].X})
			{
				TestTrue(TEXT("Never nearer the neighbour than the target"), FMath::Abs(X - Head.X) < 155.);
			}
		}
	}
	return true;
}
// Reserve the flight inside an actual late-game 144x64 gauge layout. The
// 27px top status slot is empty here, so the occupied height is 35.2px.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGNumberBadgeRows, "ElyGambit.Contract.UI.NumberBadgeRows",
								  EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGNumberBadgeRows::RunTest(const FString&)
{
	using EGNumbers::FFlight;
	const FVector2D View(1920., 1080.);
	const FVector2D Head(960., 443.);
	const auto Box = [](FVector2D P){ return FBox2D(P - FVector2D(72., 35.2), P + FVector2D(72., 0.)); };
	TArray<FFlight> Stack;
	for (const FVector2D& At : {FVector2D(825.,296.), FVector2D(1095.,296.), FVector2D(960.,207.),
								FVector2D(646.,450.), FVector2D(1270.,441.), Head})
	{
		Stack.Emplace(Box(At));
	}
	for (int32 Seed : {1, 2, 23, 24, 30, 31})
	{
		FEGFloatingValue Hit;
		Hit.Kind = EEGFeedbackKind::Received;
		Hit.Seed = Seed;
		Hit.Number = 42;
		Hit.bCritical = true;
		for (const float Start : {0.f, .018f, .05f})
		{
			Hit.Progress = Start;
			FFlight Burst(Hit, Head, FVector2D(78., 42.));
			float Fit = 0.f;
			const auto Shift = Burst.Plan(Stack, View, Hit, Box(Head), Fit);
			TestTrue(TEXT("Narrow row fits the outlined label over the damaged unit"),
					 FMath::Abs(Shift.X) < 48. && Fit * 1.64f > 1.08f);
			TestTrue(TEXT("The entire flight clears every adjacent meter"),
					 Burst.Overlap(Shift, Stack, View.Y * .051) < .001);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGNumberFinaleCrowd, "ElyGambit.Contract.UI.FinaleCrowd",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGNumberFinaleCrowd::RunTest(const FString&)
{
	using EGNumbers::FFlight;
	const FVector2D View(1920., 1080.);
	const double Edge = View.Y * .051;
	const FVector2D Targets[] = {{1000., 114.}, {818., 173.}, {1128., 183.}, {971., 205.}, {1270., 228.}};
	const auto Meter = [](FVector2D P) { return FBox2D(P - FVector2D(72., 35.), P + FVector2D(72., 0.)); };
	TArray<FFlight> InUse;
	for (auto Head : Targets) InUse.Emplace(Meter(Head));
	// The preceding volley is still in the air when a simultaneous area attack
	// reaches both sides of the formation in the far two rows.
	const int32 Amounts[] = {119, 338, 533, 549, 312, 292, 244};
	const int32 Owners[] = {1, 0, 4, 0, 1, 3, 4};
	for (int32 I = 0; I < UE_ARRAY_COUNT(Amounts); ++I)
	{
		FEGFloatingValue Hit;
		Hit.Seed = 23 + I;
		Hit.Kind = I == 0 ? EEGFeedbackKind::Skill : I < 4 ? EEGFeedbackKind::Strike : EEGFeedbackKind::Received;
		Hit.Number = Amounts[I];
		Hit.bCritical = I >= 3;
		Hit.Progress = I < 3 ? .31f : 0.f;
		Hit.Lane = I % 3;
		const auto Head = Targets[Owners[I]];
		const auto Panel = Meter(Head);
		const auto Ink = Hit.bCritical ? FVector2D(93., 44.) : FVector2D(52., 31.);
		FFlight Label(Hit, Head, Ink);
		float Fit = 0.f;
		const auto Shift = Label.Plan(InUse, View, Hit, Panel, Fit);
		AddInfo(FString::Printf(TEXT("Finale #%d, launch %.2f, %.2f, fit %.4f"), I, Shift.X, Shift.Y, Fit));
		TestTrue(TEXT("Retain readable ink and a nearby target"),
			Fit >= (Hit.bCritical ? .665f : .76f) && Fit <= 1.f && FMath::Abs(Shift.X) <= 420.);
		Label.Offset(Shift, Edge);
		for (int32 K = 0; K < FFlight::Count; ++K)
		{
			if (!Label.Half[K].X) continue;
			TestTrue(TEXT("Inside the board and below the phase strip"),
				Label.Center[K].Y - Label.Half[K].Y >= Edge && Label.Center[K].X >= Label.Half[K].X &&
				Label.Center[K].X + Label.Half[K].X <= View.X && Label.Center[K].Y + Label.Half[K].Y <= View.Y);
			for (const auto& Earlier : InUse)
			{
				if (!Earlier.Half[K].X) continue;
				const auto Distance = (Label.Center[K] - Earlier.Center[K]).GetAbs();
				const auto Radius = Label.Half[K] + Earlier.Half[K];
				if (Distance.X < Radius.X && Distance.Y < Radius.Y)
				{
					AddError(FString::Printf(TEXT("Overlapping %d on sample %d, clearance %.1f / %.1f"),
						Hit.Number, K, Distance.X - Radius.X, Distance.Y - Radius.Y));
					return false;
				}
			}
		}
		InUse.Add(Label);
	}
	// Leave a shallow strip bounded by two rows. A full trajectory would
	// start inside the bottom row or cross the top one during its ascent.
	TArray<FFlight> Rows;
	Rows.Emplace(FBox2D(FVector2D(370., 55.), FVector2D(1550., 328.)));
	Rows.Emplace(FBox2D(FVector2D(370., 454.), FVector2D(1550., 940.)));
	const FVector2D Anchor(960., 126.), Ink(91., 43.);
	FEGFloatingValue Hit;
	Hit.bHeavy = true;
	Hit.Number = 435;
	Hit.Seed = 12;
	FFlight Burst(Hit, Anchor, Ink);
	float Fit = 0.f;
	const auto At = Burst.Plan(Rows, View, Hit, Meter(Anchor), Fit);
	TestTrue(TEXT("Inside the gap in the target's column"), FMath::Abs(At.X) < 8. && Fit >= .665f);
	Burst.Offset(At, Edge);
	for (int32 I = 0; I <= 90; ++I)
	{
		Hit.Progress = I / 100.f;
		FFlight Next(Hit, Anchor, Ink);
		Next.FitInk(Fit);
		Next.Ceiling = Burst.Ceiling;
		Next.Offset(At, Edge);
		if (Next.Center[0].Y - Next.Half[0].Y < 328. || Next.Center[0].Y + Next.Half[0].Y > 454.)
		{
			AddError(FString::Printf(TEXT("Crosses the row at %.2f, y=%.1f"), Hit.Progress, Next.Center[0].Y));
			break;
		}
	}
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGNumberRiseContract, "ElyGambit.Contract.UI.RiseAndHold",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGNumberRiseContract::RunTest(const FString&)
{
	using EGNumbers::FFlight;
	const FVector2D Ink(58., 31.);
	const double Edge = 1080. * .051;
	for (int32 Hz : {30, 60, 120})
	{
		for (int32 Lane : {0, 1, 2})
		{
			for (double Y : {175., 318., 645.})
			{
				const FVector2D Head(955., Y);
				FEGFloatingValue Hit;
				Hit.bCritical = Lane == 2;
				Hit.Kind = Lane == 1 ? EEGFeedbackKind::Skill : EEGFeedbackKind::Strike;
				Hit.Number = 132;
				Hit.Seed = Hz + Lane;
				Hit.Lane = Lane;
				FFlight Start(Hit, Head, Ink);
				const FBox2D Meter(Head - FVector2D(72., 35.), Head + FVector2D(72., 0.));
				TArray<FFlight> Rows;
				Rows.Emplace(Meter);
				float Fit = 0.f;
				const auto Shift = Start.Plan(Rows, FVector2D(1920.,1080.), Hit, Meter, Fit);
				TestTrue(TEXT("Fresh value belongs to this health bar"), FMath::Abs(Shift.X) < 6.);
				FVector2D Last = FVector2D::ZeroVector;
				double Rise = 0.;
				for (int32 I = 0; I <= Hz; ++I)
				{
					Hit.Progress = float(I) / Hz;
					FFlight Frame(Hit, Head, Ink);
					Frame.FitInk(Fit);
					Frame.Ceiling = Start.Ceiling;
					Frame.Offset(Shift, Edge);
					const auto At = Frame.Center[0];
					if (I > 0)
					{
						Rise += Last.Y - At.Y;
						if (FMath::Abs(At.X - Last.X) > .001 || At.Y > Last.Y + .001 ||
							(float(I - 1) / Hz >= .30f && !At.Equals(Last,.001)))
						{
							AddError(FString::Printf(TEXT("Label drifts at %d Hz step %d lane %d"), Hz, I, Lane));
							return false;
						}
					}
					Last = At;
				}
				TestTrue(TEXT("Vertical rise capped at 40 local pixels"), Rise >= 0. && Rise <= 40.01);
				if (Y >= 300.) TestTrue(TEXT("Open column uses a visible rise"), Rise > 32.);
			}
		}
	}
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGNumberSubtotal, "ElyGambit.Contract.UI.NumberSubtotal",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGNumberSubtotal::RunTest(const FString&)
{
	FEGFloatingValue Head;
	Head.Subject = FGuid::NewGuid();
	Head.Kind = EEGFeedbackKind::Skill;
	Head.Number = 42;
	Head.Amount = 42.375f;
	Head.Seed = 17;
	Head.Birth = 5.;
	Head.Progress = .46f;
	auto Pulse = Head;
	Pulse.Amount = 18.375f;
	Pulse.Seed = 18;
	Pulse.Birth = 5.36;
	TestFalse(TEXT("Isolated targets keep independent feedback"), Head.TryCombine(Pulse, 1000.f));
	Head.bConcentrated = Pulse.bConcentrated = true;
	auto Reject = [&](FEGFloatingValue Copy)
	{
		TestFalse(TEXT("Only compatible pulses on the same target can combine"), Head.TryCombine(Copy, 1000.f));
	};
	Pulse.Kind = EEGFeedbackKind::Shield;
	Reject(Pulse);
	Pulse.Kind = EEGFeedbackKind::Strike;
	Reject(Pulse);
	Pulse.Kind = EEGFeedbackKind::Skill;
	Pulse.bCritical = true;
	Reject(Pulse);
	Pulse.bCritical = false;
	Pulse.bHeavy = true;
	Reject(Pulse);
	Pulse.bHeavy = false;
	Pulse.Anchor.X += 120.;
	Reject(Pulse);
	Pulse.Anchor = Head.Anchor;
	Pulse.Subject = FGuid::NewGuid();
	Reject(Pulse);
	Pulse.Subject = Head.Subject;
	TestTrue(TEXT("Focus volley combines before the fade"), Head.TryCombine(Pulse, 1000.f));
	TestTrue(TEXT("Round the sum once and keep the original trajectory"), Head.Amount == 60.75f &&
			 Head.Number == 61 && Head.Birth == 5. && Head.Seed == 17 && Head.Progress == .46f);
	Pulse.Birth = 5.56;
	Reject(Pulse);
	TestFalse(TEXT("Retain a new subtotal until the player can read it"), Head.CanYieldTo(Pulse));
	Pulse.Birth = 5.667;
	TestTrue(TEXT("The next repeating hit can claim the same column"), Head.CanYieldTo(Pulse));
	Pulse.bCritical = true;
	TestFalse(TEXT("Do not replace a different tier"), Head.CanYieldTo(Pulse));
	Pulse.bCritical = false;
	Pulse.Kind = EEGFeedbackKind::Shield;
	TestFalse(TEXT("Do not replace a damage label with shield loss"), Head.CanYieldTo(Pulse));
	Pulse.Kind = EEGFeedbackKind::Skill;
	Head.LastPulse = 5.54;
	TestFalse(TEXT("A late burst update retains its own reading time"), Head.CanYieldTo(Pulse));
	Pulse.Birth = 4.96;
	Reject(Pulse);
	TestEqual(TEXT("Rejected events did not mutate the displayed sum"), Head.Number, 61);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGNumberQueueTest, "ElyGambit.Contract.UI.FocusHandover",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGNumberQueueTest::RunTest(const FString&)
{
	FEGNumberQueue Queue;
	TArray<FEGFloatingValue> Visible;
	FEGFloatingValue Pulse;
	Pulse.Subject = FGuid::NewGuid();
	Pulse.bConcentrated = true;
	auto Fire = [&](double Time, int32 Amount)
	{
		Pulse.Birth = Time;
		Pulse.Number = Amount;
		Pulse.Amount = float(Amount);
		Queue.Push(Visible, Pulse, 10000.f);
	};
	Fire(3., 79);
	Fire(3.53, 21);
	Fire(3.57, 65);
	Fire(3.64, 50);
	if (!TestTrue(TEXT("One subtotal holds its column"), Visible.Num() == 1 && Visible[0].Number == 100)) return false;
	const int32 Old = Visible[0].Seed;
	Pulse.bCritical = true;
	Fire(3.65, 315);
	Queue.Flush(Visible, 3.74);
	TestTrue(TEXT("A critical stays immediate and separate"), Visible.Num() == 2 && Visible[0].Seed == Old &&
			 Visible[1].bCritical && Visible[1].Number == 315);
	Queue.Flush(Visible, 3.77);
	TestTrue(TEXT("Queued pulses are counted once and get their own rise"), Visible.Num() == 2 &&
			 Visible[1].Birth == 3.77 && Visible[1].Seed != Old && Visible[1].Number == 115 && !Visible[1].bCritical);
	Pulse.bCritical = false;
	Fire(4.30, 9);
	Fire(4.35, 100);
	Queue.Reset();
	Visible.Reset();
	Queue.Flush(Visible, 10.);
	TestTrue(TEXT("No carry-over at retry or scene hand-off"), Visible.IsEmpty());
	Fire(11., 8);
	TestTrue(TEXT("New round gets a new first entry"), Visible.Num() == 1 && Visible[0].Seed == 1 &&
			 Visible[0].Number == 8);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGNumberRepeatTest, "ElyGambit.Contract.UI.PeriodicColumns",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGNumberRepeatTest::RunTest(const FString&)
{
	FEGNumberQueue Queue;
	TArray<FEGFloatingValue> Visible;
	FEGFloatingValue Skill;
	Skill.Kind = EEGFeedbackKind::Skill;
	Skill.Number = 110;
	Skill.Amount = 110.f;
	Skill.Subject = FGuid::NewGuid();
	auto Splash = Skill;
	Splash.Subject = FGuid::NewGuid();
	for (int32 I = 0; I < 8; ++I)
	{
		Splash.Birth = Skill.Birth = 3. + .5 * I;
		Queue.Push(Visible, Skill, 2000.f);
		Queue.Push(Visible, Splash, 2000.f);
		if (!TestTrue(TEXT("Two periodic victims each get a new, distinct readout"),
			 Visible.Num() == 2 && Visible[0].Subject == Skill.Subject && Visible[1].Subject == Splash.Subject &&
			 Visible[0].Seed == 2 * I + 1 && Visible[1].Seed == 2 * I + 2 &&
			 Visible[0].Number == 110 && Visible[1].Number == 110)) return false;
	}
	auto Accent = Skill;
	Accent.Birth += .32;
	TestFalse(TEXT("Keep a rising or newly held skill"), Skill.CanYieldTo(Accent));
	Accent.bHeavy = true;
	Accent.Number = 196;
	Accent.Amount = 196.f;
	Queue.Push(Visible, Accent, 2000.f);
	TestTrue(TEXT("Retain a finisher as a separate hit"), Visible.Num() == 3 && Visible.Last().bHeavy);

	using EGNumbers::FFlight;
	const FVector2D View(1920., 1080.);
	const FVector2D Origin(960., 208.32);
	const FBox2D Meter(Origin - FVector2D(72., 35.2), Origin + FVector2D(72., 0.));
	for (float Phase : {.32f, .37f, .43f})
	{
		Skill.Progress = Phase;
		TArray<FFlight> Stack;
		Stack.Emplace(Meter);
		Stack.Emplace(FBox2D(FVector2D(753., 262.), FVector2D(897., 297.)));
		Stack.Emplace(FBox2D(FVector2D(1023., 262.), FVector2D(1167., 297.)));
		Stack.Emplace(Skill, Origin, FVector2D(67., 34.6));
		Stack.Last().FitInk(.92f);
		Stack.Last().Offset(FVector2D(0., -27.), View.Y * .051);
		FFlight Hit(Accent, Origin, FVector2D(48.5, 36.25));
		float Fit = 0.f;
		const auto At = Hit.Plan(Stack, View, Accent, Meter, Fit);
		TestTrue(TEXT("Second tier stays above the owner and within one meter width"),
				 FMath::Abs(At.X) <= 144. && At.Y <= 0. && Fit >= .67f &&
				 Hit.Overlap(At, Stack, View.Y * .051) <= .01);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGNumberEarlyTest, "ElyGambit.Contract.UI.EarlyFinisher",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGNumberEarlyTest::RunTest(const FString&)
{
	using EGNumbers::FFlight;
	const FVector2D View(1920., 1080.);
	const FVector2D Head(960., 208.32);
	const FBox2D Panel(Head - FVector2D(72., 35.2), Head + FVector2D(72., 0.));
	TestEqual(TEXT("Do not squeeze a normal amount"), EGNumbers::WidthFit(47., 43.), 1.f);
	TestTrue(TEXT("A wider total fits the original column"), EGNumbers::WidthFit(47., 67.) * 67. <= 47.001);
	for (float Phase : {0.f, .004f, .019f, .032f, .056f, .09f, .14f})
	{
		TArray<FFlight> Stack;
		Stack.Emplace(Panel);
		Stack.Emplace(FBox2D(FVector2D(753., 262.), FVector2D(897., 297.)));
		Stack.Emplace(FBox2D(FVector2D(1023., 262.), FVector2D(1167., 297.)));
		FEGFloatingValue Skill;
		Skill.Progress = Phase;
		Skill.Kind = EEGFeedbackKind::Skill;
		Skill.Number = 110;
		Stack.Emplace(Skill, Head, FVector2D(45., 34.6));
		Stack.Last().Offset(FVector2D(0., -30.43), View.Y * .051);
		FEGFloatingValue Heavy;
		Heavy.Kind = EEGFeedbackKind::Skill;
		Heavy.Lane = 1;
		Heavy.Number = 196;
		Heavy.bHeavy = true;
		FFlight Hit(Heavy, Head, FVector2D(48.5, 36.25));
		float Fit = 0.f;
		const auto At = Hit.Plan(Stack, View, Heavy, Panel, Fit);
		const double Edge = View.Y * .051;
		TestTrue(TEXT("Nearly simultaneous skill and finisher clear each other"),
			Hit.Overlap(At, Stack, Edge) <= .01 && Fit >= .67f);
		const auto Position = Hit.Position(0, At, Edge);
		TestTrue(TEXT("Both readings stay in the far row"),
			FMath::Abs(Position.X - Head.X) <= 130. && Position.Y < Panel.Min.Y);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGNumberGroupTest, "ElyGambit.Contract.UI.MultipleFinishers",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGNumberGroupTest::RunTest(const FString&)
{
	TArray<FEGFloatingValue> Hits;
	for (int32 I = 0; I < 8; ++I)
	{
		auto& Item = Hits.AddDefaulted_GetRef();
		Item.Birth = 5.;
		Item.Subject = FGuid::NewGuid();
		Item.bHeavy = true;
		const float Scale = EGNumbers::GroupScale(Hits[0], Hits);
		TestTrue(TEXT("Single hits and trios keep the full overshoot"),
			I < 3 ? Scale == 1.f : Scale >= .74f && Scale < 1.f);
	}
	TestEqual(TEXT("An eight-unit row fits above the formation"), EGNumbers::GroupScale(Hits[1], Hits), .74f);
	for (int32 I = 1; I < Hits.Num(); ++I) Hits[I].Birth += I * .001;
	TestEqual(TEXT("An earlier row has no effect on the next hit"), EGNumbers::GroupScale(Hits[0], Hits), 1.f);
	for (auto& Item : Hits)
	{
		Item.Subject = Hits[0].Subject;
		Item.Birth = 10.;
	}
	TestEqual(TEXT("Repeated hits on one unit retain their reading size"), EGNumbers::GroupScale(Hits[0], Hits), 1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGSideReadoutTest, "ElyGambit.Contract.UI.FrontlineReceipts",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGSideReadoutTest::RunTest(const FString&)
{
	using EGNumbers::FFlight;
	const FVector2D Bounds(1920., 1080.);
	const FVector2D Head(960., 328.);
	const double Edge = Bounds.Y * .051;
	const FBox2D Meter(Head - FVector2D(72., 35.), Head + FVector2D(72., 0.));
	TArray<FFlight> Occupied;
	Occupied.Emplace(Meter);
	Occupied.Emplace(FBox2D(FVector2D(888., 203.), FVector2D(1032., 238.)));
	FEGFloatingValue Hit;
	Hit.Kind = EEGFeedbackKind::Received;
	Hit.bHeavy = true;
	FFlight Flight(Hit, Head, FVector2D(56., 36.25));
	float Scale;
	const auto At = Flight.Plan(Occupied, Bounds, Hit, Meter, Scale);
	TestTrue(TEXT("Do not jump over an opposing unit"), Flight.Overlap(At, Occupied, Edge) <= .01 && Scale >= .67f);
	Flight.Offset(At, Edge);
	for (const auto& Center : Flight.Center)
	{
		TestTrue(TEXT("Adjacent to its own meter"), FMath::Abs(Center.X - Head.X) <= 144. &&
				 Center.Y <= Head.Y + 19. && Center.Y >= Meter.Min.Y - 20.);
	}
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGThreeFocusLanes, "ElyGambit.Contract.UI.ThreeFocusLanes",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGThreeFocusLanes::RunTest(const FString&)
{
	using EGNumbers::FFlight;
	const FVector2D Bounds(1920., 1080.);
	const double Edge = Bounds.Y * .051;
	for (double Y : {238., 267., 274., 348., 431.})
	{
		const FVector2D Head(960., Y);
		const FBox2D Meter(Head - FVector2D(72., 35.2), Head + FVector2D(72., 0.));
		for (int32 First : {0, 1, 2})
		{
			for (int32 Step : {1, 2})
			{
				TArray<FFlight> Placed;
				Placed.Emplace(Meter);
				for (int32 I = 0; I < 3; ++I)
				{
					const int32 Lane = (First + I * Step) % 3;
					FEGFloatingValue Value;
					Value.Kind = Lane == 0 ? EEGFeedbackKind::Strike : EEGFeedbackKind::Skill;
					Value.Lane = I;
					Value.bConcentrated = true;
					Value.bCritical = Lane == 2;
					const FVector2D Half[] = {{64., 28.}, {72., 32.}, {108., 36.25}};
					FFlight Flight(Value, Head, Half[Lane]);
					float Scale = 1.f;
					const auto At = Flight.Plan(Placed, Bounds, Value, Meter, Scale);
					TestTrue(TEXT("All three channels rise above the same victim"), Scale >= .56f &&
							 FMath::Abs(At.X) < 108. && Flight.Overlap(At, Placed, Edge) <= .01);
					Flight.Offset(At, Edge);
					TestTrue(TEXT("An advancing boss keeps its damage away from the clock"),
							 Head.Y - Flight.Center[0].Y <= 176.);
					TestTrue(TEXT("Lift and hold inside the header clearance"),
							 Flight.Center[0].Y - Flight.Center[FFlight::Count - 1].Y >= 9. &&
							 Flight.Center[0].Y < Meter.Min.Y && Flight.Center[2].Y - Flight.Half[2].Y >= Edge - .01);
					Placed.Add(Flight);
				}
			}
		}
	}
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGNumberFocus, "ElyGambit.Contract.UI.NumberFocus",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGNumberFocus::RunTest(const FString&)
{
	using EGNumbers::FFlight;
	const FVector2D Bounds(1920., 1080.);
	const FVector2D Head(960., 189.);
	const FBox2D Gauge(Head - FVector2D(72., 35.2), Head + FVector2D(72., 0.));
	const double Edge = Bounds.Y * .051;
	for (bool bSkillFirst : {true, false})
	{
		TArray<FFlight> Earlier;
		Earlier.Emplace(Gauge);
		for (bool bSkill : {bSkillFirst, !bSkillFirst})
		{
			FEGFloatingValue Data;
			Data.bConcentrated = true;
			Data.Kind = bSkill ? EEGFeedbackKind::Skill : EEGFeedbackKind::Strike;
			const FVector2D Ink = bSkill ? FVector2D(65., 34.6) : FVector2D(54., 28.);
			FFlight Test(Data, Head, Ink);
			float Fit = 1.f;
			const auto Shift = Test.Plan(Earlier, Bounds, Data, Gauge, Fit);
			TestTrue(TEXT("Both subtotals stay in the victim's column"), FMath::Abs(Shift.X) <= 92. && Fit >= .56f);
			TestTrue(TEXT("A wider subtotal clears the incoming one"), Test.Overlap(Shift, Earlier, Edge) < .01);
			Test.Offset(Shift, Edge);
			TestTrue(TEXT("No launch below the victim or downward roll"),
					 Test.Center[0].Y < Gauge.Min.Y && Test.Center[0].Y >= Test.Center[FFlight::Count-1].Y);
			Earlier.Add(Test);
		}
	}
	return !HasAnyErrors();
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGOwnerColumnSpec, "ElyGambit.Contract.UI.OwnerColumn",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGOwnerColumnSpec::RunTest(const FString&)
{
	using EGNumbers::FFlight;
	const FVector2D Bounds(1920., 1080.);
	const double Edge = Bounds.Y * .051;
	const auto Panel = [](FVector2D Head)
	{
		return FBox2D(Head - FVector2D(72., 35.2), Head + FVector2D(72., 0.));
	};
	for (const bool bLethal : {true, false})
	{
		// The same three rows form in front of the stage-seven boss. One
		// label fires on a death frame, another between two occupied columns.
		const FVector2D Head(960., bLethal ? 327.57 : 238.14);
		auto Meter = Panel(Head);
		if (bLethal) Meter.bIsValid = false;
		TArray<FFlight> Occupied;
		for (auto At : {FVector2D(960., 238.14), FVector2D(840., 274.), FVector2D(1116., 274.),
						FVector2D(837., 372.), FVector2D(1167., 312.), FVector2D(944., 430.), FVector2D(1078., 430.)})
			Occupied.Emplace(Panel(At));
		auto Hold = [&](double X, double Y, double W, double H)
		{
			Occupied.Emplace(FBox2D(FVector2D(X-W, Y-H), FVector2D(X+W, Y+H)));
			Occupied.Last().bMeter = false;
		};
		Hold(898., 160., 32., 24.);
		if (bLethal)
		{
			Hold(1028., 162., 33., 25.);
			Hold(960., 89., 38., 24.);
			Hold(1173., 174., 93., 58.);
		}
		else
		{
			Hold(1136., 184., 66., 24.);
			Hold(932., 89., 45., 34.);
		}
		for (int32 Lane : {0, 1, 2})
		{
			FEGFloatingValue Hit;
			Hit.Kind = bLethal ? EEGFeedbackKind::Received : EEGFeedbackKind::Skill;
			Hit.Lane = Lane;
			Hit.bHeavy = bLethal;
			Hit.bConcentrated = !bLethal;
			FFlight Flight(Hit, Head, bLethal ? FVector2D(48.5, 36.25) : FVector2D(67., 34.6));
			float Fit;
			const auto Delta = Flight.Plan(Occupied, Bounds, Hit, Meter, Fit);
			TestTrue(TEXT("Keep every gauge and earlier label clear"), Flight.Overlap(Delta, Occupied, Edge) < .01);
			Flight.Offset(Delta, Edge);
			const auto Start = Flight.Center[0];
			const auto Last = Flight.Center[FFlight::Count - 1];
			TestTrue(TEXT("Stay at or above the last visible owner"), Start.Y <= Head.Y + .01 &&
				FMath::Abs(Start.X - Head.X) <= 144. && Fit >= .56f);
			TestTrue(TEXT("Rise without drifting and hold"), Start.Y - Last.Y >= 9. &&
				Start.X == Last.X && Flight.Center[6].Equals(Last, .01));
			for (int32 K = 1; K < FFlight::Count; ++K)
				TestTrue(TEXT("Never drop"), Flight.Center[K].Y <= Flight.Center[K-1].Y + .01);
		}
	}
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGNumberThreshold, "ElyGambit.Contract.UI.SubtotalFreeze",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGNumberThreshold::RunTest(const FString&)
{
	using namespace EGNumbers;
	FEGFloatingValue Value;
	Value.Kind = EEGFeedbackKind::Skill;
	Value.bHeavy = Value.bConcentrated = true;
	Value.Number = 579;
	const FVector2D Original(71., 36.25);
	const FVector2D Origin(960., 238.14);
	const FVector2D Shift(0., -88.87);
	auto Position = [&](float Age, FVector2D Ink)
	{
		Value.Progress = Age;
		FFlight Flight(Value, Origin, HeldInk(Original, Ink));
		Flight.FitInk(.58f);
		return Flight.Position(0, Shift, 55.08);
	};
	const FVector2D Rest = Position(.31f, Original);
	TestTrue(TEXT("The heavy hit reaches the top row"), FMath::Abs(Position(0.f, Original).Y - Rest.Y - 24.55) < .01);
	Value.Number = 1128;
	TestTrue(TEXT("A fourth digit never moves a held subtotal"),
			 Position(.3938f, FVector2D(54., 33.5)).Equals(Rest, .001));
	Value.Number = 10000;
	TestTrue(TEXT("A fifth digit holds through the fade"),
			 Position(.94f, FVector2D(88., 31.3)).Equals(Rest, .001));
	TestTrue(TEXT("New digits keep the launch reservation"),
			 HeldInk(Original, FVector2D(88., 31.3)).Equals(Original, .001));
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGNumberBossTraffic, "ElyGambit.Contract.UI.CrowdedBoss",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGNumberBossTraffic::RunTest(const FString&)
{
	using EGNumbers::FFlight;
	const FVector2D Bounds(1920., 1080.);
	const double Edge = Bounds.Y * .051;
	const auto Meter = [](FVector2D Origin)
	{
		return FBox2D(Origin - FVector2D(72., 35.2), Origin + FVector2D(72., 0.));
	};
	for (const bool bBreak : {true, false})
	{
		TArray<FFlight> Earlier;
		const FVector2D Head = bBreak ? FVector2D(960., 268.23) : FVector2D(931.67, 274.34);
		Earlier.Emplace(Meter(Head));
		Earlier.Emplace(Meter(FVector2D(1077.67, bBreak ? 274.34 : 246.23)));
		Earlier.Emplace(Meter(FVector2D(960., 348.05)));
		auto Add = [&](EEGFeedbackKind Kind, bool bHeavy, float Age, double X, double Y, double W,
					   double H, float Fit, double Limit, double Shift)
		{
			FEGFloatingValue Prior;
			Prior.Kind = Kind;
			Prior.Progress = Age;
			Prior.bHeavy = bHeavy;
			FFlight Incoming(Prior, FVector2D(X, Y), FVector2D(W, H));
			Incoming.FitInk(Fit);
			Incoming.Ceiling = Limit;
			Incoming.Offset(FVector2D(0., Shift), Edge);
			Earlier.Add(Incoming);
		};
		// Two observed combinations of partial fades, evasion, absorb and simultaneous hits.
		if (bBreak)
		{
			Add(EEGFeedbackKind::Strike, false, .737f, 898.23, 238.14, 53., 28., .84f, 129.08, -14.12);
			Add(EEGFeedbackKind::Shield, false, .7137f, 1077.67, 274.34, 74., 25.8, 1.f, 0., -72.);
			Add(EEGFeedbackKind::Skill, true, .3368f, 934., 219.93, 71., 36.25, .56f, Edge, -63.04);
			Add(EEGFeedbackKind::Shield, false, .1272f, 1135.88, 274.34, 71., 25.8, .92f, Edge, -14.37);
		}
		else
		{
			Add(EEGFeedbackKind::Received, true, .8929f, 1119.67, 246.23, 43., 36.25, .92f, Edge, -32.61);
			Add(EEGFeedbackKind::Healing, false, .2071f, 820.44, 348.05, 53., 28., .88f, 287.52, 28.);
			Add(EEGFeedbackKind::Evade, false, .0703f, 1011.47, 246.23, 42., 25.8, 1.f, Edge, -16.69);
			Add(EEGFeedbackKind::Skill, false, .0429f, 892.67, 274.34, 67., 34.6, .56f, Edge, -47.63);
			Add(EEGFeedbackKind::Strike, false, .0429f, 885.50, 274.34, 53., 28., .92f, 0., -116.);
		}
		for (int32 Lane : {0, 1, 2})
		{
			FEGFloatingValue Value;
			Value.Kind = bBreak ? EEGFeedbackKind::Shield : EEGFeedbackKind::Skill;
			Value.bHeavy = !bBreak;
			Value.bConcentrated = true;
			Value.Lane = Lane;
			FFlight NewHit(Value, Head, bBreak ? FVector2D(89.5, 25.8) : FVector2D(71., 36.25));
			float Fit;
			const auto Shift = NewHit.Plan(Earlier, Bounds, Value, Meter(Head), Fit);
			TestTrue(TEXT("Keep each original reservation clear"), NewHit.Overlap(Shift, Earlier, Edge) <= .01);
			NewHit.Offset(Shift, Edge);
			const auto Start = NewHit.Center[0];
			TestTrue(TEXT("A new subtotal stays in the boss column"),
					 Start.Y <= Head.Y && FMath::Abs(Start.X - Head.X) <= 144. && Fit >= .56f);
			TestTrue(TEXT("Leave room for an upward pop"),
					 Start.Y - NewHit.Center[FFlight::Count - 1].Y >= 9.);
		}
	}
	return !HasAnyErrors();
}

#endif
