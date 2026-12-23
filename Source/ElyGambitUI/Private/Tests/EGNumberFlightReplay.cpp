#if WITH_DEV_AUTOMATION_TESTS
#include "Screens/EGNumberFlight.h"
#include "Misc/AutomationTest.h"
#include "Misc/Crc.h"

namespace
{
	// Replay the same crowded formations without involving a viewport, frame
	// timing, or combat RNG. The checksum is for comparing local builds only.
	uint32 ReplayNumbers(bool& bValid)
	{
		using EGNumbers::FFlight;
		FRandomStream Random(110500);
		uint32 Digest = 0;
		for (double Width : {1280., 1920., 2560.})
		{
			const FVector2D View(Width, Width * 9. / 16.);
			for (int32 Wave = 0; Wave < 16; ++Wave)
			{
				TArray<FFlight, TInlineAllocator<32>> Obstacles;
				FBox2D Meters[9];
				for (int32 I = 0; I < 9; ++I)
				{
					const FVector2D Point(Width * .5 + ((I % 3) - 1) * 155. + Random.FRandRange(-40.f, 40.f),
										  155. + I / 3 * 133. + Random.FRandRange(-35.f, 35.f));
					const FVector2D Half(70., 22.);
					Meters[I] = FBox2D(Point - Half, Point + Half);
					Obstacles.Emplace(Meters[I]);
				}
				for (int32 N = 0; N < 16; ++N)
				{
					FEGFloatingValue Hit;
					Hit.Seed = N + 1;
					Hit.Number = Random.RandRange(5, 9000);
					Hit.Kind = static_cast<EEGFeedbackKind>(N % 5);
					Hit.Lane = N % 3;
					Hit.bHeavy = (N % 5) == 0;
					Hit.bCritical = (N % 4) == 1;
					Hit.bConcentrated = Wave % 3 == 1;
					const FBox2D& Meter = Meters[Hit.bConcentrated ? 1 : Random.RandHelper(9)];
					const FVector2D Anchor(Meter.GetCenter().X, Meter.Max.Y);
					const FVector2D Ink(Random.FRandRange(34.f, 100.f), Hit.bHeavy ? 37. : 27.);
					FFlight Flight(Hit, Anchor, Ink);
					float Scale = 0.f;
					const FVector2D Shift =
						Flight.Plan(Obstacles, View, Hit, N == 15 ? FBox2D(ForceInit) : Meter, Scale);
					Flight.Offset(Shift, View.Y * .051);
					bValid &= Scale > 0.f && Scale <= 1.f && !Shift.ContainsNaN() && !Flight.Center[0].ContainsNaN();
					const double Geometry[] = {Shift.X,			  Shift.Y, Scale, Flight.Ceiling, Flight.Center[0].X,
											   Flight.Center[0].Y};
					Digest = FCrc::MemCrc32(Geometry, sizeof(Geometry), Digest);
					Obstacles.Add(Flight);
				}
			}
		}
		return Digest;
	}
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGNumberFlightReplay, "ElyGambit.Contract.UI.FlightReplay",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGNumberFlightReplay::RunTest(const FString&)
{
	bool bValid = true;
	const uint32 Reference = ReplayNumbers(bValid);
	for (int32 Pass = 0; Pass < 3; ++Pass)
	{
		const double Start = FPlatformTime::Seconds();
		const uint32 Digest = ReplayNumbers(bValid);
		const double Milliseconds = (FPlatformTime::Seconds() - Start) * 1000.;
		TestEqual(TEXT("Deterministic crowd layout"), Digest, Reference);
		AddInfo(FString::Printf(TEXT("EG number replay count=768 digest=%08x elapsed=%.3f ms"), Digest, Milliseconds));
	}
	return TestTrue(TEXT("Finite placements and bounded ink scale"), bValid);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGNumberProjection, "ElyGambit.Contract.UI.FlightProjection",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGNumberProjection::RunTest(const FString&)
{
	using namespace EGNumbers;
	const FVector2D Anchor(500., 188.);
	const FVector2D Ink(77., 32.);
	const double Edge = TopEdge(FVector2D(1920., 1080.));
	for (int32 Lane = 0; Lane < 3; ++Lane)
	{
		FEGFloatingValue Value;
		Value.Lane = Lane;
		Value.Kind = Lane == 1 ? EEGFeedbackKind::Skill : EEGFeedbackKind::Strike;
		Value.bHeavy = Lane == 2;
		for (float Progress : {0.f, .07f, .14f, .19f, .29f, .60f, .89f, .92f, 1.f})
		{
			Value.Progress = Progress;
			for (float Fit : {1.f, .67f})
			{
				for (double Ceiling : {0., 123.})
				{
					const FVector2D Shift((Lane - 1) * 50., -38.);
					FFlight Forecast(Value, Anchor, Ink);
					Forecast.Ceiling = Ceiling;
					Forecast.FitInk(Fit);
					Forecast.Offset(Shift, Edge);
					const FVector2D Current = CurrentCenter(Value, Anchor, Shift, Ceiling, Edge, Ink.Y, Fit);
					TestTrue(TEXT("Regular frames keep the exact launch trajectory"),
							 Current.Equals(Forecast.Center[0], 1.e-8));
					for (int32 K = 1; K < FFlight::Count; ++K)
					{
						TestEqual(TEXT("Lane pruning assumes vertical travel"), Forecast.Center[K].X,
								  Forecast.Center[0].X);
						TestTrue(TEXT("Lane pruning assumes a monotone rise"),
								 Forecast.Center[K].Y <= Forecast.Center[K - 1].Y);
						TestTrue(TEXT("The peak bounds every sample"),
								 Forecast.Half[K].Y <= Forecast.PeakHeight + 1.e-6);
					}
				}
			}
		}
	}
	return true;
}
#endif
