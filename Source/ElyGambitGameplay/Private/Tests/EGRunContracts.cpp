#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/EGContractWorld.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGProgressionContract, "ElyGambit.Contract.Run.SevenStagesAndAtomicRetry",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGProgressionContract::RunTest(const FString&)
{
	FEGContractWorld F;
	if (!TestTrue(TEXT("Initial deployment"), F.Opening()))
	{
		return false;
	}
	auto& D = *F.Director;
	auto& E = *F.Economy;
	const auto RunId = D.RunId();
	const auto Originals = E.Party().Records;
	const auto OriginalAvatar = E.Unit(Originals[0].Id);
	const auto LockedShop = E.Wallet().Shop;
	TestTrue(TEXT("Shop lock"), E.Execute(E.NewOrder(EEGOrder::LockShop)) == EEGOrderResult::Success);
	int32 ExpectedGold = E.Wallet().Gold;
	int32 ExpectedCorruption = D.Corruption();
	int32 Rewards = 0;
	for (int32 Stage = 1; Stage <= 6; ++Stage)
	{
		TestEqual(TEXT("Stage advanced once"), D.Stage(), Stage);
		TestEqual(TEXT("Population follows table"), E.Wallet().Population, F.Campaign->Stage(Stage)->Population);
		TestTrue(TEXT("Shop lock survives advancement"), E.Wallet().Shop == LockedShop);
		const bool bWin = Stage != 3;
		if (!TestTrue(TEXT("Round published"), F.ResolveRound(bWin)))
		{
			return false;
		}
		const auto* Row = F.Campaign->Stage(Stage);
		ExpectedGold += Row->Income + D.Results().Last().TotalBonusGold();
		ExpectedCorruption = FMath::Max(0, ExpectedCorruption + (bWin ? -Row->CorruptionDelta : Row->CorruptionDelta));
		TestEqual(TEXT("One income receipt"), E.Wallet().Gold, ExpectedGold);
		TestEqual(TEXT("Corruption impact"), D.Corruption(), ExpectedCorruption);
		TestEqual(TEXT("One history record"), D.Results().Num(), Stage);
		TestTrue(TEXT("Same physical starter across rounds"), E.Unit(Originals[0].Id) == OriginalAvatar);
		if (!Row->bOfferSignet && !Row->bOfferRoute)
		{
			TestTrue(TEXT("No reward between ordinary stages"), D.CanEditBoard());
			continue;
		}
		auto Current = F.Rewards->Offer();
		if (!TestTrue(TEXT("Three unique choices"), Current.Ids.Num() == 3 && Current.Ids[0] != Current.Ids[1] &&
														Current.Ids[0] != Current.Ids[2] &&
														Current.Ids[1] != Current.Ids[2]))
		{
			return false;
		}
		TestFalse(TEXT("Unknown choice refused"), D.Choose(NAME_None, Current.Revision));
		TestFalse(TEXT("Stale click refused"), D.Choose(Current.Ids[0], Current.Revision - 1));
		if (Row->bOfferRoute)
		{
			break;
		}
		const FName Id = Current.Ids[0];
		const auto* Reward = F.Campaign->Reward(Id);
		if (!TestTrue(TEXT("Ordinary signet accepted"), !Current.bRoutes && D.Choose(Id, Current.Revision)))
		{
			return false;
		}
		if (Reward->Grant == EEGRunGrant::Currency)
		{
			ExpectedGold += Reward->GrantAmount;
		}
		TestFalse(TEXT("No second grant"), D.Choose(Id, Current.Revision));
		TestEqual(TEXT("Owned receipt"), F.Rewards->Read().Acquired.Num(), ++Rewards);
		TestEqual(TEXT("Grant once"), E.Wallet().Gold, ExpectedGold);
	}
	TestEqual(TEXT("Two ordinary signets"), Rewards, 2);
	const auto Check = D.Checkpoint();
	if (!TestTrue(TEXT("Complete pre-route snapshot"), D.ValidateCheckpoint(Check)))
	{
		return false;
	}
	auto Corrupted = Check;
	Corrupted.Inventory.Party.Records[1].Cell = Corrupted.Inventory.Party.Records[0].Cell;
	TestFalse(TEXT("Overlapping restored cells rejected"), D.ValidateCheckpoint(Corrupted));
	Corrupted = Check;
	Corrupted.RunId = FGuid::NewGuid();
	TestFalse(TEXT("Foreign run rejected"), D.ValidateCheckpoint(Corrupted));
	Corrupted = Check;
	Corrupted.Inventory.Wallet.Gold = -1;
	TestFalse(TEXT("Negative wallet rejected"), D.ValidateCheckpoint(Corrupted));
	Corrupted = Check;
	const FName Duplicate = Corrupted.Stigmata.Acquired[0];
	Corrupted.Stigmata.Acquired.Add(Duplicate);
	TestFalse(TEXT("Duplicate receipt rejected"), D.ValidateCheckpoint(Corrupted));
	Corrupted = Check;
	Corrupted.Stigmata.Acquired.Pop();
	TestFalse(TEXT("Incomplete signet ledger rejected"), D.ValidateCheckpoint(Corrupted));
	Corrupted = Check;
	++Corrupted.Stigmata.GoldEarned.FindOrAdd(Duplicate);
	TestFalse(TEXT("Duplicate payout rejected"), D.ValidateCheckpoint(Corrupted));
	Corrupted = Check;
	++Corrupted.Inventory.Wallet.BonusRefreshes;
	TestFalse(TEXT("Forged refresh allowance rejected"), D.ValidateCheckpoint(Corrupted));
	Corrupted = Check;
	Corrupted.Stigmata.RefreshSavings.Add(Duplicate, MAX_int32);
	TestFalse(TEXT("Excess savings rejected"), D.ValidateCheckpoint(Corrupted));
	Corrupted = Check;
	Corrupted.History[0].BonusGold.Add(Duplicate, 1);
	++Corrupted.Stigmata.GoldEarned.FindOrAdd(Duplicate);
	TestFalse(TEXT("Reward cannot trigger before claim"), D.ValidateCheckpoint(Corrupted));
	Corrupted = Check;
	++Corrupted.History[0].Gold;
	TestFalse(TEXT("Invalid income receipt rejected"), D.ValidateCheckpoint(Corrupted));
	Corrupted = Check;
	++Corrupted.History[0].CorruptionChange;
	--Corrupted.History[1].CorruptionChange;
	TestFalse(TEXT("Compensating receipt errors rejected"), D.ValidateCheckpoint(Corrupted));
	Corrupted = Check;
	Corrupted.Inventory.Party.Records[0].Location = static_cast<EEGLocation>(255);
	TestFalse(TEXT("Unknown inventory state rejected"), D.ValidateCheckpoint(Corrupted));
	Corrupted = Check;
	Corrupted.History[0].RewardContributions.Add(Duplicate, 2.f);
	TestFalse(TEXT("No signet contribution before its claim"), D.ValidateCheckpoint(Corrupted));
	Corrupted = Check;
	Corrupted.History.Last().RewardStats.FindOrAdd(Duplicate).Triggers = -1;
	TestFalse(TEXT("Impossible trigger counts rejected"), D.ValidateCheckpoint(Corrupted));
	Corrupted = Check;
	Corrupted.History[0].RewardContributions.Add(TEXT("UnitPassive"), -1.f);
	TestFalse(TEXT("Negative combat contribution rejected"), D.ValidateCheckpoint(Corrupted));
	Corrupted = Check;
	Corrupted.History[0].RewardContributions.Add(TEXT("UnitPassive"), 3.f);
	TestTrue(TEXT("Standalone unit credit remains valid"), D.ValidateCheckpoint(Corrupted));
	TestFalse(TEXT("Retry requires boss defeat"), D.RetryFinal());
	const int64 FirstRevision = F.Rewards->Offer().Revision;
	if (!TestTrue(TEXT("Fuse route"), D.Choose(TEXT("OriginFlower"), FirstRevision)))
	{
		return false;
	}
	if (!TestTrue(TEXT("Leaves one gift"), E.Party().Records.Num() == 1 && E.BoardUnits().IsEmpty()))
	{
		return false;
	}
	const auto Gift = E.Party().Records[0];
	TestEqual(TEXT("Fusion level from original entries"), Gift.Level, (Originals[0].Level + Originals[1].Level) * 2);
	TestTrue(TEXT("Final gift survives excess"), Gift.bOverflowProtected && E.SaleValue(Gift.Id) == 0);
	if (!TestTrue(TEXT("Deploy fusion and lose"), F.Deploy(Gift.Id, {3, 2}) && F.ResolveRound(false)))
	{
		return false;
	}
	TestTrue(TEXT("Final defeat"), D.Phase() == EEGRunPhase::Finished && !D.Won() && D.CanRetryFinal());
	int32 Observers = 0;
	const auto Delegate = D.OnPhaseChanged.AddLambda(
		[&](EEGRunPhase From, EEGRunPhase To)
		{
			if (From != EEGRunPhase::Finished || To != EEGRunPhase::Reward)
			{
				return;
			}
			++Observers;
			TestTrue(TEXT("Observer sees complete checkpoint"),
					 D.Stage() == 6 && F.Rewards->Read().Route.IsNone() && E.Wallet().Gold == ExpectedGold &&
						 E.Party().Find(Originals[0].Id) && !E.Party().Find(Gift.Id) && D.Results().Num() == 6);
			TestFalse(TEXT("Reentrant claim rejected"), D.Choose(TEXT("Unity"), F.Rewards->Offer().Revision));
		});
	ON_SCOPE_EXIT
	{
		D.OnPhaseChanged.Remove(Delegate);
	};
	if (!TestTrue(TEXT("Atomic retry"), D.RetryFinal()))
	{
		return false;
	}
	TestEqual(TEXT("One coherent restoration notification"), Observers, 1);
	TestFalse(TEXT("No retry twice"), D.RetryFinal());
	TestFalse(TEXT("A click from an earlier route is stale"), D.Choose(TEXT("Story"), FirstRevision));
	TestTrue(TEXT("RNG and order restored"),
			 Check.Inventory.Wallet.Random.GetCurrentSeed() == E.Wallet().Random.GetCurrentSeed() &&
				 Check.Inventory.Wallet.Shop == E.Wallet().Shop);
	if (!TestTrue(TEXT("Nine gifts route"), D.Choose(TEXT("Story"), F.Rewards->Offer().Revision)))
	{
		return false;
	}
	TestEqual(TEXT("Nine available gifts"), E.Party().HandCount(), 9);
	TestEqual(TEXT("Nine slots"), E.Wallet().Population, 9);
	if (!TestTrue(TEXT("Second defeat and retry"), F.ResolveRound(false) && D.RetryFinal()))
	{
		return false;
	}
	TestEqual(TEXT("Two distinct retries"), Observers, 2);
	TestEqual(TEXT("No duplicate hand"), E.Party().Records.Num(), Originals.Num());
	TestEqual(TEXT("No retained population buff"), E.Wallet().Population, Check.Inventory.Wallet.Population);
	TestEqual(TEXT("No retained level buff"), E.Party().LevelFloor, Check.Inventory.Party.LevelFloor);
	const int64 Last = F.Rewards->Offer().Revision;
	if (!TestTrue(TEXT("Unity then win"), D.Choose(TEXT("Unity"), Last) && F.ResolveRound(true)))
	{
		return false;
	}
	TestEqual(TEXT("Exactly seven retained results"), D.Results().Num(), 7);
	TestTrue(TEXT("Win without reusing failed rewards"),
			 D.Won() && D.RunId() == RunId && F.Rewards->Read().Route == TEXT("Unity"));
	TestFalse(TEXT("Victory cannot retry checkpoint"), D.RetryFinal());
	TestFalse(TEXT("Replayed route rejected after victory"), D.Choose(TEXT("Unity"), Last));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGClockContract, "ElyGambit.Contract.Run.PhaseClockAndIntroToken",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGClockContract::RunTest(const FString&)
{
	FEGContractWorld F;
	if (!TestTrue(TEXT("World ready"), F.Init(857, nullptr, false)))
	{
		return false;
	}
	FGuid Token;
	auto& D = *F.Director;
	const auto Handle = D.OnOpeningRequested.AddLambda([&](FGuid Id) { Token = Id; });
	if (!TestTrue(TEXT("Opening token delivered"), D.BeginRun(*F.Campaign, 857, true) && Token == D.RunId()))
	{
		return false;
	}
	D.OnOpeningRequested.Remove(Handle);
	D.Tick(120.f);
	TestTrue(TEXT("Intro does not spend preparation time"), D.Phase() == EEGRunPhase::Opening && !D.CanEditBoard());
	TestFalse(TEXT("Wrong run token"), D.FinishOpening(FGuid::NewGuid()));
	TestTrue(TEXT("Consume correct token"), D.FinishOpening(Token));
	TestFalse(TEXT("No double start"), D.FinishOpening(Token));
	const auto& Rules = EGGameData::Balance();
	if (!TestTrue(TEXT("Deploy starter"), F.Deploy(F.Economy->Party().Records[0].Id, {3, 0})))
	{
		return false;
	}
	for (int32 Index = 1; Index <= UEGRunDataAsset::StageCount; ++Index)
	{
		TestEqual(TEXT("Campaign preparation duration"), F.Campaign->Stage(Index)->PreparationSeconds, 90);
	}
	D.Tick(F.Campaign->Stage(1)->PreparationSeconds + .1f);
	TestTrue(TEXT("Timeout starts ready party"), F.Battle->Running());
	const float OriginalRate = F.World->GetWorldSettings()->TimeDilation;
	D.Tick(F.Campaign->Stage(1)->Seconds + .01f);
	TestTrue(TEXT("Overtime speeds up combat"), D.Time().bOvertime && D.Time().Speed == Rules.OvertimeSpeed);
	D.Tick(Rules.OvertimeRealSeconds * Rules.OvertimeSpeed + .2f);
	TestTrue(TEXT("Overtime settlement"), D.Phase() == EEGRunPhase::Settlement);
	TestEqual(TEXT("Restore time dilation"), F.World->GetWorldSettings()->TimeDilation, OriginalRate);
	D.Tick(Rules.SettlementRealSeconds + .01f);
	TestTrue(TEXT("Recovery is separate from the four beats"), D.Phase() == EEGRunPhase::Settlement &&
			 !D.Settlement().bFinalElimination && D.SettlementElapsed() >= Rules.SettlementRealSeconds);
	D.Tick(Rules.CombatResolveHoldSeconds);
	TestTrue(TEXT("Automatic next stage"), D.CanEditBoard() && D.Stage() == 2);
	FEGRunPhaseClock Clock;
	Clock.Reset(EEGRunPhase::Combat, *F.Campaign->Stage(7), Rules);
	TestFalse(TEXT("Boss does not expire"), Clock.Advance(500.f));
	TestTrue(TEXT("Boss enrages without countdown"), Clock.View().bOvertime && !Clock.View().bHasCountdown);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGEncounterContract, "ElyGambit.Contract.Run.EnemyPlansAndCancellation",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGEncounterContract::RunTest(const FString&)
{
	FEGContractWorld F;
	if (!TestTrue(TEXT("Production party"), F.Opening()))
	{
		return false;
	}
	const auto& Party = F.Economy->Party();
	FRandomStream Random(33);
	TArray<FEGUnitSpec> Units;
	for (auto Pair : {TPair<int32, int32>(0, 2), TPair<int32, int32>(50, 3), TPair<int32, int32>(90, 4)})
	{
		TestTrue(TEXT("Corruption plan"), F.Battle->PlanEncounter(*F.Campaign, 1, Pair.Key, Party, Random, Units));
		TestEqual(TEXT("Correct number of enemies"), Units.Num(), Pair.Value);
	}
	TestTrue(TEXT("Two elite copies"), F.Battle->PlanEncounter(*F.Campaign, 6, 50, Party, Random, Units));
	TSet<FGameplayTag> Copies;
	for (auto& Spec : Units)
	{
		if (Spec.bEliteCopy && Spec.Part == INDEX_NONE)
		{
			Copies.Add(Spec.Definition->HeroTag);
			TestTrue(TEXT("Scaled elite stat block"),
					 Spec.Level >= 6 && Spec.Stats.MaxHealth > Spec.Definition->EvaluateStats(Spec.Level).MaxHealth);
		}
	}
	TestEqual(TEXT("Distinct eligible targets without replacement"), Copies.Num(), 2);
	TWeakObjectPtr<AEGChessUnit> Old = F.Economy->BoardUnits()[0];
	const FGuid Previous = F.Director->RunId();
	TestTrue(TEXT("Cancel active round"), F.Director->BeginCombat());
	F.Director->StopRun();
	TestTrue(TEXT("No active agents or pawn references"),
			 F.Nav->AgentCount() == 0 && !Old.IsValid() && !F.Battle->Running() && F.Economy->BoardUnits().Num() == 0);
	auto* Loader = F.World->GetSubsystem<UEGRunResourceSubsystem>();
	TestFalse(TEXT("World pins released"), Loader->IsReady());
	TestTrue(TEXT("Fresh run after cancellation"), F.Director->BeginRun(*F.Campaign, 987, true));
	TestTrue(TEXT("New identity, no stale grants"),
			 F.Director->RunId() != Previous && F.Economy->Party().HandCount() == 2 &&
				 F.Rewards->Read().Acquired.IsEmpty() && F.Director->Results().IsEmpty());
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGEmptyDefeatTest, "ElyGambit.Contract.Run.EmptyDefeat",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGEmptyDefeatTest::RunTest(const FString&)
{
	for (bool bTimeout : {false, true})
	{
		FEGContractWorld F;
		if (!TestTrue(TEXT("Empty world"), F.Init(857, nullptr, false)))
		{
			return false;
		}
		auto& D = *F.Director;
		if (!TestTrue(TEXT("Empty opening"), D.BeginRun(*F.Campaign, 857, true) && D.CanEditBoard() &&
												 F.Economy->Party().Count(EEGLocation::Board) == 0))
		{
			return false;
		}
		int32 Events = 0;
		FGuid Observed;
		const auto Handle = D.OnEmptyBoardForfeit.AddLambda(
			[&](FGuid Id)
			{
				++Events;
				Observed = Id;
			});
		const int32 Gold = F.Economy->Wallet().Gold;
		const auto* Row = F.Campaign->Stage(1);
		const int32 Before = D.Corruption();
		if (bTimeout)
		{
			D.Tick(EGGameData::Balance().PreparationRealSeconds + .01f);
		}
		else
		{
			TestTrue(TEXT("Manual empty start"), D.BeginCombat());
		}
		D.OnEmptyBoardForfeit.Remove(Handle);
		const auto Receipt = D.Settlement();
		TestTrue(TEXT("Single explicit defeat"), Events == 1 && Observed.IsValid() && Receipt.RoundId == Observed &&
													 F.Battle->RoundId() == Observed && !F.Battle->Running() &&
													 Receipt.bEmptyBoard && !Receipt.bWon && Receipt.Stage == 1 &&
													 D.Phase() == EEGRunPhase::Settlement && !D.CanEditBoard());
		TestFalse(TEXT("Foreign round rejected"), D.FinishSettlement(FGuid::NewGuid()));
		D.Tick(EGGameData::Balance().SettlementRealSeconds + .01f);
		TestTrue(TEXT("Empty loss held without a fabricated final blow"),
				 D.Phase() == EEGRunPhase::Settlement && !Receipt.bFinalElimination && D.Results().IsEmpty() &&
				 D.Corruption() == Before && D.ProjectedCorruption() == Before + Row->CorruptionDelta);
		D.Tick(EGGameData::Balance().CombatResolveHoldSeconds);
		TestTrue(TEXT("Advance, no reset"), D.CanEditBoard() && D.Stage() == 2 && D.Results().Num() == 1);
		TestEqual(TEXT("Loss corruption"), D.Corruption(), Before + Row->CorruptionDelta);
		TestEqual(TEXT("Income paid"), F.Economy->Wallet().Gold, Gold + Row->Income);
		TestFalse(TEXT("No second payout"), D.FinishSettlement(Observed));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGEmptyCheckpointTest, "ElyGambit.Contract.Run.EmptyCheckpoint",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGEmptyCheckpointTest::RunTest(const FString&)
{
	FEGContractWorld F;
	if (!TestTrue(TEXT("Initial deployment"), F.Opening()))
	{
		return false;
	}
	auto& D = *F.Director;
	auto& E = *F.Economy;
	for (int32 Stage = 1; Stage <= 5; ++Stage)
	{
		if (!TestTrue(TEXT("Advance"), F.ResolveRound(true)))
		{
			return false;
		}
		if (D.Phase() == EEGRunPhase::Reward)
		{
			const auto Offer = F.Rewards->Offer();
			if (!TestTrue(TEXT("Select signet"), !Offer.Ids.IsEmpty() && D.Choose(Offer.Ids[0], Offer.Revision)))
			{
				return false;
			}
		}
	}
	const auto Roster = E.Party().Records;
	for (const auto& Entry : Roster)
	{
		if (Entry.IsDeployed())
		{
			TestTrue(TEXT("Empty the board"),
					 E.Execute(E.NewOrder(EEGOrder::Withdraw, Entry.Id)) == EEGOrderResult::Success);
		}
	}
	if (!TestTrue(TEXT("Empty sixth round still offers routes"),
				  D.Stage() == 6 && D.BeginCombat() && D.Settlement().bEmptyBoard &&
					  D.FinishSettlement(D.Settlement().RoundId) && F.Rewards->Offer().bRoutes))
	{
		return false;
	}
	for (FName Route : {FName(TEXT("Unity")), FName(TEXT("Story"))})
	{
		const auto Revision = F.Rewards->Offer().Revision;
		TestFalse(TEXT("No fusion without deployed material"), D.Choose(TEXT("OriginFlower"), Revision));
		if (!TestTrue(TEXT("Other routes remain available"), D.Choose(Route, Revision) && D.Stage() == 7) ||
			!TestTrue(TEXT("Empty boss loss"), D.BeginCombat() && D.Settlement().bEmptyBoard &&
												   D.FinishSettlement(D.Settlement().RoundId) && !D.Won()) ||
			!TestTrue(TEXT("Can restore empty sixth stage"), D.CanRetryFinal() && D.RetryFinal()))
		{
			return false;
		}
	}
	TestTrue(TEXT("Retry restores authentic empty checkpoint"),
			 D.Stage() == 6 && D.Results().Num() == 6 && D.Results().Last().bEmptyBoard && E.BoardUnits().IsEmpty() &&
				 F.Rewards->Offer().bRoutes);
	return true;
}
#endif
