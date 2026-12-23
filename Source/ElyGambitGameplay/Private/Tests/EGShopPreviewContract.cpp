#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/EGRewardFixture.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGShopPreviewContract, "ElyGambit.Contract.Economy.PromotedShopMerge",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGShopPreviewContract::RunTest(const FString&)
{
	for (bool bHua : {true, false})
	{
		FEGRewardFixture F;
		const FName Reward = bHua ? TEXT("Vicissitude") : TEXT("Stars");
		const FName Hero = bHua ? TEXT("Hua") : TEXT("Griseo");
		if (!TestTrue(TEXT("Claim a promotion"), F.Select(Reward, {Hero, TEXT("Elysia")})))
		{
			return false;
		}
		auto& Economy = *F.Economy;
		const FGuid Id = F.Ids[0];
		const FEGUnitRecord Before = *Economy.Party().Find(Id);
		auto* Actor = Economy.Unit(Id);
		if (!TestTrue(TEXT("Upgraded form on board"), Actor && Before.Card != Before.BaseCard))
		{
			return false;
		}
		int32 FormationChanges = 0;
		const auto Handle = Economy.OnDeploymentChanged.AddLambda([&]() { ++FormationChanges; });
		ON_SCOPE_EXIT
		{
			Economy.OnDeploymentChanged.Remove(Handle);
		};
		int32 Slot = INDEX_NONE;
		for (int32 Attempt = 0; Attempt < 12; ++Attempt)
		{
			Slot = Economy.Wallet().Shop.IndexOfByKey(Before.BaseCard);
			if (Slot != INDEX_NONE || Economy.Execute(Economy.NewOrder(EEGOrder::Refresh)) != EEGOrderResult::Success)
			{
				break;
			}
		}
		if (!TestTrue(TEXT("Shop resolves the promoted form"), Economy.ShopCard(Slot) == Before.Card))
		{
			return false;
		}
		auto Order = Economy.NewOrder(EEGOrder::BuyAndDeploy);
		Order.Slot = Slot;
		Order.Cell = {5, 1};
		const int32 Balance = Economy.Wallet().Gold;
		int32 Gain = 0;
		const auto* Target = Economy.MergeTarget(Order, &Gain);
		TestTrue(TEXT("Drag preview identifies the persistent base card"), Target && Target->Id == Id);
		TestTrue(TEXT("Valid preview has no transaction side effects"),
				 Economy.Preview(Order) == EEGOrderResult::Success && Economy.Wallet().Gold == Balance &&
					 Economy.Revision() == Order.Revision && Economy.Unit(Id) == Actor);
		TestEqual(TEXT("Refresh and preview do not publish the formation"), FormationChanges, 0);
		if (!TestTrue(TEXT("One shop merge succeeds"), Economy.Execute(Order) == EEGOrderResult::Success))
		{
			return false;
		}
		TestEqual(TEXT("Exactly one formation change for the merge"), FormationChanges, 1);
		const auto* After = Economy.Party().Find(Id);
		TestTrue(TEXT("Exact level shown and applied to the same actor"),
				 Gain > 0 && After && After->Level == Before.Level + Gain && Economy.Unit(Id) == Actor &&
					 After->Card == Before.Card);
		TestEqual(TEXT("Resolved offer price paid once"), Economy.Wallet().Gold, Balance - Before.Card->Cost);
		TestNull(TEXT("Expired preview cannot highlight"), Economy.MergeTarget(Order));
		TestTrue(TEXT("Expired order rejected in preview and execution"),
				 Economy.Preview(Order) == EEGOrderResult::Stale && Economy.Execute(Order) == EEGOrderResult::Stale);
	}
	return true;
}
#endif
