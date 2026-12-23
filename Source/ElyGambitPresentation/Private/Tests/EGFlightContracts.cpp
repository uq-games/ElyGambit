#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Presentation/EGFlightArc.h"
#include "Presentation/EGStroke.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGFlightArcSpec, "ElyGambit.Contract.Presentation.FlightArc",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGFlightArcSpec::RunTest(const FString&)
{
	const FVector From(-111., -485., 363.), To(-882., 226., 151.);
	for (const double Rise : {90., 448.})
	{
		auto At = [&](double T) { return EGFlightArc::Evaluate(From, To, T, Rise); };
		TestTrue(TEXT("Socket at emission"), At(0.).Location.Equals(From) && At(-.05).Location.Equals(From));
		TestTrue(TEXT("Authoritative end even if the apex was skipped"),
				 At(1.).Location.Equals(To) && At(1.125).Location.Equals(To));
		TestTrue(TEXT("Rise measured over a sloping chord"),
				 At(.5).Location.Equals((To + From) * .5 + FVector::UpVector * Rise));
		TestTrue(TEXT("Recover the line of aim at midflight"), At(.5).Tangent.Equals(To - From));
		for (const double T : {.12, .52, .83})
		{
			const FVector Delta = At(T+.0001).Location - At(T-.0001).Location;
			TestTrue(TEXT("Nose follows the path"), At(T).Tangent.Equals(Delta / .0002, .00001));
		}
	}
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGWingFrameSpec, "ElyGambit.Contract.Presentation.WingBank",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGWingFrameSpec::RunTest(const FString&)
{
	const FVector Eye = FVector(-.3, -.9, .8).GetSafeNormal();
	for (const FVector& Axis : {Eye, -Eye, FVector::ForwardVector, FVector::RightVector, FVector::UpVector,
							  FVector(-.7, .6, -.2).GetSafeNormal()})
	{
		for (const double Spin : {-365., -15., 0., 21., 187.})
		{
			constexpr double Bank = 17.;
			const auto Rotation = EGFlightArc::WingFrame(Axis, Eye, Spin, Bank);
			TestTrue(TEXT("Maintain local X including vertical and end-on shots"),
					 !Rotation.ContainsNaN() && Rotation.IsNormalized() && Rotation.GetForwardVector().Equals(Axis, 1.e-5));
			const FVector Normal = FVector::VectorPlaneProject(Eye, Axis).GetSafeNormal();
			if (!Normal.IsNearlyZero())
			{
				TestTrue(TEXT("Wing remains visible through both limits"),
						 (Normal | Rotation.GetUpVector()) >= FMath::Cos(FMath::DegreesToRadians(Bank)) - .00001);
			}
		}
	}
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGGrowingStrokeSpec, "ElyGambit.Contract.Presentation.GrowingStroke",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGGrowingStrokeSpec::RunTest(const FString&)
{
	constexpr double Limit = 872.;
	const FVector Start(125., 288., 23.), Aim(487., -112., 150.);
	for (const auto Path : {EEGShotPath::Skyfall, EEGShotPath::Paint, EEGShotPath::Chord})
	{
		for (const FVector& Goal : {Aim, Aim * 6., Start})
		{
			FVector From = Start;
			FVector To = Goal;
			if (Path == EEGShotPath::Skyfall) From = Goal + FVector::UpVector * Limit;
			if (Path == EEGShotPath::Paint) To.Z = Start.Z;
			double Last = 0.;
			for (int32 I = 0; I <= 120; ++I)
			{
				const auto Sample = EGStroke::Evaluate(Path, Start, Goal, I / 120., Limit, -5. * I);
				const FVector Front = Sample.Center + Sample.Axis * (.5 * Sample.Length);
				const FVector Tail = Sample.Center - Sample.Axis * (.5 * Sample.Length);
				const double Reach = FVector::Distance(Front, From);
				TestTrue(TEXT("Finite, monotonic and bounded"), Sample.Axis.IsNormalized() &&
						 !Front.ContainsNaN() && Sample.Width > 0. && Reach >= Last - 1.e-6 &&
						 Sample.Length >= 0. && Sample.Length <= Limit);
				TestTrue(TEXT("Root is pinned until the visible length limit"), Sample.Length >= Limit - 1.e-6 ||
						 Tail.Equals(From, 1.e-5));
				if (Path == EEGShotPath::Skyfall)
					TestTrue(TEXT("Above the current victim"), Sample.Axis.Equals(FVector::DownVector, 1.e-6) &&
							 FVector::Dist2D(Sample.Center, Goal) < .01);
				if (Path == EEGShotPath::Paint)
					TestTrue(TEXT("On the board plane"), FMath::Abs(Front.Z - Start.Z) < .01 &&
							 FMath::Abs(Tail.Z - Start.Z) < .01);
				if (I == 0) TestTrue(TEXT("No advance at launch"), Front.Equals(From, .01));
				if (I == 120) TestTrue(TEXT("Impact touches actual goal"), Front.Equals(To, .01));
				Last = Reach;
			}
		}
	}
	TestTrue(TEXT("Contact blooms, holds briefly and fades to zero"), EGStroke::Fade(0.) == 1. &&
			 EGStroke::Fade(.16) > 1.1 && EGStroke::Fade(.71) < .5 && EGStroke::Fade(1.) == 0.);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGContactClockSpec, "ElyGambit.Contract.Presentation.ContactClock",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGContactClockSpec::RunTest(const FString&)
{
	// Replay the five measured sample ages for a chord whose last frame vanished at 122.2 ms.
	constexpr float Hold = .141f;
	constexpr uint64 Hit = 105u;
	for (const bool bBeforeCueTick : {false, true})
	{
		float Remaining = Hold;
		if (bBeforeCueTick)
		{
			TestFalse(TEXT("A slow arrival frame cannot consume the contact"),
					  EGStroke::AdvanceContact(Remaining, Hit, Hit, .240f, false));
			TestEqual(TEXT("The entire confirmed interval is available"), Remaining, Hold);
		}
		float Previous = 0.f;
		uint64 Frame = Hit;
		for (const float At : {.0138f, .0337f, .0585f, .0871f, .1222f})
		{
			TestFalse(TEXT("Pause preserves the confirmed effect"),
					  EGStroke::AdvanceContact(Remaining, Hit, ++Frame, 1.f, true));
			TestFalse(TEXT("The confirmed stroke remains live at all five captures"),
					  EGStroke::AdvanceContact(Remaining, Hit, ++Frame, At - Previous, false));
			TestTrue(TEXT("Only time after confirmation contributes to fade"),
					 FMath::IsNearlyEqual(Remaining, Hold - At, 1.e-6f) && EGStroke::Fade(1. - Remaining / Hold) > 0.);
			Previous = At;
		}
		TestTrue(TEXT("No additional tail after the configured hold"),
				 EGStroke::AdvanceContact(Remaining, Hit, ++Frame, .019f, false));
	}
	return !HasAnyErrors();
}

#endif
