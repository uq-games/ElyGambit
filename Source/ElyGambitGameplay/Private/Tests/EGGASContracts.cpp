#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/EGAbilityFixture.h"

#include "EGCombatMath.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGAttributesContract, "ElyGambit.Contract.GAS.MetaDamageHealingAndLayeredShield",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGAttributesContract::RunTest(const FString&)
{
	FEGAbilityFixture F;
	if (!TestTrue(TEXT("Launch with primary ability sets"), F.Begin()))
	{
		return false;
	}
	auto& Source = *F.Starter;
	auto& Target = *F.Enemy;
	auto* ASC = Target.GetAbilitySystemComponent();
	const auto& Stats = Target.Attributes();
	const auto& Attack = Source.Attributes();
	const float Start = Stats.GetHealth();
	const float Mana = Attack.GetMana();
	const float Expected = Attack.GetAttackPower() *
						   FEGCombatMath::DefenseFactor(EGGameData::Balance().DefenseConstant, Stats.GetDefense(), 1.f);
	const auto Hit = FEGCombatEffects::Damage(Source, Target, FEGDamageRequest(EGTags::DamageTypeBasic, 1.f));
	TestTrue(TEXT("Damage GE returns authoritative result"), Hit.bResolved && Hit.bBasic && !Hit.bLethal);
	TestEqual(TEXT("Snapshot attack vs live defense"), Hit.HealthLoss, Expected, .001f);
	TestEqual(TEXT("Actual HP loss"), Stats.GetHealth(), Start - Expected, .001f);
	TestEqual(TEXT("One hit mana award"), Attack.GetMana(), Mana + Attack.GetManaOnHit(), .001f);
	TestEqual(TEXT("One defense mana award"), Stats.GetMana(), Stats.GetManaOnDamage(), .001f);
	const auto Heal = FEGCombatEffects::Heal(Target, Target, Start * 2.f);
	TestEqual(TEXT("Only effective healing"), Heal.Healing, Expected, .001f);
	TestEqual(TEXT("No overheal"), Stats.GetHealth(), Start);
	const auto Late = FEGCombatEffects::Shield(Target, Target, 60.f, 12.f, EGTags::StateShieldDefault);
	const auto Soon = FEGCombatEffects::Shield(Target, Target, 40.f, 4.f, EGTags::StateShieldDefense);
	TestTrue(TEXT("Two active shield effects"), Late.IsValid() && Soon.IsValid());
	TestEqual(TEXT("Aggregated shields"), Stats.GetShield(), 100.f, .001f);
	const auto Partial = F.Fixed(Source, Target, 55.f);
	TestEqual(TEXT("First layer and part of second consumed"), Partial.Absorbed, 55.f, .001f);
	TestTrue(TEXT("Layer break separate from pool break"),
			 !Partial.bShieldBroken && Partial.BrokenShields.HasTagExact(EGTags::StateShieldDefense) &&
				 !ASC->GetActiveGameplayEffect(Soon));
	TestEqual(TEXT("Remainder stored inside active GAS spec"), Stats.GetShield(), 45.f, .001f);
	const auto Bypass = F.Fixed(Source, Target, 17.f, true);
	TestEqual(TEXT("True damage bypasses remaining shield"), Bypass.HealthLoss, 17.f, .001f);
	TestEqual(TEXT("Bypass preserves shield"), Stats.GetShield(), 45.f, .001f);
	const auto Bonus =
		FEGCombatEffects::Apply(Source, Source, UGE_EGBreakScale::StaticClass(), EGTags::EffectDamage, 1.f, 2.f);
	const auto Amplified = F.Fixed(Source, Target, 30.f);
	TestTrue(TEXT("Break from actual GAS shield multiplier"), Bonus.IsValid() && Amplified.bShieldBroken);
	TestEqual(TEXT("Bonus cannot spill into flesh"), Amplified.HealthLoss, 7.5f, .001f);
	TestEqual(TEXT("No phantom shield"), Stats.GetShield(), 0.f, .001f);
	TestTrue(TEXT("Revoke shield multiplier before checking expiry"),
			 Source.GetAbilitySystemComponent()->RemoveActiveGameplayEffect(Bonus));
	TestEqual(TEXT("No multiplier after removal"), Attack.GetShieldDamageMultiplier(), 1.f, .001f);
	const auto Expiring = FEGCombatEffects::Shield(Target, Target, 60.f, 3.f);
	const auto BeforeExpiry = F.Fixed(Source, Target, 15.f);
	TestEqual(TEXT("Unamplified loss"), BeforeExpiry.Absorbed, 15.f, .001f);
	TestEqual(TEXT("Expires with forty-five remaining"), Stats.GetShield(), 45.f, .001f);
	ASC->RemoveActiveGameplayEffect(Expiring);
	TestEqual(TEXT("Expiration consumes only this layer remainder"), Stats.GetShield(), 0.f, .001f);
	TestEqual(TEXT("Damage cleared"), Stats.GetIncomingDamage(), 0.f);
	TestEqual(TEXT("Healing cleared"), Stats.GetIncomingHealing(), 0.f);
	TestEqual(TEXT("Execution cleared"), Stats.GetIncomingTrueDamage(), 0.f);
	const auto* Totals = F.Battle->Stats().Find(Source.Id());
	if (!TestNotNull(TEXT("Damage record"), Totals))
	{
		return false;
	}
	TestEqual(TEXT("Only effective losses in ledger"), Totals->DamageDealt, Expected + 55.f + 17.f + 45.f + 7.5f + 15.f,
			  .01f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGFatalContract, "ElyGambit.Contract.GAS.FatalPreventionAndDeath",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGFatalContract::RunTest(const FString&)
{
	FEGAbilityFixture F;
	if (!TestTrue(TEXT("Battle"), F.Begin()))
	{
		return false;
	}
	auto& Target = *F.Enemy;
	auto* ASC = Target.GetAbilitySystemComponent();
	const auto Protection = FEGCombatEffects::State(Target, Target, EGTags::StatePreventDeath, 1.f);
	const auto Block = FEGCombatEffects::State(Target, Target, EGTags::StateBlockManaGain, 3.f);
	TestTrue(TEXT("GAS control state"), Protection.IsValid() && Block.IsValid());
	TestEqual(TEXT("No mana through block"), FEGCombatEffects::Mana(Target, Target, 50.f), 0.f);
	int32 FatalEvents = 0, Defeats = 0;
	const auto Fatal = ASC->GenericGameplayEventCallbacks.FindOrAdd(EGTags::EventCombatFatalDamage)
						   .AddLambda(
							   [&](const FGameplayEventData* Payload)
							   {
								   if (Payload && Payload->Instigator.Get() == &Target)
								   {
									   ++FatalEvents;
								   }
							   });
	const auto Lost = F.Battle->OnEliminated.AddLambda(
		[&](AEGChessUnit& Actor)
		{
			if (&Actor == &Target)
			{
				++Defeats;
			}
		});
	ON_SCOPE_EXIT
	{
		ASC->GenericGameplayEventCallbacks.FindOrAdd(EGTags::EventCombatFatalDamage).Remove(Fatal);
		F.Battle->OnEliminated.Remove(Lost);
	};
	const auto First = F.Fixed(*F.Starter, Target, 100000.f);
	TestTrue(TEXT("Survives under prevention tag"), First.bPrevented && !First.bLethal && Target.IsFighting());
	TestEqual(TEXT("Minimum remaining HP"), Target.Attributes().GetHealth(), 1.f);
	ASC->RemoveActiveGameplayEffect(Protection);
	const auto Second = F.Fixed(*F.Starter, Target, 100000.f);
	TestTrue(TEXT("Second fatal GE eliminates"), Second.bLethal && ASC->HasMatchingGameplayTag(EGTags::Dead));
	TestEqual(TEXT("Only one HP still attributable"), Second.HealthLoss, 1.f);
	TestFalse(TEXT("Postmortem damage refused"), F.Fixed(*F.Starter, Target, 1.f).bResolved);
	TestFalse(TEXT("Postmortem healing refused"), FEGCombatEffects::Heal(Target, Target, 1.f).bResolved);
	TestEqual(TEXT("Two fatal decisions"), FatalEvents, 2);
	TestEqual(TEXT("One defeat"), Defeats, 1);
	TestTrue(TEXT("No grants, ongoing effects or passive leases after death"),
			 ASC->GetActivatableAbilities().IsEmpty() && ASC->GetActiveEffects(FGameplayEffectQuery()).IsEmpty() &&
				 Target.GrantCount() == 0 && !ASC->HasMatchingGameplayTag(EGTags::StateBlockManaGain));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGCastContract, "ElyGambit.Contract.GAS.CostControlAndCommitOnce",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGCastContract::RunTest(const FString&)
{
	FEGAbilityFixture F;
	if (!TestTrue(TEXT("Battle"), F.Begin()))
	{
		return false;
	}
	auto& Tank = *F.Enemy;
	auto* ASC = Tank.GetAbilitySystemComponent();
	const auto& Stats = Tank.Attributes();
	TestFalse(TEXT("Cannot overspend"), ASC->TryActivateAbilitiesByTag(FGameplayTagContainer(EGTags::Ultimate), false));
	auto* Cast = F.Start(Tank);
	if (!TestNotNull(TEXT("Full mana grants ultimate"), Cast))
	{
		return false;
	}
	TestEqual(TEXT("GE debits full cost"), Stats.GetMana(), 0.f);
	TestTrue(TEXT("Cast tags"),
			 ASC->HasMatchingGameplayTag(EGTags::Casting) && ASC->HasMatchingGameplayTag(EGTags::Acting));
	FEGCombatEffects::Signal(Tank, Tank, EGTags::EventAnimHit, 1.f, F.Starter);
	TestFalse(TEXT("Payload cannot impersonate active cast"), Cast->HasCommittedImpact());
	const auto Disable = FEGCombatEffects::State(*F.Starter, Tank, EGTags::ControlStun, 2.f);
	TestTrue(TEXT("Stun cancels montage and tasks"), Disable.IsValid() && !Cast->IsActive() &&
														 !ASC->HasMatchingGameplayTag(EGTags::Casting) &&
														 !ASC->HasMatchingGameplayTag(EGTags::Acting));
	TestEqual(TEXT("Refund before release"), Stats.GetMana(), Stats.GetMaxMana());
	TestFalse(TEXT("Cannot cast while controlled"),
			  ASC->TryActivateAbilitiesByTag(FGameplayTagContainer(EGTags::Ultimate), false));
	ASC->RemoveActiveGameplayEffect(Disable);
	Cast = F.Start(Tank);
	if (!TestTrue(TEXT("One verified release"), F.Commit(Cast, false)))
	{
		return false;
	}
	const float Applied = Stats.GetShield();
	TestEqual(TEXT("Authored shield"), Applied, Stats.GetMaxHealth() * .3f, .01f);
	FEGCombatEffects::Signal(Tank, Tank, EGTags::EventAnimLaunch, 1.f, Cast);
	TestEqual(TEXT("No duplicate cast record"), F.Battle->Stats().FindChecked(Tank.Id()).Ultimates, 1);
	TestEqual(TEXT("One grant only"), Stats.GetShield(), Applied);
	Cast->K2_CancelAbility();
	TestEqual(TEXT("Committed cost is not refunded"), Stats.GetMana(), 0.f);
	const auto Round = F.Battle->RoundId();
	if (!TestTrue(TEXT("Settle"), F.Director->Concede() && F.Director->FinishSettlement(Round)))
	{
		return false;
	}
	TestTrue(TEXT("No stale objects or grants"),
			 F.Battle->Objects().IsEmpty() && F.Battle->Interceptors().Num() == 0 &&
				 F.Starter->GetAbilitySystemComponent()->GetActivatableAbilities().IsEmpty());
	return true;
}
#endif
