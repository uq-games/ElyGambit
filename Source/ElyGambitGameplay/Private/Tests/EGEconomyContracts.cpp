#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/EGContractWorld.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGCombatTrade, "ElyGambit.Contract.Economy.CombatTrade",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGCombatTrade::RunTest(const FString&)
{
	FEGContractWorld F;
	if (!TestTrue(TEXT("Start fight"), F.Opening() && F.Director->BeginCombat()))
	{
		return false;
	}
	auto& E = *F.Economy;
	const auto Id = E.Party().Records[0].Id;
	auto* Body = E.Unit(Id);
	const auto Round = F.Battle->RoundId();
	TestTrue(TEXT("Trade only"), F.Director->CanTradeShop() && !F.Director->CanEditBoard());
	for (auto Action : {EEGOrder::Move, EEGOrder::BuyAndDeploy, EEGOrder::Withdraw, EEGOrder::Deploy, EEGOrder::Sell})
	{
		TestTrue(TEXT("Board locked"), E.Execute(E.NewOrder(Action, Id)) == EEGOrderResult::WrongPhase);
	}
	for (auto Action : {EEGOrder::LockShop, EEGOrder::Refresh, EEGOrder::LockShop})
	{
		TestTrue(TEXT("Shop available"), E.Execute(E.NewOrder(Action)) == EEGOrderResult::Success);
	}
	auto Buy = E.NewOrder(EEGOrder::Buy);
	Buy.Slot = 0;
	if (!TestTrue(TEXT("Buy into hand"), E.Execute(Buy) == EEGOrderResult::Success))
	{
		return false;
	}
	const FGuid Extra = E.Party().Records.Last().Id;
	TestTrue(TEXT("No combat promotion"), !E.Party().Find(Extra)->IsDeployed());
	auto Merge = E.NewOrder(EEGOrder::Merge, Extra);
	Merge.Target = Id;
	TestTrue(TEXT("No hand merge into active soldier"), E.Execute(Merge) == EEGOrderResult::WrongPhase);
	TestTrue(TEXT("Hand sale"), E.Execute(E.NewOrder(EEGOrder::Sell, Extra)) == EEGOrderResult::Success);
	TestTrue(TEXT("Actor and round preserved"), Body && E.Unit(Id) == Body && Body->Round() == Round && Body->IsFighting());
	return F.Director->Concede();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGOrderContract, "ElyGambit.Contract.Economy.AtomicOrders",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGOrderContract::RunTest(const FString&)
{
	FEGContractWorld F;
	if (!TestTrue(TEXT("Local campaign ready"), F.Init()))
	{
		return false;
	}
	auto& E = *F.Economy;
	const auto Initial = E.Snapshot();
	TestEqual(TEXT("Opening gold"), Initial.Wallet.Gold, F.Campaign->StartingGold);
	TestEqual(TEXT("Two opening gifts"), Initial.Party.HandCount(), 2);
	TestEqual(TEXT("No board yet"), F.Nav->AgentCount(), 0);
	TestTrue(TEXT("Trades allowed with an empty formation"), F.Director->CanEditBoard());
	const auto Free = E.RefreshCost();
	TestEqual(TEXT("One free refresh"), Free, 0);
	const auto Start = E.NewOrder(EEGOrder::Refresh);
	int32 Calls = 0;
	EEGOrderResult Nested = EEGOrderResult::Success;
	const auto Handle = E.OnChanged.AddLambda(
		[&](int64 Revision, EEGOrder)
		{
			++Calls;
			TestEqual(TEXT("Listener sees committed state"), Revision, E.Revision());
			Nested = E.Execute(E.NewOrder(EEGOrder::Refresh));
		});
	TestTrue(TEXT("Roll accepted"), E.Execute(Start) == EEGOrderResult::Success);
	TestTrue(TEXT("No reentrant write"), Nested == EEGOrderResult::Busy);
	TestEqual(TEXT("Single transaction notification"), Calls, 1);
	TestEqual(TEXT("First free"), E.Wallet().Gold, Initial.Wallet.Gold);
	TestTrue(TEXT("Stale drag blocked"), E.Execute(Start) == EEGOrderResult::Stale);
	TestEqual(TEXT("No phantom notification"), Calls, 1);
	const int32 CurrentSeed = E.Wallet().Random.GetCurrentSeed();
	const auto Offers = E.Wallet().Shop;
	const auto Preview = E.NewOrder(EEGOrder::Refresh);
	TestTrue(TEXT("Refresh preview is legal"), E.Preview(Preview) == EEGOrderResult::Success);
	TestTrue(TEXT("Preview does not consume RNG or replace offers"),
			 E.Wallet().Random.GetCurrentSeed() == CurrentSeed && E.Wallet().Shop == Offers &&
				 E.Revision() == Preview.Revision);
	TestEqual(TEXT("Subsequent refresh fee"), E.RefreshCost(), EGGameData::Balance().RefreshCost);
	TestTrue(TEXT("Paid roll"), E.Execute(E.NewOrder(EEGOrder::Refresh)) == EEGOrderResult::Success);
	TestEqual(TEXT("One fee deducted"), E.Wallet().Gold, Initial.Wallet.Gold - EGGameData::Balance().RefreshCost);
	E.OnChanged.Remove(Handle);

	auto Order = E.NewOrder(EEGOrder::BuyAndDeploy);
	Order.Slot = 0;
	Order.Cell = {3, 6};
	const auto Before = E.Snapshot();
	auto* Card = E.ShopCard(0);
	if (!TestNotNull(TEXT("Slot"), Card))
	{
		return false;
	}
	TestTrue(TEXT("Invalid direct purchase"), E.Execute(Order) == EEGOrderResult::InvalidCell);
	TestEqual(TEXT("Slot and balance preserved"), E.Wallet().Gold, Before.Wallet.Gold);
	TestTrue(TEXT("No mutation on failure"), E.ShopCard(0) == Card && E.Revision() == Order.Revision);
	Order.Cell = {3, 1};
	TestTrue(TEXT("Valid placement preview"), E.Preview(Order) == EEGOrderResult::Success);
	TestEqual(TEXT("Read-only preview"), E.Revision(), Order.Revision);
	TestTrue(TEXT("Buy and deploy committed once"), E.Execute(Order) == EEGOrderResult::Success);
	const FGuid Id = F.Nav->Occupant(Order.Cell);
	if (!TestTrue(TEXT("Paid card is on grid"), Id.IsValid() && E.Unit(Id)))
	{
		return false;
	}
	TestNull(TEXT("Sold slot is empty"), E.ShopCard(0));
	TestEqual(TEXT("Deduct cost once"), E.Wallet().Gold, Before.Wallet.Gold - Card->Cost);
	TestTrue(TEXT("Insufficient gold"),
			 [&]()
			 {
				 auto Purchase = E.NewOrder(EEGOrder::Buy);
				 Purchase.Slot = 1;
				 return E.Execute(Purchase) == EEGOrderResult::InsufficientGold;
			 }());
	TestTrue(TEXT("Withdraw"), E.Execute(E.NewOrder(EEGOrder::Withdraw, Id)) == EEGOrderResult::Success);
	TestTrue(TEXT("Identity survives; cell released"), !F.Nav->Occupant(Order.Cell).IsValid() && F.Roster->Find(Id) &&
														   F.Roster->Find(Id)->Location == EEGLocation::Reserve &&
														   !E.Unit(Id));
	if (!TestTrue(TEXT("Redeploy same entry"), F.Deploy(Id, {1, 1})))
	{
		return false;
	}
	auto* Pawn = E.Unit(Id);
	auto Move = E.NewOrder(EEGOrder::Move, Id);
	Move.Cell = {5, 1};
	TestTrue(TEXT("Move existing avatar"), E.Execute(Move) == EEGOrderResult::Success && Pawn == E.Unit(Id));
	TestTrue(TEXT("Old slot released"), !F.Nav->Occupant({1, 1}).IsValid());
	const auto Starter = Initial.Party.Records[0].Id;
	TestTrue(TEXT("Protected starter"), E.Execute(E.NewOrder(EEGOrder::Sell, Starter)) == EEGOrderResult::Protected);
	if (!E.Protected(Id))
	{
		const auto OldGold = E.Wallet().Gold;
		const int32 Value = E.SaleValue(Id);
		TestEqual(TEXT("Refund uses actual price"), Value, EGGameData::Balance().SaleValue(Card->Cost));
		TestTrue(TEXT("Sell deployed"), E.Execute(E.NewOrder(EEGOrder::Sell, Id)) == EEGOrderResult::Success);
		TestTrue(TEXT("Roster and avatar released"), !E.Unit(Id) && !F.Roster->Find(Id));
		TestEqual(TEXT("Refund once"), E.Wallet().Gold, OldGold + Value);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGMergeContract, "ElyGambit.Contract.Economy.MergeWithdrawAndCostBasis",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGMergeContract::RunTest(const FString&)
{
	FEGContractWorld F;
	const auto* Run = EGGameData::Campaign();
	if (!TestNotNull(TEXT("Campaign"), Run))
	{
		return false;
	}
	// Select an ordinary seeded opening with two copies matching the random gift.
	int32 Chosen = INDEX_NONE;
	TArray<int32> Slots;
	for (int32 Seed = 0; Seed < 1000; ++Seed)
	{
		FEGInventory Candidate;
		if (!UEGEconomySubsystem::PlanOpening(*Run, Seed, Run->StartingGold, Candidate))
		{
			return false;
		}
		Slots.Reset();
		for (int32 I = 0; I < Candidate.Wallet.Shop.Num(); ++I)
		{
			if (Candidate.Wallet.Shop[I] == Candidate.Party.Records[1].BaseCard)
			{
				Slots.Add(I);
			}
		}
		if (Slots.Num() >= 2)
		{
			Chosen = Seed;
			break;
		}
	}
	if (!TestTrue(TEXT("Selected a matching seed"), Chosen != INDEX_NONE && F.Init(Chosen)))
	{
		return false;
	}
	auto& E = *F.Economy;
	const FGuid Owner = E.Party().Records[1].Id;
	if (!TestTrue(TEXT("Deployment"), F.Deploy(Owner, {3, 1})))
	{
		return false;
	}
	const auto* Before = E.Unit(Owner);
	const auto* Stats = Before->Spec().Definition->FindStats();
	auto Buy = E.NewOrder(EEGOrder::Buy);
	Buy.Slot = Slots[0];
	if (!TestTrue(TEXT("Buy to hand"), E.Execute(Buy) == EEGOrderResult::Success))
	{
		return false;
	}
	const auto Source = E.Party().Records.Last().Id;
	auto Merge = E.NewOrder(EEGOrder::Merge, Source);
	Merge.Target = E.Party().Records[0].Id;
	TestTrue(TEXT("Cannot merge a different unit"), E.Execute(Merge) == EEGOrderResult::Mismatched);
	Merge.Target = Owner;
	TestTrue(TEXT("Apply identical card"), E.Execute(Merge) == EEGOrderResult::Success);
	TestNull(TEXT("Consumed card no longer addressable"), F.Roster->Find(Source));
	Buy = E.NewOrder(EEGOrder::BuyAndDeploy);
	Buy.Slot = Slots[1];
	Buy.Cell = {1, 1};
	TestTrue(TEXT("Shop drag merges without materializing duplicate pawn"), E.Execute(Buy) == EEGOrderResult::Success);
	const auto* After = F.Roster->Find(Owner);
	if (!TestNotNull(TEXT("Roster identity"), After))
	{
		return false;
	}
	TestTrue(TEXT("Original actor retained"), Before == E.Unit(Owner));
	TestEqual(TEXT("Level gain twice"), After->Level, 1 + Stats->SameNameLevelGain * 2);
	TestTrue(TEXT("Awakens and updates combat spec"), After->IsAwakened() && Before->Spec().bAwakened);
	TestEqual(TEXT("Gift plus two purchases"), After->PaidCost, int64(6));
	TestEqual(TEXT("Only sunk gold refundable"), E.SaleValue(Owner), 4);
	TestTrue(TEXT("Withdraw progressed card"),
			 E.Execute(E.NewOrder(EEGOrder::Withdraw, Owner)) == EEGOrderResult::Success);
	TestTrue(TEXT("Sell from reserve"), E.Execute(E.NewOrder(EEGOrder::Sell, Owner)) == EEGOrderResult::Success);
	TestEqual(TEXT("Refund issued"), E.Wallet().Gold, 4);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGRewardContract, "ElyGambit.Contract.Economy.PromotionsGiftsAndOverflow",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGRewardContract::RunTest(const FString&)
{
	FEGContractWorld F;
	if (!TestTrue(TEXT("Run"), F.Opening()))
	{
		return false;
	}
	const auto* Route = F.Campaign->Reward(TEXT("Story"));
	auto Snapshot = F.Economy->Snapshot();
	const int32 Gold = Snapshot.Wallet.Gold;
	if (!TestTrue(TEXT("All cards route"), Route && F.Rewards->PlanGrant(*F.Campaign, *Route, Snapshot)))
	{
		return false;
	}
	TestEqual(TEXT("Nine gifts"), Snapshot.Party.HandCount(), 9);
	TestEqual(TEXT("Raised capacity"), Snapshot.Wallet.Population, 9);
	for (auto Id : {TEXT("Vicissitude"), TEXT("Stars")})
	{
		const auto* Entry = F.Campaign->Reward(Id);
		if (!TestTrue(Id, Entry && F.Rewards->PlanGrant(*F.Campaign, *Entry, Snapshot)))
		{
			return false;
		}
		TestFalse(TEXT("Cannot reissue promotion"), F.Rewards->PlanGrant(*F.Campaign, *Entry, Snapshot));
		const auto* Record = Snapshot.Party.Records.FindByPredicate([Entry](const FEGUnitRecord& R)
																	{ return R.BaseCard == Entry->GrantCard.Get(); });
		if (!TestTrue(TEXT("Existing and future copies upgraded"),
					  Record && Record->Card == Entry->GrantCard.Get()->UpgradedCardAsset.Get() &&
						  Snapshot.Party.Resolve(Record->BaseCard) == Record->Card))
		{
			return false;
		}
	}
	for (const auto& Record : Snapshot.Party.Records)
	{
		TestTrue(TEXT("Gift keeps its cost and minimum level"), Record.Level >= 6 && Record.PaidCost == 0);
	}
	// Story grants nine cards. Exercise the production boundary even when that grant fits.
	TestEqual(TEXT("Campaign soft limit"), F.Campaign->HandLimit, 10);
	const auto* Gift = Snapshot.Party.Records.FindByPredicate(
		[&](const FEGUnitRecord& Record)
		{ return !Record.IsDeployed() && !F.Campaign->StartingCards.Contains(Record.BaseCard); });
	if (!TestNotNull(TEXT("Sellable gift"), Gift))
	{
		return false;
	}
	auto* Base = Gift->BaseCard.Get();
	const FGuid Tenth = UEGEconomySubsystem::AddCard(Snapshot, Base, 0).Id;
	TestEqual(TEXT("At limit"), Snapshot.Party.HandCount(), 10);
	TestTrue(TEXT("Ten fit without sale"), UEGEconomySubsystem::PlanOverflow(*F.Campaign, Snapshot));
	TestEqual(TEXT("Entire hand retained"), Snapshot.Party.HandCount(), 10);
	const FGuid Last = UEGEconomySubsystem::AddCard(Snapshot, Base, 0).Id;
	TestEqual(TEXT("One excess gift"), Snapshot.Party.HandCount(), 11);
	TestTrue(TEXT("Overflow resolved at battle start"), UEGEconomySubsystem::PlanOverflow(*F.Campaign, Snapshot));
	TestNull(TEXT("Rightmost gift sold"), Snapshot.Party.Find(Last));
	TestNotNull(TEXT("Previous gift retained"), Snapshot.Party.Find(Tenth));
	TestEqual(TEXT("Hand capacity"), Snapshot.Party.HandCount(), F.Campaign->HandLimit);
	TestEqual(TEXT("No profit from gifts"), Snapshot.Wallet.Gold, Gold);
	TestEqual(TEXT("Planning does not mutate live roster"), F.Economy->Party().HandCount(), 0);
	return true;
}
#endif
