#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/EGContractWorld.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGCombatReadinessContract, "ElyGambit.Contract.Run.CombatReadiness",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGCombatReadinessContract::RunTest(const FString&)
{
	for (int32 Mode = 0; Mode < 3; ++Mode)
	{
		FEGContractWorld F;
		if (!TestTrue(TEXT("Opening"), F.Init(857)) ||
			!TestTrue(TEXT("Deploy"), F.Deploy(F.Economy->Party().Records[0].Id, {3, 0})))
		{
			return false;
		}
		auto& D = *F.Director;
		const auto Revision = F.Economy->Revision();
		const auto Gold = F.Economy->Wallet().Gold;
		bool bReady = false;
		int32 Polls = 0;
		D.CombatReadiness.BindLambda([&]()
		{
			++Polls;
			return bReady;
		});
		if (Mode == 1)
		{
			D.Tick(F.Campaign->Stage(1)->PreparationSeconds + .1f);
		}
		else
		{
			TestTrue(TEXT("Accept first start"), D.BeginCombat());
		}
		const auto Remaining = D.Time().Remaining;
		D.Tick(5.f);
		TestTrue(TEXT("One pending start, stable inventory and clock"), D.IsCombatQueued() && !D.CanEditBoard() &&
				 !D.CanTradeShop() && !D.BeginCombat() && !F.Battle->Running() && D.Time().Remaining == Remaining &&
				 F.Economy->Revision() == Revision && Gold == F.Economy->Wallet().Gold && D.Results().IsEmpty());
		if (Mode == 2)
		{
			D.StopRun();
			bReady = true;
			D.Tick(.05f);
			TestTrue(TEXT("Retired run discards start and provider"), !D.IsCombatQueued() &&
				!D.CombatReadiness.IsBound() && !F.Battle->Running() && D.Phase() == EEGRunPhase::Inactive);
			continue;
		}
		bReady = true;
		D.Tick(.05f);
		TestEqual(TEXT("One readiness query per attempt, including the ready tick"), Polls, 3);
		const auto Round = F.Battle->RoundId();
		TestTrue(TEXT("Only one transition"), !D.IsCombatQueued() && F.Battle->Running() &&
			Round.IsValid() && !D.BeginCombat() && D.Phase() == EEGRunPhase::Combat);
		D.Tick(.05f);
		TestEqual(TEXT("Same round"), F.Battle->RoundId(), Round);
		D.CombatReadiness.Unbind();
	}
	return true;
}
#endif
