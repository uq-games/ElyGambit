#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/EGRewardFixture.h"
#include "AbilitySystemComponent.h"
#include "Abilities/GA_Human.h"
#include "Abilities/GA_VillV.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGLoveBeginningGrantContract, "ElyGambit.Contract.GAS.Rewards.LoveBeginning",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGLoveBeginningGrantContract::RunTest(const FString&)
{
	FEGRewardFixture F;
	const FName Id(TEXT("LoveBeginning"));
	if (!TestTrue(TEXT("Draw and deploy"), F.Select(Id) && F.Fight()))
	{
		return false;
	}
	for (int32 I = 0; I < 2; ++I)
	{
		TestEqual(TEXT("Team and designated unit rates"), F.Ally(I).Attributes().GetAttackSpeed(),
				  F.Ally(I).Spec().Stats.AttackSpeed * (I == 0 ? 1.35f : 1.15f), .001f);
	}
	TestEqual(TEXT("Two grant receipts"), F.Record().Triggers, 2);
	const auto Triggers = F.Record().Triggers;
	F.Battle->Tick(4.99f);
	TestEqual(TEXT("Bloom waits for five seconds"), F.Record().Triggers, Triggers);
	F.Battle->Tick(.02f);
	TestEqual(TEXT("One team bloom"), F.Record().Triggers, Triggers + 1);
	TestTrue(TEXT("Origin receives short haste"), F.Ally(0).GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateRewardBloom));
	TestTrue(TEXT("Arrow attributed to the reward"), F.Record().BonusDamage > 0.f);
	TestTrue(TEXT("Settlement revokes passives"), F.Close());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGFlawlessGrantContract, "ElyGambit.Contract.GAS.Rewards.Flawless",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGFlawlessGrantContract::RunTest(const FString&)
{
	FEGRewardFixture F;
	const FName Id(TEXT("Flawless"));
	if (!TestTrue(TEXT("Draw and deploy"), F.Select(Id) && F.Fight()))
	{
		return false;
	}
	auto& Actor = *F.Starter;
	TestEqual(TEXT("Skill multiplier"), Actor.Attributes().GetSkillMultiplier(), 1.25f, .001f);
	F.Near(Actor, *F.Enemy);
	if (!TestTrue(TEXT("Extended field"), F.Commit(F.Start(Actor))))
	{
		return false;
	}
	bool bExtended = false;
	for (const auto& Object : F.Battle->Objects())
	{
		const auto* Field = Cast<AEGDamageField>(Object);
		if (Field && Field->Source() == &Actor && Field->Remaining() > 8)
		{
			bExtended = true;
		}
	}
	TestTrue(TEXT("Charged duration came from GE"), bExtended);
	FEGCombatEffects::Shield(*F.Enemy, *F.Enemy, 1000.f, 8.f);
	auto Hit = F.Direct(Actor, *F.Enemy, 100.f, EGTags::DamageFinisher);
	TestEqual(TEXT("Separate finisher bonus"), Hit.Raw, 187.5f, .01f);
	TestEqual(TEXT("Marginal contribution"), Hit.Contributions.FindRef(Id), 87.5f, .01f);
	TestTrue(TEXT("No retained field"), F.Close());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGDeliveranceGrantContract, "ElyGambit.Contract.GAS.Rewards.Deliverance",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGDeliveranceGrantContract::RunTest(const FString&)
{
	FEGRewardFixture F;
	const FName Id(TEXT("Deliverance"));
	if (!TestTrue(TEXT("Draw and deploy"), F.Select(Id) && F.Fight()))
	{
		return false;
	}
	auto& Actor = F.Ally(1);
	TestEqual(TEXT("No bonus before cast"), F.Direct(Actor, *F.Enemy).Raw, 20.f, .01f);
	if (!TestTrue(TEXT("First cast"), F.Commit(F.Start(Actor))))
	{
		return false;
	}
	if (!TestTrue(TEXT("Refresh cast"), F.Commit(F.Start(Actor))))
	{
		return false;
	}
	TestEqual(TEXT("Single duration"), Actor.GetAbilitySystemComponent()->GetTagCount(EGTags::StateRewardBonus), 1);
	const auto Hit = F.Direct(Actor, *F.Enemy);
	TestEqual(TEXT("Damage raised once"), Hit.Raw, 30.f, .01f);
	TestEqual(TEXT("Marginal damage credited"), Hit.Contributions.FindRef(Id), 10.f, .01f);
	TestEqual(TEXT("Two activations"), F.Record().Triggers, 2);
	TestTrue(TEXT("Effect revocation"), F.Close());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGDisciplineGrantContract, "ElyGambit.Contract.GAS.Rewards.Discipline",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGDisciplineGrantContract::RunTest(const FString&)
{
	FEGRewardFixture F;
	const FName Id(TEXT("Discipline"));
	if (!TestTrue(TEXT("Draw and deploy"), F.Select(Id) && F.Fight()))
	{
		return false;
	}
	auto& Actor = *F.Starter;
	const float Sequence[] = {20.f, 24.f, 28.f, 32.f, 32.f};
	for (float Expected : Sequence)
	{
		TestEqual(TEXT("Chain and cap"), F.Direct(Actor, *F.Enemy).Raw, Expected, .01f);
	}
	auto* Other = F.Battle->Nearest(*F.Enemy, EEGTeam::Enemies);
	if (!TestNotNull(TEXT("Second target"), Other))
	{
		return false;
	}
	TestEqual(TEXT("Reset on switch"), F.Direct(Actor, *Other).Raw, 20.f, .01f);
	TestEqual(TEXT("Previous target no longer stacked"), F.Direct(Actor, *F.Enemy).Raw, 20.f, .01f);
	TestEqual(TEXT("Contribution excludes the unmodified base"), F.Record().BonusDamage, 36.f, .1f);
	TestTrue(TEXT("Reset on end"), F.Close());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGGoldGrantContract, "ElyGambit.Contract.GAS.Rewards.Gold",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGGoldGrantContract::RunTest(const FString&)
{
	FEGRewardFixture F;
	const FName Id(TEXT("Gold"));
	if (!TestTrue(TEXT("Draw and deploy"), F.Select(Id) && F.Fight()))
	{
		return false;
	}
	auto& Actor = *F.Starter;
	const float Max = Actor.Attributes().GetMaxMana();
	TestEqual(TEXT("Extra opening mana"), Actor.Attributes().GetMana(), Max * .4f, .01f);
	const float Opening = F.Record().ManaRestored;
	TestEqual(TEXT("Both allies gain opening mana"), Opening, (Max + F.Ally(1).Attributes().GetMaxMana()) * .2f, .01f);
	auto* CastAbility = F.Start(Actor);
	if (!TestNotNull(TEXT("Cast"), CastAbility))
	{
		return false;
	}
	CastAbility->K2_CancelAbility();
	TestEqual(TEXT("Uncommitted cancellation is not a proc"), F.Record().ManaRestored, Opening, .01f);
	if (!TestTrue(TEXT("Committed cast"), F.Commit(F.Start(Actor))))
	{
		return false;
	}
	TestEqual(TEXT("Refund based on actual paid cost"), Actor.Attributes().GetMana(), Max * .35f, .01f);
	TestTrue(TEXT("Event task cleanup"), F.Close());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGHelixGrantContract, "ElyGambit.Contract.GAS.Rewards.Helix",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGHelixGrantContract::RunTest(const FString&)
{
	FEGRewardFixture F;
	const FName Id(TEXT("Helix"));
	if (!TestTrue(TEXT("Draw and deploy"), F.Select(Id) && F.Fight()))
	{
		return false;
	}
	auto& Actor = *F.Starter;
	FEGCombatEffects::Shield(*F.Enemy, *F.Enemy, 3000.f, 10.f);
	if (!TestTrue(TEXT("Store charges"), F.Commit(F.Start(Actor))))
	{
		return false;
	}
	auto* ASC = Actor.GetAbilitySystemComponent();
	TestEqual(TEXT("Initial charges"), ASC->GetTagCount(EGTags::StateRewardCharge), 3);
	for (int32 I = 0; I < 4; ++I)
	{
		F.Direct(Actor, *F.Enemy);
	}
	TestEqual(TEXT("Three independent procs"), F.Record().Triggers, 3);
	TestTrue(TEXT("Credited proc damage"), F.Record().BonusDamage > 0.f);
	TestEqual(TEXT("Only the direct attacks count"), F.Battle->Stats().FindChecked(Actor.Id()).BasicHits, 4);
	TestEqual(TEXT("No mana from secondary damage"), Actor.Attributes().GetMana(),
			  Actor.Attributes().GetManaOnHit() * 4, .01f);
	TestTrue(TEXT("Charges expire with grant"), F.Close());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGDecimationGrantContract, "ElyGambit.Contract.GAS.Rewards.Decimation",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGDecimationGrantContract::RunTest(const FString&)
{
	FEGRewardFixture F;
	const FName Id(TEXT("Decimation"));
	if (!TestTrue(TEXT("Draw and deploy"), F.Select(Id) && F.Fight()))
	{
		return false;
	}
	auto& Actor = *F.Starter;
	F.Fixed(*F.Enemy, Actor, Actor.Attributes().GetMaxHealth() * .5f, true);
	const auto Hit = F.Direct(Actor, *F.Enemy, 100.f);
	TestEqual(TEXT("Capped at sixty percent"), Hit.Raw, 160.f, .01f);
	TestEqual(TEXT("Effective damage heals ten percent"), F.Record().Healing, 16.f, .05f);
	const auto Before = Actor.Attributes().GetHealth();
	F.Direct(Actor, *F.Enemy, 10.f, EGTags::DamageTypePeriodic);
	TestEqual(TEXT("No recursive healing on periodic damage"), Actor.Attributes().GetHealth(), Before);
	TestTrue(TEXT("Cleanup"), F.Close());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGWisdomGrantContract, "ElyGambit.Contract.GAS.Rewards.Wisdom",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGWisdomGrantContract::RunTest(const FString&)
{
	FEGRewardFixture F;
	const FName Id(TEXT("Wisdom"));
	if (!TestTrue(TEXT("Draw and deploy"), F.Select(Id) && F.Fight()))
	{
		return false;
	}
	FEGCombatEffects::Shield(*F.Enemy, *F.Enemy, 3000.f, 10.f);
	auto* Child = F.Add(TEXT("Summon_Can"), *F.Starter, {6, 1});
	if (!TestNotNull(TEXT("Companion"), Child))
	{
		return false;
	}
	for (int32 I = 0; I < 6; ++I)
	{
		F.Direct(*Child, *F.Enemy);
	}
	TestEqual(TEXT("Companion excluded"), F.Record().Triggers, 0);
	for (int32 I = 0; I < 5; ++I)
	{
		F.Direct(F.Ally(I % 2), *F.Enemy);
	}
	TestEqual(TEXT("Five shared hits"), F.Record().Triggers, 0);
	F.Direct(F.Ally(1), *F.Enemy);
	TestTrue(TEXT("Sixth attack produces one impact"), F.Record().Triggers == 1 && F.Record().BonusDamage > 0.f);
	TestTrue(TEXT("No leftover counter or interceptor"), F.Close());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGSetsunaGrantContract, "ElyGambit.Contract.GAS.Rewards.Setsuna",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGSetsunaGrantContract::RunTest(const FString&)
{
	FEGRewardFixture F;
	const FName Id(TEXT("Setsuna"));
	if (!TestTrue(TEXT("Draw and deploy"), F.Select(Id) && F.Fight()))
	{
		return false;
	}
	auto& Actor = *F.Starter;
	const float Speed = Actor.Attributes().GetAttackSpeed();
	TestTrue(TEXT("Periodic attack passes through"), F.Direct(*F.Enemy, Actor, 10.f, EGTags::DamageTypePeriodic).Hit());
	TestTrue(TEXT("First direct hit evaded"), F.Direct(*F.Enemy, Actor).bEvaded);
	TestEqual(TEXT("Timed attack speed"), Actor.Attributes().GetAttackSpeed(), Speed * 1.4f, .01f);
	TestTrue(TEXT("Cooldown is per unit"), F.Direct(*F.Enemy, Actor).Hit() && F.Direct(*F.Enemy, F.Ally(1)).bEvaded);
	TestEqual(TEXT("Prevention ledger"), F.Record().Prevention, 40.f, .01f);
	TestTrue(TEXT("Cleanup"), F.Close());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGInfinityGrantContract, "ElyGambit.Contract.GAS.Rewards.Infinity",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGInfinityGrantContract::RunTest(const FString&)
{
	FEGRewardFixture F;
	const FName Id(TEXT("Infinity"));
	if (!TestTrue(TEXT("Draw and deploy"), F.Select(Id, {TEXT("Griseo"), TEXT("VillV")}) && F.Fight()))
	{
		return false;
	}
	auto& Owner = F.Ally(0);
	const auto& Profile = *Owner.Spec().Definition->AbilitySet.Get();
	TestEqual(TEXT("No flat hero health"), Owner.Attributes().GetMaxHealth(),
			  Owner.Spec().Stats.MaxHealth, .1f);
	TestEqual(TEXT("No flat hero power"), Owner.Attributes().GetAttackPower(),
			  Owner.Spec().Stats.AttackPower, .01f);
	const auto Children = F.Battle->FindSummonsByTag(Owner.Id());
	if (!TestEqual(TEXT("One knight"), Children.Num(), 1))
	{
		return false;
	}
	TestEqual(TEXT("Inherited health once"), Children[0]->Attributes().GetMaxHealth(),
			  Owner.Attributes().GetMaxHealth() * Profile.Value(TEXT("KnightHealthRatio")) * 1.25f, .1f);
	TestEqual(TEXT("Inherited attack once"), Children[0]->Attributes().GetAttackPower(),
			  Owner.Attributes().GetAttackPower() * Profile.Value(TEXT("KnightAttackRatio")), .1f);
	for (auto* Device : F.Battle->FindSummonsByTag(F.Ally(1).Id()))
	{
		TestEqual(TEXT("Device scales from the pilot once"), Device->Attributes().GetMaxHealth(),
				  F.Ally(1).Attributes().GetMaxHealth() * .5f * 1.25f, .1f);
	}
	const auto* ASC = Owner.GetAbilitySystemComponent();
	const float Speed = Owner.Attributes().GetAttackSpeed();
	F.Battle->Tick(4.f);
	TestEqual(TEXT("One interval"), ASC->GetTagCount(EGTags::StateRewardInfinityStack), 1);
	TestTrue(TEXT("Knight falls"), F.ExecuteHit(*Children[0], F.Battle->RoundId()));
	TestEqual(TEXT("Loss counts immediately"), ASC->GetTagCount(EGTags::StateRewardInfinityStack), 2);
	F.Battle->Tick(28.f);
	TestEqual(TEXT("Capped at eight"), ASC->GetTagCount(EGTags::StateRewardInfinityStack), 8);
	TestEqual(TEXT("Linear attack"), Owner.Attributes().GetAttackPower(), Owner.Spec().Stats.AttackPower * 1.48f, .02f);
	TestEqual(TEXT("Linear haste"), Owner.Attributes().GetAttackSpeed(), Speed * 1.4f, .002f);
	TestTrue(TEXT("Cleanup"), F.Close());
	return true;
}

#endif
