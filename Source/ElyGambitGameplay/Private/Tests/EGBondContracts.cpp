#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/EGRewardFixture.h"
#include "AbilitySystemComponent.h"
#include "Abilities/GA_Human.h"
#include "Abilities/GA_VillV.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGStarsGrantContract, "ElyGambit.Contract.GAS.Rewards.Stars",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGStarsGrantContract::RunTest(const FString&)
{
	FEGRewardFixture F;
	const FName Id(TEXT("Stars"));
	if (!TestTrue(TEXT("Promote through claim"), F.Select(Id, {TEXT("Griseo"), TEXT("Elysia")}) && F.Fight()))
	{
		return false;
	}
	auto& Actor = F.Ally(0);
	TestTrue(TEXT("Identity preserved and advanced form installed"),
			 Actor.Id() == F.Ids[0] && Actor.Spec().Definition ==
										   F.Campaign->Reward(Id)->GrantCard.Get()->HeroAsset->EnhancedHeroAsset.Get());
	TestEqual(TEXT("Only the upgraded unit gets skill bonus"), Actor.Attributes().GetSkillMultiplier(), 1.25f, .001f);
	TestEqual(TEXT("Other allies unchanged"), F.Ally(1).Attributes().GetSkillMultiplier(), 1.f);
	TestTrue(TEXT("Cleanup"), F.Close());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGVicissitudeGrantContract, "ElyGambit.Contract.GAS.Rewards.Vicissitude",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGVicissitudeGrantContract::RunTest(const FString&)
{
	FEGRewardFixture F;
	const FName Id(TEXT("Vicissitude"));
	if (!TestTrue(TEXT("Promote through claim"), F.Select(Id, {TEXT("Hua"), TEXT("Elysia")}) && F.Fight()))
	{
		return false;
	}
	auto& Actor = F.Ally(0);
	TestTrue(TEXT("Collapse keeps same roster id"),
			 Actor.Id() == F.Ids[0] && Actor.Spec().Definition ==
										   F.Campaign->Reward(Id)->GrantCard.Get()->HeroAsset->EnhancedHeroAsset.Get());
	TestEqual(TEXT("Enhanced skill scale"), Actor.Attributes().GetSkillMultiplier(), 1.25f, .001f);
	TestEqual(TEXT("One recipient"), F.Record().Triggers, 1);
	TestTrue(TEXT("Cleanup"), F.Close());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGReverieGrantContract, "ElyGambit.Contract.GAS.Rewards.Reverie",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGReverieGrantContract::RunTest(const FString&)
{
	FEGRewardFixture F;
	const FName Id(TEXT("Reverie"));
	if (!TestTrue(TEXT("Economic grant"), F.Select(Id)))
	{
		return false;
	}
	const auto& Wallet = F.Economy->Wallet();
	const auto& Rules = EGGameData::Balance();
	TestEqual(TEXT("Free refresh budget"), Wallet.FreeRefreshes, Rules.BaseFreeRefreshesPerPreparation + 1);
	TestEqual(TEXT("One claim of three energy"), F.Rewards->Read().GoldEarned.FindRef(Id), 3);
	const auto Gold = Wallet.Gold;
	for (int32 I = 0; I < Rules.BaseFreeRefreshesPerPreparation + 1; ++I)
	{
		auto Order = F.Economy->NewOrder(EEGOrder::Refresh);
		TestTrue(TEXT("Free refresh"), F.Economy->Execute(Order) == EEGOrderResult::Success);
		TestTrue(TEXT("Stale refresh rejected"), F.Economy->Execute(Order) == EEGOrderResult::Stale);
	}
	TestEqual(TEXT("No paid refresh"), Wallet.Gold, Gold);
	TestEqual(TEXT("Only additional discount attributed"), F.Rewards->Read().RefreshSavings.FindRef(Id),
			  Rules.RefreshCost);
	if (!TestTrue(TEXT("Next preparation"), F.ResolveRound(true)))
	{
		return false;
	}
	TestEqual(TEXT("Refill without accumulation"), Wallet.FreeRefreshes, Rules.BaseFreeRefreshesPerPreparation + 1);
	TestEqual(TEXT("Claim ASC disposed"), F.Grid->FindComponentByClass<UAbilitySystemComponent>() == nullptr, true);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGDuskStreetGrantContract, "ElyGambit.Contract.GAS.Rewards.DuskStreet",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGDuskStreetGrantContract::RunTest(const FString&)
{
	FEGRewardFixture F;
	const FName Id(TEXT("DuskStreet"));
	if (!TestTrue(TEXT("Complete team signature"),
				  F.Select(Id, {TEXT("Pardo"), TEXT("Sakura"), TEXT("Aponia")}) && F.Fight()))
	{
		return false;
	}
	auto& Actor = F.Ally(0);
	for (auto* Ally : F.Battle->Team(EEGTeam::Allies))
	{
		TestEqual(TEXT("Each opening unit gets the shield"), Ally->Attributes().GetShield(),
				  Ally->Attributes().GetMaxHealth() * .4f, .05f);
	}
	TestTrue(TEXT("Shield grants speed"), Actor.GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateRewardDuskSpeed));
	TestEqual(TEXT("One settlement credit per team"), F.Battle->PendingGold().FindRef(Id), 1);
	F.Fixed(*F.Enemy, Actor, 40.f);
	TestEqual(TEXT("Only effective absorption counted"), F.Record().Prevention, 40.f, .05f);
	FEGCombatEffects::Revoke(Actor, Actor, EGTags::StateRewardShield);
	TestFalse(TEXT("Shield removal also removes speed"), Actor.GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateRewardDuskSpeed));
	const auto Round = F.Battle->RoundId();
	const int32 GoldBefore = F.Economy->Wallet().Gold;
	TestTrue(TEXT("First kill"), F.ExecuteHit(*F.Enemy, Round));
	TestEqual(TEXT("Spendable immediately"), F.Economy->Wallet().Gold, GoldBefore + 1);
	TestEqual(TEXT("Team ledger"), F.Battle->PendingGold().FindRef(Id), 2);
	if (!TestTrue(TEXT("Settlement"), F.Close() && F.Director->FinishSettlement(Round)))
	{
		return false;
	}
	TestEqual(TEXT("Both awards"), F.Rewards->Read().GoldEarned.FindRef(Id), 2);
	TestFalse(TEXT("No double settlement"), F.Director->FinishSettlement(Round));
	if (!TestTrue(TEXT("Withdraw one bond member"),
				  F.Economy->Execute(F.Economy->NewOrder(EEGOrder::Withdraw, F.Ids[1])) == EEGOrderResult::Success &&
					  F.Fight()))
	{
		return false;
	}
	TestFalse(TEXT("Membership reevaluated every round"), F.Battle->RewardResults().Contains(Id));
	TestTrue(TEXT("Cleanup"), F.Close());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGKindredGrantContract, "ElyGambit.Contract.GAS.Rewards.Kindred",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGKindredGrantContract::RunTest(const FString&)
{
	FEGRewardFixture F;
	const FName Id(TEXT("Kindred"));
	if (!TestTrue(TEXT("Deploy machines and link caster"), F.Select(Id, {TEXT("VillV"), TEXT("Mobius")}) && F.Fight()))
	{
		return false;
	}
	auto& Pilot = F.Ally(0);
	F.Battle->Tick(1.5f);
	for (auto* Monster : F.Battle->Team(EEGTeam::Enemies))
	{
		FEGCombatEffects::Shield(*Monster, *Monster, 5000.f, 10.f);
	}
	FEGCombatEffects::State(F.Ally(1), *F.Enemy, EGTags::StateLink, 6.f);
	int32 Independent = 0;
	const auto Watch = F.Battle->OnCombatResolved.AddLambda(
		[&](AEGChessUnit&, AEGChessUnit& Victim, const FEGCombatResolution& Hit)
		{
			if (Hit.Cause == EGTags::DamageNoLink && &Victim == F.Enemy)
			{
				++Independent;
			}
		});
	ON_SCOPE_EXIT
	{
		F.Battle->OnCombatResolved.Remove(Watch);
	};
	if (!TestTrue(TEXT("Powered switch"), F.Commit(F.Start(Pilot))))
	{
		return false;
	}
	F.Battle->Tick(.55f);
	for (int32 I = 0; I < 2; ++I)
	{
		if (!TestTrue(TEXT("Pilot shot"), F.Commit(F.Start(Pilot, false))))
		{
			return false;
		}
		F.Battle->Tick(.4f);
	}
	TestTrue(TEXT("One independent impact on the linked target"),
			 Independent == 1 && F.Record().Triggers == 1 && F.Record().BonusDamage > 0.f);
	TestTrue(TEXT("Cleanup"), F.Close());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGLastBanquetGrantContract, "ElyGambit.Contract.GAS.Rewards.LastBanquet",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGLastBanquetGrantContract::RunTest(const FString&)
{
	FEGRewardFixture F;
	const FName Id(TEXT("LastBanquet"));
	if (!TestTrue(TEXT("Three party members"),
				  F.Select(Id, {TEXT("Elysia"), TEXT("Aponia"), TEXT("Eden")}) && F.Fight()))
	{
		return false;
	}
	auto& Ally = F.Ally(2);
	const float Mana = Ally.Attributes().GetMana();
	if (!TestTrue(TEXT("First cast"), F.Commit(F.Start(F.Ally(1)))))
	{
		return false;
	}
	const float Paid = Ally.Attributes().GetMana();
	TestEqual(TEXT("Other two recover mana"), Paid, Mana + .3f * Ally.Attributes().GetMaxMana(), .01f);
	if (!TestTrue(TEXT("Another member casts"), F.Commit(F.Start(*F.Starter))))
	{
		return false;
	}
	TestEqual(TEXT("Cooldown shared by the group"), Ally.Attributes().GetMana(), Paid, .01f);
	TestEqual(TEXT("One group proc"), F.Record().Triggers, 1);
	TestTrue(TEXT("Cleanup"), F.Close());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGOriginFlowerGrantContract, "ElyGambit.Contract.GAS.Rewards.OriginFlower",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGOriginFlowerGrantContract::RunTest(const FString&)
{
	FEGRewardFixture F;
	const FName Id(TEXT("OriginFlower"));
	if (!TestTrue(TEXT("Fuse through a granted ability"),
				  F.Select(TEXT("Gold"), {TEXT("Elysia"), TEXT("Eden")}, TEXT("Flawless")) && F.Route(Id)))
	{
		return false;
	}
	const auto& Party = F.Economy->Party();
	if (!TestEqual(TEXT("Exactly one gift"), Party.Records.Num(), 1))
	{
		return false;
	}
	const auto Gift = Party.Records[0];
	TestTrue(TEXT("Level sum doubled, free gift"), Gift.Level == 4 && Gift.PaidCost == 0 && Gift.bOverflowProtected);
	if (!TestTrue(TEXT("Deploy fusion"), F.Deploy(Gift.Id, {3, 2}) && F.Director->BeginCombat()))
	{
		return false;
	}
	F.HoldAI();
	F.Starter = F.Economy->Unit(Gift.Id);
	auto& Actor = *F.Starter;
	TestNotNull(TEXT("Origin ability active"), UGA_Human_CrystalMirror::Get(Actor));
	TestEqual(TEXT("Award after native initial mana"), Actor.Attributes().GetMana(), 40.f, .01f);
	TestEqual(TEXT("Earlier signets kept"), Actor.Attributes().GetSkillMultiplier(), 1.25f, .001f);
	FEGCombatEffects::State(Actor, Actor, EGTags::StateBlockManaGain, UGameplayEffect::INFINITE_DURATION);
	FEGCombatEffects::Signal(Actor, Actor, EGTags::EventCombatUltimateCast, 100.f);
	TestEqual(TEXT("No grant during blocked form"), Actor.Attributes().GetMana(), 40.f, .01f);
	FEGCombatEffects::Revoke(Actor, Actor, EGTags::StateBlockManaGain);
	TestEqual(TEXT("One deferred return when unlocked"), Actor.Attributes().GetMana(), 75.f, .01f);
	TestTrue(TEXT("Cleanup"), F.Close());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGStoryGrantContract, "ElyGambit.Contract.GAS.Rewards.Story",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGStoryGrantContract::RunTest(const FString&)
{
	FEGRewardFixture F;
	const FName Id(TEXT("Story"));
	if (!TestTrue(TEXT("All cards through claim ASC"),
				  F.Select(TEXT("Reverie"), {TEXT("Griseo"), TEXT("Elysia")}, TEXT("Stars")) && F.Route(Id)))
	{
		return false;
	}
	const auto& Party = F.Economy->Party();
	TestEqual(TEXT("Nine gifts"), Party.HandCount(), 9);
	TestEqual(TEXT("Roster expanded"), F.Economy->Wallet().Population, 9);
	int32 Advanced = 0;
	for (const auto& Member : Party.Records)
	{
		TestTrue(TEXT("Level floor and gift cost"), Member.Level >= 6 && Member.PaidCost == 0);
		if (Member.Card != Member.BaseCard)
		{
			++Advanced;
		}
	}
	TestEqual(TEXT("Promotion carries into new gifts"), Advanced, 2);
	const auto Check = F.Director->Checkpoint();
	if (!TestTrue(TEXT("Defeat and retry"), F.ResolveRound(false) && F.Director->RetryFinal()))
	{
		return false;
	}
	TestEqual(TEXT("No free money on retry"), F.Economy->Wallet().Gold, Check.Inventory.Wallet.Gold);
	TestEqual(TEXT("Ledger restored once"), F.Rewards->Read().GoldEarned.FindRef(TEXT("Reverie")), 3);
	TestTrue(TEXT("No gifts retained before reclaim"), F.Economy->Party().HandCount() == 0 && !F.Rewards->Owns(Id));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGUnityGrantContract, "ElyGambit.Contract.GAS.Rewards.Unity",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGUnityGrantContract::RunTest(const FString&)
{
	FEGRewardFixture F;
	const FName Id(TEXT("Unity"));
	if (!TestTrue(TEXT("Keep team through final route"),
				  F.Select(TEXT("Infinity"), {TEXT("Griseo"), TEXT("VillV")}, TEXT("LoveBeginning")) && F.Route(Id) &&
					  F.Fight()))
	{
		return false;
	}
	auto& Owner = F.Ally(0);
	const auto& Stats = Owner.Attributes();
	TestEqual(TEXT("Stacked multiplicative health"), Stats.GetMaxHealth(), Owner.Spec().Stats.MaxHealth * 1.25f,
			  .05f);
	TestEqual(TEXT("Damage attribute"), Stats.GetDamageMultiplier(), 1.35f, .01f);
	const auto Children = F.Battle->FindSummonsByTag(Owner.Id());
	if (!TestEqual(TEXT("Independent summon"), Children.Num(), 1))
	{
		return false;
	}
	TestEqual(TEXT("Knight inherits once"), Children[0]->Attributes().GetMaxHealth(),
			  Stats.GetMaxHealth() * Owner.Spec().Definition->AbilitySet->Value(TEXT("KnightHealthRatio")) * 1.25f, .05f);
	for (auto* Member : F.Battle->Team(EEGTeam::Allies))
	{
		TestEqual(TEXT("Damage covers assets and summons"), Member->Attributes().GetDamageMultiplier(), 1.35f, .01f);
	}
	F.Battle->Tick(4.f);
	const auto Hit = FEGCombatEffects::Damage(Owner, *F.Enemy, FEGDamageRequest(EGTags::DamageTypeBasic, 1.f));
	TestTrue(TEXT("Both damage contributions visible"),
			 Hit.Contributions.FindRef(Id) > 0.f && Hit.Contributions.FindRef(TEXT("Infinity")) > 0.f);
	TestTrue(TEXT("Revoke all grant handles"), F.Close());
	return true;
}

#endif
