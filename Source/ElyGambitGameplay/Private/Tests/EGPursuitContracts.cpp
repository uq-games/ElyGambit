#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/EGAbilityFixture.h"
#include "Tests/EGBossArena.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGCornerQueueContract, "ElyGambit.Contract.Board.CornerQueue",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGCornerQueueContract::RunTest(const FString&)
{
	FEGAbilityFixture F;
	if (!TestTrue(TEXT("Live board"), F.Begin()))
	{
		return false;
	}
	auto& Nav = *F.Nav;
	auto& Victim = *F.Starter;
	Nav.Relocate(Victim, F.Grid->CellToWorld({0, 0}));
	TArray<AEGChessUnit*> Crowd;
	for (FIntPoint Cell : {FIntPoint(1, 0), FIntPoint(0, 1), FIntPoint(1, 1), FIntPoint(2, 0), FIntPoint(0, 2)})
	{
		auto* Chest = F.Add(TEXT("Monster_Chest"), *F.Enemy, Cell);
		if (!TestNotNull(TEXT("Melee body"), Chest))
		{
			return false;
		}
		Crowd.Add(Chest);
	}
	F.HoldAI();
	for (int32 I = 0; I < Crowd.Num(); ++I)
	{
		auto& Unit = *Crowd[I];
		TestEqual(TEXT("Shared edges only"), Nav.InAttackRange(Unit, Victim), I < 2);
		Nav.Pursue(Unit, Victim, false);
		TestFalse(TEXT("Full ring waits in place"), Nav.InTransit(Unit));
	}
	TestNull(TEXT("Diagonal cannot start melee via GAS"), F.Start(*Crowd[2], false));
	const auto Hole = Crowd[0]->GroundPosition();
	TestTrue(TEXT("Frontliner falls"), F.ExecuteHit(*Crowd[0], F.Battle->RoundId()));
	for (int32 I = 2; I < Crowd.Num(); ++I)
	{
		Crowd[I]->Brain()->Start(*Crowd[I]);
		Crowd[I]->Brain()->Decide(*F.Battle, .1f);
	}
	TestTrue(TEXT("Single claimant"), Nav.InTransit(*Crowd[2]) && !Nav.InTransit(*Crowd[3]) &&
										!Nav.InTransit(*Crowd[4]) && !Nav.IsOpen({1, 0}));
	const FVector Before = Crowd[2]->GroundPosition();
	Nav.Halt(true);
	Nav.Tick(.2f);
	TestTrue(TEXT("Pause holds step"), Before.Equals(Crowd[2]->GroundPosition()));
	Nav.Halt(false);
	Nav.Tick(.02f);
	const double Travel = FVector::Dist2D(Before, Crowd[2]->GroundPosition());
	TestTrue(TEXT("Continuous movement"), Travel > 0. && Travel <= Crowd[2]->Attributes().GetMoveSpeed() * .02 + .01);
	for (int32 I = 0; I < 70; ++I)
	{
		Nav.Tick(.02f);
	}
	TestTrue(TEXT("Replacement arrives"), Hole.Equals(Crowd[2]->GroundPosition(), .1) &&
										Nav.InAttackRange(*Crowd[2], Victim) && Nav.Reservations() == 0);
	TestTrue(TEXT("Real adjacent basic connects"), F.Commit(F.Start(*Crowd[2], false)));
	auto* Alternate = F.Add(TEXT("Monster_Chest"), Victim, {3, 0});
	if (!TestNotNull(TEXT("Second legal target"), Alternate))
	{
		return false;
	}
	TestTrue(TEXT("Blocked fighter takes reachable alternative"),
			 Nav.Pursue(*Crowd[3], Victim, false) == Alternate);
	TestTrue(TEXT("Forced focus does not redirect"), Nav.Pursue(*Crowd[3], Victim, true) == &Victim);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGApproachContract, "ElyGambit.Contract.Board.ApproachAndFill",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGApproachContract::RunTest(const FString&)
{
	FEGAbilityFixture F;
	if (!TestTrue(TEXT("Live board"), F.Begin()))
	{
		return false;
	}
	auto& Nav = *F.Nav;
	Nav.Relocate(*F.Starter, F.Grid->CellToWorld({0, 0}));
	TArray<AEGChessUnit*> Crowd;
	for (int32 I = 0; I < 5; ++I)
	{
		auto* Unit = F.Add(TEXT("Monster_Chest"), *F.Enemy, {I + 1, 3});
		if (!TestNotNull(TEXT("Crowd"), Unit))
		{
			return false;
		}
		Crowd.Add(Unit);
	}
	F.HoldAI();
	bool bSeparated = true;
	bool bSmooth = true;
	for (int32 Frame = 0; Frame < 600; ++Frame)
	{
		TArray<FVector, TInlineAllocator<8>> Previous;
		for (auto* Body : Crowd)
		{
			Previous.Add(Body->GroundPosition());
			if (!Nav.InTransit(*Body) && Frame % 4 == 0)
			{
				Nav.Pursue(*Body, *F.Starter, false);
			}
		}
		Nav.Tick(.02f);
		TSet<FIntPoint> Cells;
		Cells.Add({0, 0});
		for (int32 I = 0; I < Crowd.Num(); ++I)
		{
			FIntPoint Cell;
			const auto At = Crowd[I]->GroundPosition();
			bSeparated &= F.Grid->WorldToCell(At, Cell) && !Cells.Contains(Cell);
			Cells.Add(Cell);
			bSmooth &= FVector::Dist2D(Previous[I], At) <= Crowd[I]->Attributes().GetMoveSpeed() * .02 + .01;
		}
	}
	int32 Front = 0, Waiting = 0;
	for (auto* Unit : Crowd)
	{
		FIntPoint Cell;
		F.Grid->WorldToCell(Unit->GroundPosition(), Cell);
		Front += Nav.InAttackRange(*Unit, *F.Starter);
		Waiting += Cell.X + Cell.Y == 2;
		AddInfo(FString::Printf(TEXT("Approach settled at (%d,%d)"), Cell.X, Cell.Y));
	}
	TestTrue(TEXT("Unique occupancy every frame"), bSeparated);
	TestTrue(TEXT("Per-step motion budget"), bSmooth);
	TestEqual(TEXT("Two corner attackers"), Front, 2);
	TestEqual(TEXT("Three waiting just outside"), Waiting, 3);
	TestEqual(TEXT("No claim while idle"), Nav.Reservations(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGDiagonalContract, "ElyGambit.Contract.Board.DiagonalMeeting",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGDiagonalContract::RunTest(const FString&)
{
	FEGAbilityFixture F;
	auto* Hero = F.WithHero(TEXT("Sakura"));
	if (!TestNotNull(TEXT("Melee hero"), Hero))
	{
		return false;
	}
	F.HoldAI();
	auto& Nav = *F.Nav;
	auto& Enemy = *F.Enemy;
	Nav.Relocate(*Hero, F.Grid->CellToWorld({0, 1}));
	Nav.Relocate(Enemy, F.Grid->CellToWorld({1, 0}));
	for (int32 I = 0; I < 100; ++I)
	{
		Nav.Pursue(*Hero, Enemy, true);
		Nav.Pursue(Enemy, *Hero, true);
		Nav.Tick(.02f);
	}
	TestTrue(TEXT("Both stop in range without circling"),
			 !Nav.InTransit(*Hero) && !Nav.InTransit(Enemy) && Nav.InAttackRange(*Hero, Enemy) &&
				 Nav.InAttackRange(Enemy, *Hero));
	const auto Before = Enemy.Attributes().GetHealth();
	TestTrue(TEXT("Fan can start at a shared edge"), F.Commit(F.Start(*Hero)));
	F.Battle->Tick(.36f);
	TestTrue(TEXT("Adjacent fan actually hits"), Enemy.Attributes().GetHealth() < Before);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGBarrierReachContract, "ElyGambit.Contract.Board.BarrierReach",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGBarrierReachContract::RunTest(const FString&)
{
	FEGBossArena F;
	if (!TestTrue(TEXT("Final encounter"), F.ReachBoss()))
	{
		return false;
	}
	F.ExecuteHit(*F.Enemy, F.Battle->RoundId());
	if (!TestNotNull(TEXT("Active divider"), F.Phase->Wall()))
	{
		return false;
	}
	auto* Hero = F.Add(TEXT("Hero_Sakura"), *F.Starter, {0, 4});
	if (!TestNotNull(TEXT("Flanking swordswoman"), Hero))
	{
		return false;
	}
	F.HoldAI();
	const auto Before = F.Phase->Wall()->Health();
	TestTrue(TEXT("In reach of wall only"), F.Nav->InAttackRange(*Hero, *F.Enemy) &&
		FVector::Dist2D(Hero->GroundPosition(), F.Enemy->GroundPosition()) > F.Grid->CellDepth);
	TestTrue(TEXT("Fan commits against wall"), F.Commit(F.Start(*Hero)));
	F.Battle->Tick(.36f);
	TestTrue(TEXT("Slash damages barrier beyond the one HP execution amount"),
			 F.Phase->Wall() && F.Phase->Wall()->Health() < Before - 1.f && F.Enemy->Attributes().GetHealth() == 1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGCastFocusContract, "ElyGambit.Contract.GAS.CastRetainsFocus",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGCastFocusContract::RunTest(const FString&)
{
	FEGAbilityFixture F;
	auto* Hero = F.WithHero(TEXT("Eden"));
	if (!TestNotNull(TEXT("Caster"), Hero))
	{
		return false;
	}
	auto* Eye = F.Add(TEXT("Monster_Eye"), *F.Enemy, {5, 2});
	if (!TestNotNull(TEXT("Ranged attacker"), Eye))
	{
		return false;
	}
	F.HoldAI();
	auto* Attacker = F.Enemy;
	F.Nav->Relocate(*Attacker, F.Grid->CellToWorld({4, 3}));
	Attacker->Brain()->Start(*Attacker);
	FEGCombatEffects::State(*Hero, *Attacker, EGTags::StateDisarmed, 5.f);
	Attacker->Brain()->Decide(*F.Battle, .1f);
	TestTrue(TEXT("Initial aggro"), Attacker->Brain()->Target() == Hero);
	TestTrue(TEXT("Shot already in flight"), F.Commit(F.Start(*Eye, false)));
	const float Before = Hero->Attributes().GetHealth();
	auto* Cast = F.Start(*Hero);
	if (!TestNotNull(TEXT("Begin ultimate"), Cast))
	{
		return false;
	}
	TestTrue(TEXT("Targetable through windup"), Hero->CanBeTargeted() && !Hero->CanMove() &&
											 !Hero->GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateInvulnerable));
	F.Battle->Tick(.8f);
	TestTrue(TEXT("Locked and still adjacent"), Attacker->Brain()->Target() == Hero && !F.Nav->InTransit(*Attacker));
	TestTrue(TEXT("Projectile lands during cast"), Hero->Attributes().GetHealth() < Before && Cast->IsActive());
	TestTrue(TEXT("AOE can still find caster"), F.Battle->Within(Hero->Team(), Hero->GroundPosition(), 20.f).Contains(Hero));
	TestTrue(TEXT("Lethal hit interrupts before impact"), F.ExecuteHit(*Hero, F.Battle->RoundId()) &&
														 !Cast->IsActive() && !Cast->HasCommittedImpact());
	Attacker->Brain()->Decide(*F.Battle, .1f);
	TestTrue(TEXT("Real death releases aggro"), Attacker->Brain()->Target() == F.Starter);
	return true;
}
#endif
