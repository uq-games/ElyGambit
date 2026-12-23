#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/EGContractWorld.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGRunCancellationContract, "ElyGambit.Contract.Run.CancelDuringPublication",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGRunCancellationContract::RunTest(const FString&)
{
	for (auto CancelAt : {EEGRunPhase::Loading, EEGRunPhase::Opening})
	{
		FEGContractWorld F;
		if (!TestTrue(TEXT("Idle world"), F.Init(857, nullptr, false)))
		{
			return false;
		}
		auto& Director = *F.Director;
		const auto* Loader = F.World->GetSubsystem<UEGRunResourceSubsystem>();
		int32 Openings = 0;
		const auto Phase = Director.OnPhaseChanged.AddLambda(
			[&](EEGRunPhase, EEGRunPhase Next)
			{
				if (Next == CancelAt)
				{
					Director.StopRun();
				}
			});
		const auto Opening = Director.OnOpeningRequested.AddLambda([&](FGuid) { ++Openings; });
		TestFalse(TEXT("Cancelled start cannot succeed"), Director.BeginRun(*F.Campaign, 857, true));
		Director.OnPhaseChanged.Remove(Phase);
		Director.OnOpeningRequested.Remove(Opening);
		TestTrue(TEXT("No run remains"), !Director.RunId().IsValid() && Director.Phase() == EEGRunPhase::Inactive);
		TestTrue(TEXT("No catalog repinned after cancellation"), !Loader->IsReady() && !Loader->IsLoading());
		TestEqual(TEXT("No stale opening dispatched to a retired run"), Openings, 0);
		TestTrue(TEXT("New run still starts"), Director.BeginRun(*F.Campaign, 858, true) && Director.CanEditBoard());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGCombatCancellationContract, "ElyGambit.Contract.Run.CancelDuringCombatStart",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGCombatCancellationContract::RunTest(const FString&)
{
	for (bool bEmpty : {false, true})
	{
		FEGContractWorld F;
		if (!TestTrue(TEXT("Campaign ready"), F.Init(857)))
		{
			return false;
		}
		if (!bEmpty && !TestTrue(TEXT("Deploy real ally"), F.Deploy(F.Economy->Party().Records[0].Id, {3, 0})))
		{
			return false;
		}
		auto& Director = *F.Director;
		int32 Forfeits = 0, Failures = 0, Cancellations = 0;
		auto Cancel = [&]()
		{
			++Cancellations;
			Director.StopRun();
			Director.StopRun();
		};
		const auto Notices = Director.OnEmptyBoardForfeit.AddLambda([&](FGuid) { ++Forfeits; });
		const auto Errors = Director.OnFailure.AddLambda([&]() { ++Failures; });
		const auto Entry = F.Battle->OnEntered.AddLambda(
			[&](AEGChessUnit&)
			{
				if (!bEmpty && !Cancellations)
				{
					Cancel();
				}
			});
		const auto Receipt = F.Battle->OnResolved.AddLambda(
			[&](const FEGRoundReceipt&)
			{
				if (bEmpty)
				{
					Cancel();
				}
			});
		TestFalse(TEXT("Cancelled combat cannot start"), Director.BeginCombat());
		Director.OnEmptyBoardForfeit.Remove(Notices);
		Director.OnFailure.Remove(Errors);
		F.Battle->OnEntered.Remove(Entry);
		F.Battle->OnResolved.Remove(Receipt);
		TestEqual(TEXT("Observed the intended callback"), Cancellations, 1);
		TestTrue(TEXT("No notice or failure for a retired receipt"), !Forfeits && !Failures);
		TestTrue(TEXT("Synchronous cleanup after listeners"),
				 Director.Phase() == EEGRunPhase::Inactive && !Director.Run() && !Director.IsCombatQueued() &&
					 !F.Battle->RoundId().IsValid() && F.Battle->Units().IsEmpty() &&
					 F.Battle->PreviewUnits().IsEmpty() && F.Economy->BoardUnits().IsEmpty() &&
					 Director.Results().IsEmpty());
		TestTrue(TEXT("Subsequent run starts normally"),
				 Director.BeginRun(*F.Campaign, 858, true) && Director.CanEditBoard());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGClockIdentityContract, "ElyGambit.Contract.Run.ClockIdentity",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGClockIdentityContract::RunTest(const FString&)
{
	FEGContractWorld F;
	if (!TestTrue(TEXT("First campaign"), F.Init(857)))
	{
		return false;
	}
	auto& Director = *F.Director;
	const auto Old = Director.RunId();
	bool bRestarted = false;
	const auto Restart = Director.OnClockChanged.AddLambda(
		[&](const FEGPhaseClockView&)
		{
			Director.StopRun();
			bRestarted = Director.BeginRun(*F.Campaign, 858, true);
		});
	Director.Tick(Director.Time().Remaining + .1f);
	Director.OnClockChanged.Remove(Restart);
	TestTrue(TEXT("Expiry belongs only to the original clock"),
			 bRestarted && Old != Director.RunId() && Director.CanEditBoard() && Director.Time().Remaining > 0.f &&
				 !F.Battle->RoundId().IsValid());

	if (!TestTrue(TEXT("Deploy the new party"), F.Deploy(F.Economy->Party().Records[0].Id, {3, 0})))
	{
		return false;
	}
	int32 Polls = 0;
	Director.CombatReadiness.BindLambda([&]() { return ++Polls == 2; });
	const auto Start = Director.OnClockChanged.AddLambda([&](const FEGPhaseClockView&) { Director.BeginCombat(); });
	Director.Tick(Director.Time().Remaining + .1f);
	Director.OnClockChanged.Remove(Start);
	TestTrue(TEXT("An expiring clock may queue exactly one combat"), Polls == 1 && Director.IsCombatQueued());
	Director.Tick(.01f);
	Director.CombatReadiness.Unbind();
	return TestTrue(TEXT("Next tick commits the queued combat once"),
					Polls == 2 && Director.Phase() == EEGRunPhase::Combat && F.Battle->Running());
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGTradeCancellationContract, "ElyGambit.Contract.Economy.CancelDuringNotification",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGTradeCancellationContract::RunTest(const FString&)
{
	for (bool bFormation : {false, true})
	{
		FEGContractWorld F;
		if (!TestTrue(TEXT("Campaign ready"), F.Init(857)))
		{
			return false;
		}

		auto& Director = *F.Director;
		auto& Economy = *F.Economy;
		const auto Run = Director.RunId();
		const auto Unit = Economy.Party().Records[0].Id;
		auto Order = Economy.NewOrder(bFormation ? EEGOrder::Deploy : EEGOrder::Refresh, Unit);
		Order.Cell = {3, 0};
		int32 Cancelled = 0, Changed = 0;
		auto Cancel = [&]()
		{
			++Cancelled;
			Director.StopRun();
			TestTrue(TEXT("Listener still sees the published transaction"),
					 Director.RunId() == Run && Director.Phase() == EEGRunPhase::Preparation &&
						 Economy.Revision() == Order.Revision + 1 && Economy.Wallet().PreparationStage == 1 &&
						 (!bFormation || IsValid(Economy.Unit(Unit))));
		};
		const auto Deployment = Economy.OnDeploymentChanged.AddLambda(
			[&]()
			{
				if (bFormation)
				{
					Cancel();
				}
			});
		const auto Notification = Economy.OnChanged.AddLambda(
			[&](int64, EEGOrder)
			{
				++Changed;
				if (!bFormation)
				{
					Cancel();
				}
			});

		// The order was committed before the listener requested retirement.
		TestTrue(TEXT("One successful commit"), Economy.Execute(Order) == EEGOrderResult::Success);
		Economy.OnDeploymentChanged.Remove(Deployment);
		Economy.OnChanged.Remove(Notification);
		TestEqual(TEXT("Listener cancelled once"), Cancelled, 1);
		TestEqual(TEXT("No second broadcast after cancellation"), Changed, bFormation ? 0 : 1);
		TestTrue(TEXT("Teardown follows the current broadcast"),
				 !Director.RunId().IsValid() && !Economy.Unit(Unit) && F.Battle->PreviewUnits().IsEmpty());
		TestTrue(TEXT("Next campaign accepts orders"),
				 Director.BeginRun(*F.Campaign, 858, true) && Director.CanEditBoard());
	}
	return true;
}
#endif
