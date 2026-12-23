#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/EGAbilityFixture.h"
#include "Misc/Crc.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGMovementReplay, "ElyGambit.Contract.Board.MovementReplay",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGMovementReplay::RunTest(const FString&)
{
	// Compare real movement, including waiting, a halted frame, substeps,
	// head-on avoidance and pursuit. Timing is informational, never a gate.
	uint32 First = 0;
	constexpr int32 Frames = 1536;
	for (int32 Pass = 0; Pass < 3; ++Pass)
	{
		FEGAbilityFixture F;
		if (!TestTrue(TEXT("Active board"), F.Begin()))
		{
			return false;
		}
		auto& Nav = *F.Nav;
		for (int32 Row : {1, 5})
		{
			for (int32 Column = 0; Column < 7; ++Column)
			{
				auto* Unit = F.Add(TEXT("Monster_Chest"), Row == 1 ? *F.Starter : *F.Enemy, {Column, Row});
				if (!TestNotNull(TEXT("Additional body"), Unit))
				{
					return false;
				}
			}
		}
		F.HoldAI();
		const auto Units = F.Battle->Units();
		FRandomStream Stream(42);
		uint32 Digest = 0;
		bool bMoved = false;
		const double Start = FPlatformTime::Seconds();
		for (int32 I = 0; I < Frames; ++I)
		{
			if (I % 96 == 0)
			{
				for (AEGChessUnit* Unit : Units)
				{
					const int32 X = Stream.RandRange(0, 6);
					const int32 Y = Stream.RandRange(0, 6);
					Nav.MoveTo(*Unit, F.Grid->CellToWorld({X, Y}));
				}
			}
			else if (I % 96 == 48)
			{
				for (AEGChessUnit* Unit : Units)
				{
					Nav.Stop(*Unit);
					Nav.Pursue(*Unit, *(Unit->Team() == EEGTeam::Allies ? F.Enemy : F.Starter), false);
				}
			}
			Nav.Halt(I % 96 == 47);
			Nav.Tick((I % 8 == 0) ? .05f : 1.f / 60.f);
			for (const AEGChessUnit* Unit : Units)
			{
				const auto Point = Unit->GroundPosition();
				if (Point.ContainsNaN() || Unit->Motion().ContainsNaN())
				{
					return false;
				}
				bMoved |= !Unit->Motion().IsNearlyZero();
				const int64 State[] = {FMath::RoundToInt(Point.X * 100.), FMath::RoundToInt(Point.Y * 100.),
									   Nav.InTransit(*Unit) ? 1 : 0};
				Digest = FCrc::MemCrc32(State, sizeof(State), Digest);
			}
		}
		const double Millis = (FPlatformTime::Seconds() - Start) * 1000.;
		AddInfo(FString::Printf(TEXT("EG movement replay units=%d frames=%d digest=%08x elapsed=%.3f ms"), Units.Num(),
								Frames, Digest, Millis));
		TestTrue(TEXT("The replay exercised locomotion"), bMoved);
		if (Pass == 0)
		{
			First = Digest;
		}
		else
		{
			TestEqual(TEXT("Identical routes from the same orders"), Digest, First);
		}
	}
	return true;
}
#endif
