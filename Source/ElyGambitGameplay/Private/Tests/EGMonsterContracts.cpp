#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/EGAbilityFixture.h"
#include "Abilities/GA_Monsters.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGMonsterContract, "ElyGambit.Contract.GAS.Monsters.ProjectileHasteHealAndSeed",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGMonsterContract::RunTest(const FString&)
{
	FEGAbilityFixture F;
	if (!TestTrue(TEXT("Round"), F.Begin()))
	{
		return false;
	}
	auto& Tank = *F.Enemy;
	auto& Player = *F.Starter;
	auto* Eye = F.Add(TEXT("Monster_Eye"), Tank, {4, 4});
	auto* Spore = F.Add(TEXT("Monster_Spore"), Tank, {2, 5});
	auto* Flower = F.Add(TEXT("Monster_Flower"), Tank, {5, 5});
	if (!TestTrue(TEXT("Live primary asset summons"), Eye && Spore && Flower))
	{
		return false;
	}
	TestTrue(TEXT("Ownership and attribution via IDs"),
			 Eye->Spec().OwnerId == Tank.Id() && Eye->Spec().CreditId == Tank.Id() &&
				 F.Battle->FindSummonsByTag(Tank.Id(), Eye->Spec().Definition->HeroTag).Num() == 1);
	TestTrue(TEXT("Chest family"), F.Commit(F.Start(Tank)) && Tank.Attributes().GetShield() > 0.f);
	const float Lost = F.Fixed(Player, Tank, 200.f, true).HealthLoss;
	F.Near(*Spore, Tank, 350.f);
	auto* Mend = F.Start(*Spore, false);
	if (!TestTrue(TEXT("Selects injured ally"), Mend && Mend->Target() == &Tank && F.Commit(Mend)))
	{
		return false;
	}
	const float Heal = Tank.Attributes().GetMaxHealth() * .08f;
	TestEqual(TEXT("Effective heal"), Tank.Attributes().GetHealth(), Tank.Attributes().GetMaxHealth() - Lost + Heal,
			  .02f);
	TestEqual(TEXT("Successful support basic restores mana"), Spore->Attributes().GetMana(),
			  Spore->Attributes().GetManaOnHit(), .01f);
	const float OldHaste = Tank.Attributes().GetAttackSpeed();
	if (!TestTrue(TEXT("Team speed"), F.Commit(F.Start(*Spore))))
	{
		return false;
	}
	TestEqual(TEXT("Ongoing GAS modifier"), Tank.Attributes().GetAttackSpeed(), OldHaste * 1.25f, .001f);
	TestTrue(TEXT("Applies across faction only"),
			 Eye->GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateHaste) &&
				 !Player.GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateHaste));

	F.Near(*Eye, Player, 350.f);
	const float Before = Player.Attributes().GetHealth();
	auto* Shot = F.Start(*Eye);
	if (!TestTrue(TEXT("Enhanced shot task"), Shot && Shot->IsA<UGA_Eye_EnhancedShot>() && F.Commit(Shot)))
	{
		return false;
	}
	TestEqual(TEXT("No damage before arrival"), Player.Attributes().GetHealth(), Before);
	if (!TestTrue(TEXT("One projectile"), F.Battle->Objects().Num() == 1))
	{
		return false;
	}
	const auto* Flight = Cast<AEGCombatProjectile>(F.Battle->Objects()[0]);
	if (!TestTrue(TEXT("Tracks real victim"), Flight && Flight->Target() == &Player))
	{
		return false;
	}
	F.Battle->Tick(Flight->Duration() + .01f);
	TestTrue(TEXT("Impact removes projectile"),
			 Player.Attributes().GetHealth() < Before && F.Battle->Objects().IsEmpty());
	TestTrue(TEXT("Credit assigned to controller"), F.Battle->Stats().FindChecked(Tank.Id()).DamageDealt > 0.f);

	Flower->GetAbilitySystemComponent()->CancelAllAbilities();
	const float Mid = Player.Attributes().GetHealth();
	auto* Seed = F.Start(*Flower);
	if (!TestTrue(TEXT("Delayed seed"), Seed && Seed->IsA<UGA_Flower_CrystalSeed>() && F.Commit(Seed)))
	{
		return false;
	}
	if (!TestTrue(TEXT("One telegraph"), F.Battle->Objects().Num() == 1))
	{
		return false;
	}
	const auto* Field = Cast<AEGDamageField>(F.Battle->Objects()[0]);
	if (!TestTrue(TEXT("Seed geometry"),
				  Field && Field->Remaining() == 1 && FMath::IsNearlyEqual(Field->Radius(), F.Grid->CellWidth)))
	{
		return false;
	}
	const float Delay = Field->TimeToPulse();
	F.Battle->Tick(Delay - .05f);
	TestEqual(TEXT("Telegraph never deals early damage"), Player.Attributes().GetHealth(), Mid);
	F.Battle->Tick(.1f);
	TestTrue(TEXT("One pulse at impact"), Player.Attributes().GetHealth() < Mid && F.Battle->Objects().IsEmpty());
	const auto Round = F.Battle->RoundId();
	if (!TestTrue(TEXT("Clean settlement"), F.Director->Concede() && F.Director->FinishSettlement(Round)))
	{
		return false;
	}
	TestFalse(TEXT("No leaked summon"), IsValid(Spore) || IsValid(Eye) || IsValid(Flower));
	return true;
}
#endif
