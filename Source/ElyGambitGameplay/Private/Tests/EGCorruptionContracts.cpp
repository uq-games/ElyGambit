#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/EGContractWorld.h"
#include "Algo/Count.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGPressureContract, "ElyGambit.Contract.Run.CorruptionStatsAndEncounters",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGPressureContract::RunTest(const FString&)
{
	FEGContractWorld F;
	if (!TestTrue(TEXT("Production pressure table"), F.Opening()))
	{
		return false;
	}
	const auto& B = EGGameData::Balance();
	FString Error;
	if (!TestTrue(TEXT("Tiers validate"), B.Validate(Error)) ||
		!TestEqual(TEXT("Active nodes"), B.CorruptionTiers.Num(), 6))
	{
		return false;
	}
	auto Invalid = B;
	Invalid.CorruptionTiers[1].StartAt = 0;
	TestFalse(TEXT("Reject duplicate nodes"), Invalid.Validate(Error));
	Invalid = B;
	Invalid.CorruptionTiers[0].HealthPct = -100;
	TestFalse(TEXT("Reject zero base health"), Invalid.Validate(Error));
	Invalid = B;
	Invalid.CorruptionTiers.RemoveAt(B.CorruptionTierIndex(B.HighCorruption + 1));
	TestFalse(TEXT("Require the shop threshold to have a matching point"), Invalid.Validate(Error));

	const auto& Opening = B.CorruptionTiers[B.CorruptionTierIndex(F.Director->Corruption())];
	TestTrue(TEXT("Initial state gives a real attack, defense and health advantage"),
			 Opening.AttackPct > 0 && Opening.DefensePct > 0 && Opening.HealthPct > 0);
	for (const int32 Value : {0, 19, 20, 39, 40, 50, 54, 55, 70, 71, 89, 90, 199})
	{
		FRandomStream Seed(95);
		const int32 Index = B.CorruptionTierIndex(Value);
		if (!TestTrue(TEXT("Tier located"), B.CorruptionTiers.IsValidIndex(Index))) return false;
		const auto& Tier = B.CorruptionTiers[Index];
		TestTrue(TEXT("Last inclusive lower bound"),
				 Tier.StartAt <= Value && (!B.CorruptionTiers.IsValidIndex(Index + 1) ||
										  B.CorruptionTiers[Index + 1].StartAt > Value));
		for (int32 Stage = 1; Stage <= UEGRunDataAsset::StageCount; ++Stage)
		{
			TArray<FEGUnitSpec> Units;
			if (!TestTrue(TEXT("All stages have viable plans"),
						 F.Battle->PlanEncounter(*F.Campaign, Stage, Value, F.Economy->Party(), Seed, Units)))
			{
				return false;
			}
			const auto* Row = F.Campaign->Stage(Stage);
			const auto* Formation = F.Campaign->Formation(Stage);
			const int32 Delta = Row->Encounter == EEGEncounterType::Boss ? 0 : Value < 40 ? -1 : Value > 70 ? 1 : 0;
			const int32 Roots = int32(Algo::CountIf(Units, [](const auto& Spec) { return !Spec.OwnerId.IsValid(); }));
			TestEqual(TEXT("Reinforcements exclude devices and never duplicate the boss"),
					  Roots, Formation->Enemies.Num() + Delta);
			if (Delta > 0)
			{
				TestTrue(TEXT("Extra cell and pawn match this stage"),
						 Units.ContainsByPredicate([&](const auto& U) {
							 return U.Cell == Formation->Extra.Cell &&
									U.Definition == F.Campaign->Enemies.FindRef(Formation->Extra.Pawn);
						 }));
			}
			for (const auto& U : Units)
			{
				const auto Base = U.OwnerId.IsValid() ? U.Definition->EvaluateStats(U.Level) :
					U.Definition->EvaluateStats(U.Level, U.bEliteCopy ? Row->CopyHealthScale : Row->HealthScale,
												U.bEliteCopy ? Row->CopyAttackScale : Row->AttackScale);
				TestTrue(TEXT("No cumulative scaling across previews, copies, devices or boss"),
						 FMath::IsNearlyEqual(U.Stats.AttackPower, Base.AttackPower * (100 + Tier.AttackPct) / 100.f, .002f) &&
						 FMath::IsNearlyEqual(U.Stats.Defense, Base.Defense * (100 + Tier.DefensePct) / 100.f, .002f) &&
						 FMath::IsNearlyEqual(U.Stats.MaxHealth, Base.MaxHealth * (100 + Tier.HealthPct) / 100.f, .05f));
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGPollutionContract, "ElyGambit.Contract.Run.PollutionLockBuyAndCleanse",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGPollutionContract::RunTest(const FString&)
{
	FEGContractWorld F;
	if (!TestTrue(TEXT("Production deployment"), F.Opening())) return false;
	auto& D = *F.Director;
	auto& Trade = *F.Economy;
	if (!TestTrue(TEXT("Keep the original stock"), Trade.Execute(Trade.NewOrder(EEGOrder::LockShop)) ==
							  EEGOrderResult::Success)) return false;
	const auto OpeningStock = Trade.Wallet().Shop;
	const int32 InitialRoll = Trade.Wallet().PollutionRandom.GetCurrentSeed();
	auto Advance = [&](bool bWon)
	{
		if (!F.ResolveRound(bWon)) return false;
		if (D.Phase() != EEGRunPhase::Reward) return true;
		const auto Offer = F.Rewards->Offer();
		// Keep the deployed roster at the route choice so the boss fight can be conceded.
		return !Offer.Ids.IsEmpty() && D.Choose(D.Stage() == 6 ? FName(TEXT("Unity")) : Offer.Ids[0], Offer.Revision);
	};
	for (int32 I = 1; I <= 4; ++I)
	{
		TestEqual(TEXT("Safe through 70 at fourth prep"), Trade.PollutedSlot(), INDEX_NONE);
		if (!TestTrue(TEXT("Advance by normal settlement"), Advance(false))) return false;
	}
	if (!TestTrue(TEXT("Crossing the threshold cannot overwrite an already locked shop"),
				 D.Corruption() == 80 && Trade.Wallet().Shop == OpeningStock && Trade.PollutedSlot() == INDEX_NONE &&
				 Trade.Wallet().PollutionRandom.GetCurrentSeed() == InitialRoll)) return false;
	// Production roll sequence from fixture seed 110500. A clean outcome at
	// high pressure and a later hit are both required.
	int32 Rolls = 0;
	while (Trade.PollutedSlot() == INDEX_NONE && Rolls < 12)
	{
		auto Refresh = Trade.NewOrder(EEGOrder::Refresh);
		const int32 Stream = Trade.Wallet().PollutionRandom.GetCurrentSeed();
		if (!TestTrue(TEXT("Preview, including repeated price checks, cannot roll"),
					 Trade.Preview(Refresh) == EEGOrderResult::Success &&
					 Trade.Preview(Refresh) == EEGOrderResult::Success &&
					 Trade.Wallet().PollutionRandom.GetCurrentSeed() == Stream)) return false;
		if (!TestTrue(TEXT("Refresh draws new stock"), Trade.Execute(Refresh) == EEGOrderResult::Success)) return false;
		++Rolls;
	}
	const auto Stock = Trade.Wallet().Shop;
	const int32 Blocked = Trade.PollutedSlot();
	const int32 ChanceSeed = Trade.Wallet().PollutionRandom.GetCurrentSeed();
	if (!TestTrue(TEXT("Clean rolls precede the first blocked slot"),
				 Rolls == 7 && D.Corruption() == 80 && Trade.Wallet().bShopLocked && Stock.IsValidIndex(Blocked) &&
				 !Trade.ShopCard(Blocked))) return false;
	const int32 Seed = Trade.Wallet().Random.GetCurrentSeed();
	const int32 Gold = Trade.Wallet().Gold;
	const int32 Owned = Trade.Party().Records.Num();
	const int64 Revision = Trade.Revision();
	for (const auto Action : {EEGOrder::Buy, EEGOrder::BuyAndDeploy})
	{
		auto Buy = Trade.NewOrder(Action);
		Buy.Slot = Blocked;
		Buy.Cell = FIntPoint(1, 0);
		TestTrue(TEXT("Reject both preview and commit without leaking a merge target"),
				 !Trade.MergeTarget(Buy) && Trade.Preview(Buy) == EEGOrderResult::Contaminated &&
				 Trade.Execute(Buy) == EEGOrderResult::Contaminated);
	}
	TestTrue(TEXT("Rejection is atomic"),
			 Trade.Revision() == Revision && Trade.Wallet().Shop == Stock && Trade.Wallet().Gold == Gold &&
			 Trade.Party().Records.Num() == Owned && Trade.Wallet().Random.GetCurrentSeed() == Seed &&
			 Trade.Wallet().PollutionRandom.GetCurrentSeed() == ChanceSeed);
	for (int32 I = 0; I < Stock.Num(); ++I)
	{
		TestTrue(TEXT("The other stock still resolves normally"),
				 I == Blocked || Trade.ShopCard(I) == Trade.Party().Resolve(Stock[I]));
	}
	if (!TestTrue(TEXT("Win purifies locked slot"), Advance(true))) return false;
	TestTrue(TEXT("No lost offer or shop RNG after purification"),
			 D.Corruption() == 65 && Trade.PollutedSlot() == INDEX_NONE && Trade.Wallet().Shop == Stock &&
			 Trade.Wallet().Random.GetCurrentSeed() == Seed &&
			 Trade.ShopCard(Blocked) == Trade.Party().Resolve(Stock[Blocked]));
	if (!TestTrue(TEXT("Return to 80"), Advance(false))) return false;
	TestTrue(TEXT("Purified stock stays clean after a second increase"),
			 D.Corruption() == 80 && Trade.PollutedSlot() == INDEX_NONE && Trade.Wallet().Shop == Stock &&
			 Trade.Wallet().PollutionRandom.GetCurrentSeed() == ChanceSeed);
	auto Stale = Trade.NewOrder(EEGOrder::Buy);
	Stale.Slot = Blocked;
	if (!TestTrue(TEXT("Permitted refresh"), Trade.Execute(Trade.NewOrder(EEGOrder::Refresh)) == EEGOrderResult::Success))
		return false;
	TestTrue(TEXT("A reroll rejects stale releases even when the rolled shop is clean"),
			 Trade.Execute(Stale) == EEGOrderResult::Stale && Trade.PollutedSlot() == INDEX_NONE);
	const auto Rerolled = Trade.Wallet();
	if (!TestTrue(TEXT("Deployed boss roster"), !Trade.BoardUnits().IsEmpty()) ||
		!TestTrue(TEXT("Boss defeat"), F.ResolveRound(false)) ||
		!TestTrue(TEXT("Retry after defeat"), D.CanRetryFinal() && D.RetryFinal()))
	{
		return false;
	}
	TestTrue(TEXT("The checkpoint restores both streams and its original locked stock"),
			 Trade.PollutedSlot() == INDEX_NONE && Trade.Wallet().Shop == Stock &&
			 Trade.Wallet().Random.GetCurrentSeed() == Seed &&
			 Trade.Wallet().PollutionRandom.GetCurrentSeed() == ChanceSeed);
	const auto Choice = F.Rewards->Offer();
	if (!TestTrue(TEXT("Replay the same refresh"), D.Choose(TEXT("Unity"), Choice.Revision) &&
				 Trade.Execute(Trade.NewOrder(EEGOrder::Refresh)) == EEGOrderResult::Success)) return false;
	TestTrue(TEXT("No retry reroll advantage"),
			 Trade.Wallet().Shop == Rerolled.Shop && Trade.PollutedSlot() == Rerolled.ContaminatedSlot &&
			 Trade.Wallet().Random.GetCurrentSeed() == Rerolled.Random.GetCurrentSeed() &&
			 Trade.Wallet().PollutionRandom.GetCurrentSeed() == Rerolled.PollutionRandom.GetCurrentSeed());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGBlockedCheckpoint, "ElyGambit.Contract.Run.PollutedCheckpointAndReroll",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FEGBlockedCheckpoint::RunTest(const FString&)
{
	FEGContractWorld F;
	if (!TestTrue(TEXT("Production deployment"), F.Opening())) return false;
	auto& D = *F.Director;
	auto& E = *F.Economy;
	auto Submit = [&](EEGOrder Order) { return E.Execute(E.NewOrder(Order)) == EEGOrderResult::Success; };
	if (!Submit(EEGOrder::LockShop)) return false;
	for (int32 I = 1; I <= 6; ++I)
	{
		if (I == 5)
		{
			for (int32 J = 0; J < 7; ++J)
			{
				if (!TestTrue(TEXT("Earned reroll"), Submit(EEGOrder::Refresh))) return false;
			}
			if (!TestTrue(TEXT("High shop rolled one intruder"), E.PollutedSlot() != INDEX_NONE)) return false;
		}
		if (!TestTrue(TEXT("Lose to raise pressure"), F.ResolveRound(false))) return false;
		if (I < 6 && D.Phase() == EEGRunPhase::Reward)
		{
			const auto Offer = F.Rewards->Offer();
			if (!TestTrue(TEXT("Award through production flow"),
						 !Offer.Ids.IsEmpty() && D.Choose(Offer.Ids[0], Offer.Revision))) return false;
		}
	}
	const auto Locked = E.Wallet();
	const int32 Index = E.PollutedSlot();
	auto Routes = F.Rewards->Offer();
	if (!TestTrue(TEXT("An already blocked lock persists through the change of tier"),
				 D.Corruption() == 110 && Index != INDEX_NONE && D.Choose(TEXT("Unity"), Routes.Revision) &&
				 E.PollutedSlot() == Index)) return false;
	auto Buy = E.NewOrder(EEGOrder::Buy);
	Buy.Slot = Index;
	if (!TestTrue(TEXT("Refresh can clear the blocked offer in the highest tier"),
				 Submit(EEGOrder::Refresh) && E.PollutedSlot() == INDEX_NONE && E.ShopCard(Index) &&
				 E.Execute(Buy) == EEGOrderResult::Stale)) return false;
	if (!TestTrue(TEXT("Return to a polluted checkpoint"), F.ResolveRound(false) && D.CanRetryFinal() && D.RetryFinal()))
		return false;
	TestTrue(TEXT("Retry restores the same blocked offer from the stage-six checkpoint"),
			 E.PollutedSlot() == Index && !E.ShopCard(Index) && E.Wallet().Shop == Locked.Shop &&
			 E.Wallet().Random.GetCurrentSeed() == Locked.Random.GetCurrentSeed() &&
			 E.Wallet().PollutionRandom.GetCurrentSeed() == Locked.PollutionRandom.GetCurrentSeed());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGPollutionOdds, "ElyGambit.Contract.Run.PollutionProbabilityPerShop",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FEGPollutionOdds::RunTest(const FString&)
{
	FEGContractWorld F;
	if (!TestTrue(TEXT("Production economy"), F.Opening())) return false;
	const auto& B = EGGameData::Balance();
	FString Why;
	for (int32 Value : {0, 20, 39, 40, 50, 55, 70, 71, 80, 89, 90, 110, 199})
	{
		TestEqual(TEXT("Whole-shop percent"), B.PollutionChance(Value), Value <= 70 ? 0 : Value < 90 ? 10 : 20);
	}
	for (int32 Bad : {-1, 21, 100})
	{
		auto Invalid = B;
		Invalid.CorruptionTiers.Last().PollutionChancePct = Bad;
		TestFalse(TEXT("Configuration enforces probability limits"), Invalid.Validate(Why));
		TestTrue(TEXT("Runtime ceiling survives a stale configuration"), Invalid.PollutionChance(110) <= 20);
	}
	auto Invalid = B;
	Invalid.CorruptionTiers[0].PollutionChancePct = 1;
	TestFalse(TEXT("No contamination below the threshold"), Invalid.Validate(Why));
	auto StageFour = F.Economy->Snapshot();
	for (int32 Stage = 2; Stage <= 4; ++Stage)
	{
		if (!TestTrue(TEXT("Sequential stage planning before the sample"),
					  UEGEconomySubsystem::PlanStage(*F.Campaign, Stage, 50, StageFour))) return false;
	}
	if (!TestFalse(TEXT("Unlocked shop for whole-stock trials"), StageFour.Wallet.bShopLocked)) return false;
	constexpr int32 Samples = 20000;
	for (int32 Value : {70, 71, 89, 90, 199})
	{
		auto Basket = StageFour;
		auto Control = StageFour;
		TArray<int32> Slots;
		Slots.Init(0, B.ShopSlots);
		int32 Hits = 0;
		for (int32 I = 0; I < Samples; ++I)
		{
			// Each trial starts with the same valid fourth-stage inventory. Only the
			// streams advance. PlanStage must still validate the predecessor.
			auto Next = StageFour;
			auto Baseline = StageFour;
			Next.Wallet.Random = Basket.Wallet.Random;
			Next.Wallet.PollutionRandom = Basket.Wallet.PollutionRandom;
			Baseline.Wallet.Random = Control.Wallet.Random;
			Baseline.Wallet.PollutionRandom = Control.Wallet.PollutionRandom;
			if (!UEGEconomySubsystem::PlanStage(*F.Campaign, 5, Value, Next) ||
				!UEGEconomySubsystem::PlanStage(*F.Campaign, 5, 50, Baseline))
			{
				AddError(FString::Printf(TEXT("Stage planning rejected at %d roll %d"), Value, I));
				return false;
			}
			Basket = MoveTemp(Next);
			Control = MoveTemp(Baseline);
			if (Basket.Wallet.StockGeneration != StageFour.Wallet.StockGeneration + 1 ||
				Control.Wallet.StockGeneration != Basket.Wallet.StockGeneration ||
				Control.Wallet.PollutionRandom.GetCurrentSeed() != StageFour.Wallet.PollutionRandom.GetCurrentSeed() ||
				Control.Wallet.Shop != Basket.Wallet.Shop || Control.Wallet.ContaminatedSlot != INDEX_NONE ||
				Basket.Wallet.Random.GetCurrentSeed() != Control.Wallet.Random.GetCurrentSeed())
			{
				AddError(TEXT("Risk must not change ordinary stock or advance the hero stream"));
				return false;
			}
			const int32 Slot = Basket.Wallet.ContaminatedSlot;
			if (Slot != INDEX_NONE)
			{
				if (!Slots.IsValidIndex(Slot) || !Basket.Wallet.Shop[Slot]) return false;
				++Hits;
				++Slots[Slot];
			}
		}
		const int32 Percent = B.PollutionChance(Value);
		const double Observed = Hits * 100. / Samples;
		UE_LOG(LogTemp, Display, TEXT("EG shop risk level=%d target=%d rolls=%d hits=%d pct=%.3f slots=%s"),
			   Value, Percent, Samples, Hits, Observed, *FString::JoinBy(Slots, TEXT(","),
				   [](int32 N) { return FString::FromInt(N); }));
		TestTrue(TEXT("Fixed-seed sample is consistent with a single trial per refresh"),
				 Percent ? FMath::Abs(Observed - Percent) < 1. : Hits == 0);
		for (int32 N : Slots) TestTrue(TEXT("All slots reachable"), Percent ? N > 0 : N == 0);
	}
	return true;
}
#endif
