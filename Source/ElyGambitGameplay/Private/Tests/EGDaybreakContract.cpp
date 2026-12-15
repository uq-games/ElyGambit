#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/EGRewardFixture.h"
#include "Rewards/GA_Bonds.h"

struct FEGBleedRun
{
	FEGRewardFixture F;
	int32 Ticks = 0;
	int32 DamageEvents = 0;
	float Mana = 0.f;
	FDelegateHandle Listener;
	~FEGBleedRun()
	{
		if (F.Battle && Listener.IsValid())
		{
			F.Battle->OnCombatResolved.Remove(Listener);
		}
	}
};

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FEGBleedTick, TSharedPtr<FEGBleedRun>, Run, FAutomationTestBase*, Test);

bool FEGBleedTick::Update()
{
	auto& F = Run->F;
	F.World->Tick(LEVELTICK_All, .1f);
	if (++Run->Ticks < 35)
	{
		return false;
	}
	Test->TestEqual(TEXT("Two sources each tick three times"), Run->DamageEvents, 6);
	Test->TestEqual(TEXT("No bonus mana on periodic ticks"), F.Starter->Attributes().GetMana(), Run->Mana, .01f);
	Test->TestFalse(TEXT("Timed bleed expires"),
					F.Enemy->GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateRewardBleed));
	Test->TestTrue(TEXT("Damage attributed to the source grant"), F.Record().BonusDamage > 100.f);
	Test->TestTrue(TEXT("Cleanup"), F.Close());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGDaybreakGrantContract, "ElyGambit.Contract.GAS.Rewards.Daybreak",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGDaybreakGrantContract::RunTest(const FString&)
{
	auto Run = MakeShared<FEGBleedRun>();
	auto& F = Run->F;
	const FName Id = TEXT("Daybreak");
	if (!TestTrue(TEXT("Draw and deploy"), F.Select(Id) && F.Fight()))
	{
		return false;
	}
	auto& Target = *F.Enemy;
	FEGCombatEffects::Shield(Target, Target, 4000.f, 20.f);
	const auto Hit = F.Direct(*F.Starter, Target, 100.f);
	TestEqual(TEXT("Shield damage attributed"), Hit.Contributions.FindRef(Id), 50.f, .01f);
	TestEqual(TEXT("Shield loss does not touch flesh"), Hit.Absorbed, 150.f, .01f);
	F.Direct(*F.Starter, Target);
	F.Direct(F.Ally(1), Target);
	TestEqual(TEXT("Refresh per source"), Target.GetAbilitySystemComponent()->GetTagCount(EGTags::StateRewardBleed), 2);
	Run->Mana = F.Starter->Attributes().GetMana();
	Run->Listener = F.Battle->OnCombatResolved.AddLambda(
		[Raw = &Run.Get()](AEGChessUnit&, AEGChessUnit&, const FEGCombatResolution& R)
		{
			if (R.Cause == EGTags::DamageBleed && R.Hit())
			{
				++Raw->DamageEvents;
			}
		});
	ADD_LATENT_AUTOMATION_COMMAND(FEGBleedTick(Run, this));
	return true;
}
#endif
