#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/EGAbilityFixture.h"
#include "GameplayAbilitySpec.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGCommitCancellationContract, "ElyGambit.Contract.GAS.CancelDuringCommit",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGCommitCancellationContract::RunTest(const FString&)
{
	FEGAbilityFixture F;
	if (!TestTrue(TEXT("Battle"), F.Begin()))
	{
		return false;
	}
	auto& Tank = *F.Enemy;
	auto* ASC = Tank.GetAbilitySystemComponent();
	const auto& Stats = Tank.Attributes();

	for (bool bDuringCost : {false, true})
	{
		int32 Cancelled = 0;
		auto Cancel = [&](UGameplayAbility* Ability)
		{
			if (auto* CastAbility = Cast<UEGGameplayAbility>(Ability);
				CastAbility && CastAbility->IsUltimate() && CastAbility->IsActive() && !Cancelled)
			{
				++Cancelled;
				CastAbility->K2_CancelAbility();
			}
		};
		auto& Mana = ASC->GetGameplayAttributeValueChangeDelegate(UEGAttributeSet::GetManaAttribute());
		const auto OnDebit = Mana.AddLambda(
			[&](const FOnAttributeChangeData& Info)
			{
				if (bDuringCost && Info.NewValue < Info.OldValue)
				{
					for (const auto& Spec : ASC->GetActivatableAbilities())
					{
						Cancel(Spec.GetPrimaryInstance());
					}
				}
			});
		const auto OnCommit = ASC->AbilityCommittedCallbacks.AddLambda(
			[&](UGameplayAbility* Ability)
			{
				if (!bDuringCost)
				{
					Cancel(Ability);
				}
			});

		auto* Active = F.Start(Tank);
		ASC->AbilityCommittedCallbacks.Remove(OnCommit);
		Mana.Remove(OnDebit);
		TestEqual(TEXT("Callback requested cancellation once"), Cancelled, 1);
		TestTrue(TEXT("Cancelled before the first hit"), !Active && !ASC->HasMatchingGameplayTag(EGTags::Acting) &&
															 !ASC->HasMatchingGameplayTag(EGTags::Casting));
		TestEqual(bDuringCost ? TEXT("Cost observer receives a refund") : TEXT("Commit observer receives a refund"),
				  Stats.GetMana(), Stats.GetMaxMana());
	}
	auto* Next = F.Start(Tank);
	TestTrue(TEXT("The same instance can commit once afterwards"), F.Commit(Next));
	TestEqual(TEXT("No refund once released"), Stats.GetMana(), 0.f);
	return TestEqual(TEXT("Only the successful ultimate is counted"),
					 F.Battle->Stats().FindChecked(Tank.Id()).Ultimates, 1);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGDeferredEndContract, "ElyGambit.Contract.GAS.DeferredAbilityEnd",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGDeferredEndContract::RunTest(const FString&)
{
	FEGAbilityFixture F;
	if (!TestTrue(TEXT("Battle"), F.Begin()))
	{
		return false;
	}
	auto& Tank = *F.Enemy;
	auto* ASC = Tank.GetAbilitySystemComponent();
	auto* Action = F.Start(Tank);
	if (!TestNotNull(TEXT("Full mana ultimate"), Action))
	{
		return false;
	}
	const auto Round = Action->Round();
	int32 Endings = 0;
	const auto End = ASC->OnAbilityEnded.AddLambda(
		[&](const FAbilityEndedData& Data)
		{
			if (Data.AbilityThatEnded == Action)
			{
				++Endings;
			}
		});
	{
		FScopedTargetListLock Lock(*ASC, *Action);
		for (int32 I = 0; I < 2; ++I)
		{
			Action->EndAbility(Action->GetCurrentAbilitySpecHandle(), Action->GetCurrentActorInfo(),
							   Action->GetCurrentActivationInfo(), false, true);
		}
		TestTrue(TEXT("No partial cleanup inside the lock"),
				 Endings == 0 && Action->IsActive() && Action->Round() == Round && Tank.Attributes().GetMana() == 0.f &&
					 ASC->HasMatchingGameplayTag(EGTags::Casting));
	}
	ASC->OnAbilityEnded.Remove(End);
	TestEqual(TEXT("A deferred end runs once"), Endings, 1);
	return TestTrue(TEXT("Unlock releases round, tags and unspent cost"),
					!Action->IsActive() && !Action->Round().IsValid() &&
						Tank.Attributes().GetMana() == Tank.Attributes().GetMaxMana() &&
						!ASC->HasMatchingGameplayTag(EGTags::Acting) && !ASC->HasMatchingGameplayTag(EGTags::Casting));
}
#endif
