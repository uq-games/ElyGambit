#if WITH_DEV_AUTOMATION_TESTS
#include "Screens/EGGaugeClearance.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGFaceClearanceTest, "ElyGambit.Contract.UI.VitalsMiddleColumn",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGFaceClearanceTest::RunTest(const FString&)
{
	for (const double Scale : {.75, 1., 1.5})
	{
		const FVector2D Anchor = FVector2D(960., 320.) * Scale;
		const FVector2D Size = FVector2D(144., 64.) * Scale;
		const double Surface = 1920. * Scale;
		TArray<FVector2D> Faces;
		Faces.Add(FVector2D(960., 296.) * Scale);
		auto Shift = [&](double Bias, double Previous)
		{
			return EGGauges::ClearHeads(Anchor, Size, Bias, Faces, Previous, Surface);
		};
		double Side = Shift(0., 0.);
		TestTrue(TEXT("Aligned heads remain clear of the meter"), Side >= .62 * Size.X && Side <= .64 * Size.X);
		Faces[0].X += 1.5 * Scale;
		TestTrue(TEXT("Subpixel head motion retains the chosen side"), Shift(0., Side) > 0.);
		TestTrue(TEXT("Earlier left placement retained"), Shift(0., -Side) < 0.);
		Faces.Add(FVector2D(1078., 296.) * Scale);
		TestTrue(TEXT("Avoid a face in the neighbouring column"), Shift(0., Side) < 0.);
		Faces[0].Y = 492. * Scale;
		Faces[1].Y = 139. * Scale;
		TestEqual(TEXT("Unobstructed rows keep their original stagger"), Shift(16., Side), 16.);
		Faces.SetNum(1);
		Faces[0] = FVector2D(90., 296.) * Scale;
		const double Edge = EGGauges::ClearHeads(FVector2D(90., 320.) * Scale, Size, 0., Faces, -Side, Surface);
		TestTrue(TEXT("Stay on screen near the left edge"), Edge >= .62 * Size.X);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGHeldClearanceTest, "ElyGambit.Contract.UI.VitalsDuringHold",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGHeldClearanceTest::RunTest(const FString&)
{
	for (double Scale : {.75, 1., 1.5})
	{
		const FBox2D Gauge(FVector2D(1100., 180.) * Scale, FVector2D(1244., 215.) * Scale);
		TArray<FBox2D> Labels;
		TArray<FBox2D> Bars;
		TArray<FVector2D> Faces;
		auto Shift = [&](double Width)
		{
			return EGGauges::ClearHeld(Gauge, Scale * 1120., Width * Scale, Labels, Bars, Faces);
		};
		TestEqual(TEXT("No text, no change"), Shift(1920.), 0.);
		Labels.Emplace(FVector2D(1050., 155.) * Scale, FVector2D(1127., 204.) * Scale);
		const double Move = Shift(1920.);
		TestTrue(TEXT("A moving level badge clears the last digit"), Move > 27. * Scale && Move < 32. * Scale);
		TestEqual(TEXT("Keep a badge on screen"), Shift(1255.), 0.);
		Faces.Add(FVector2D(1276., 205.) * Scale);
		TestEqual(TEXT("Leave the next face uncovered"), Shift(1920.), 0.);
		Faces.Reset();
		Bars.Emplace(FVector2D(1251., 175.) * Scale, FVector2D(1395., 211.) * Scale);
		TestEqual(TEXT("Do not move into a neighbour"), Shift(1920.), 0.);
		Bars.Reset();
		Labels.Emplace(FVector2D(1251., 179.) * Scale, FVector2D(1333., 205.) * Scale);
		TestEqual(TEXT("Stay between two text columns"), Shift(1920.), 0.);
		Labels[0] = FBox2D(FVector2D(1124., 164.) * Scale, FVector2D(1196., 204.) * Scale);
		TestEqual(TEXT("Do not switch columns"), Shift(1920.), 0.);
	}
	return true;
}
#endif