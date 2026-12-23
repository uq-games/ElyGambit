#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/EGAbilityFixture.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGBattleLifetimeContract, "ElyGambit.Contract.GAS.RoundLifetime",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGBattleLifetimeContract::RunTest(const FString&)
{
	FEGAbilityFixture F;
	if (!TestTrue(TEXT("Active round"), F.Begin()))
	{
		return false;
	}
	auto& Battle = *F.Battle;
	const auto Original = Battle.RoundId();
	bool bReplaced = false;
	const auto Replace = Battle.OnSimulationStep.AddLambda(
		[&](float)
		{
			F.Director->StopRun();
			bReplaced = F.Director->BeginRun(*F.Campaign, 110500, true) &&
						F.Deploy(F.Economy->Party().Records[0].Id, {3, 2}) && F.Director->BeginCombat();
		});
	Battle.Tick(.125f);
	Battle.OnSimulationStep.Remove(Replace);
	if (!TestTrue(TEXT("New round starts from a callback"), bReplaced && Battle.Running() &&
																Battle.RoundId() != Original &&
																Battle.Elapsed() == 0.f && !Battle.Units().IsEmpty()))
	{
		return false;
	}
	const auto Allies = Battle.Team(EEGTeam::Allies);
	if (!TestFalse(TEXT("New ally available"), Allies.IsEmpty()))
	{
		return false;
	}
	auto* Ally = Allies[0];
	TestNull(TEXT("Previous frame never dispatches new AI"), Ally->Brain()->Target());
	Battle.Tick(.125f);
	TestNotNull(TEXT("Next frame decides as normal"), Ally->Brain()->Target());

	Battle.OnBeginInterlude.BindLambda([](FGuid, AEGChessUnit&, FGameplayTag) { return true; });
	const auto Token = Battle.RequestInterlude(*Ally, EGTags::GameplayCueCombatUltimate);
	Battle.OnBeginInterlude.Unbind();
	if (!TestTrue(TEXT("Own an active interlude"), Token.IsValid() && Battle.Suspended()))
	{
		return false;
	}
	int32 Notices = 0;
	const auto End = Battle.OnEndInterlude.AddLambda([&](FGuid) { F.Director->StopRun(); });
	const auto Receipt = Battle.OnResolved.AddLambda([&](const FEGRoundReceipt&) { ++Notices; });
	F.Director->Concede();
	Battle.OnEndInterlude.Remove(End);
	Battle.OnResolved.Remove(Receipt);
	TestEqual(TEXT("Retirement during interlude release cannot emit a stale result"), Notices, 0);
	return TestTrue(TEXT("No round and no interlude"), !Battle.RoundId().IsValid() && !Battle.Suspended() &&
														   !Battle.ReleaseInterlude(Token) &&
														   F.Director->Phase() == EEGRunPhase::Inactive);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGSpawnCancellationContract, "ElyGambit.Contract.Board.CancelDuringSummon",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGSpawnCancellationContract::RunTest(const FString&)
{
	FEGAbilityFixture F;
	if (!TestTrue(TEXT("Active battle"), F.Begin()))
	{
		return false;
	}
	TWeakObjectPtr<AEGChessUnit> Staged;
	int32 Spawned = 0, Entered = 0;
	const auto Hook = F.World->AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateLambda(
		[&](AActor* Actor)
		{
			if (auto* Unit = Cast<AEGChessUnit>(Actor))
			{
				++Spawned;
				Staged = Unit;
				F.Director->StopRun();
			}
		}));
	const auto Entry = F.Battle->OnEntered.AddLambda([&](AEGChessUnit&) { ++Entered; });
	auto* Summon = F.Add(TEXT("Monster_Chest"), *F.Starter, {0, 0});
	F.Battle->OnEntered.Remove(Entry);
	F.World->RemoveOnActorSpawnedHandler(Hook);
	TestNull(TEXT("No summon after a synchronous stop"), Summon);
	TestEqual(TEXT("World saw the new actor"), Spawned, 1);
	TestEqual(TEXT("No stale arrival"), Entered, 0);
	return TestTrue(TEXT("Batch rolled back without actors, occupancy or combat"),
					!Staged.IsValid() && F.Battle->Units().IsEmpty() && !F.Battle->RoundId().IsValid() &&
						!F.Nav->AgentCount() && !F.Nav->Reservations() && !F.Director->Run());
}
#endif
