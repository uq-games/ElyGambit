#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/EGAbilityFixture.h"
#include "Abilities/GA_VillV.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGMountContract, "ElyGambit.Contract.GAS.Heroes.VillV",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGMountContract::RunTest(const FString&)
{
	FEGAbilityFixture F;
	auto* Hero = F.WithHero(TEXT("VillV"));
	if (!TestNotNull(TEXT("Deploy a pilot and two independent occupants"), Hero))
	{
		return false;
	}
	F.HoldAI();
	const auto Parts = F.Battle->FindSummonsByTag(Hero->Id());
	if (!TestEqual(TEXT("Two device actors"), Parts.Num(), 2))
	{
		return false;
	}
	auto* Gun = Cast<AEGVillVEmplacement>(Parts[0]);
	auto* Cannon = Cast<AEGVillVEmplacement>(Parts[1]);
	auto* Pilot = UGA_VillV_Pilot::Get(*Hero);
	if (!TestTrue(TEXT("Authored actor classes and passive"), Gun && Cannon && Pilot && Cannon->IsCannon()))
	{
		return false;
	}
	TestFalse(TEXT("Cannot shoot before first mount"), F.Start(*Hero, false) != nullptr);
	TestFalse(TEXT("Pilot is never a third target"), Hero->CanBeTargeted());
	TestEqual(TEXT("Separate half health hull"), Gun->Attributes().GetMaxHealth(),
			  Hero->Attributes().GetMaxHealth() * .5f);
	TestFalse(TEXT("Devices reject crowd control"),
			  FEGCombatEffects::State(*F.Enemy, *Cannon, EGTags::ControlStun, 5.f).IsValid());
	F.Battle->Tick(2.f);
	TestTrue(TEXT("Pilot walks into the first device"),
			 Gun->Occupied() && !Cannon->Occupied() && Hero->GroundPosition().Equals(Gun->GroundPosition(), 1.f));
	const float Initial = Hero->Attributes().GetMana();
	if (!TestTrue(TEXT("Volley"), F.Commit(F.Start(*Hero, false))))
	{
		return false;
	}
	TestEqual(TEXT("Three independent projectiles"), F.Battle->Objects().Num(), 3);
	F.Battle->Tick(.35f);
	TestEqual(TEXT("One basic credit"), F.Battle->Stats().FindChecked(Hero->Id()).BasicHits, 1);
	TestEqual(TEXT("One mana grant"), Hero->Attributes().GetMana(), Initial + Hero->Attributes().GetManaOnHit());
	if (!TestTrue(TEXT("Switch cast"), F.Commit(F.Start(*Hero))))
	{
		return false;
	}
	TestTrue(TEXT("In transit has no firing seat"), !Gun->Occupied() && !Cannon->Occupied());
	F.Battle->Tick(.6f);
	TestTrue(TEXT("Leap and power up"),
			 Pilot->Mount() == Cannon &&
				 Hero->GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateMountPower));
	auto* Main = F.Battle->Nearest(*Hero, EEGTeam::Enemies);
	const auto Enemies = F.Battle->Team(EEGTeam::Enemies);
	auto* Other = Enemies.FindByPredicate([Main](auto* Target) { return Target != Main; });
	if (!Main || !TestNotNull(TEXT("Splash candidate"), Other))
	{
		return false;
	}
	F.Near(**Other, *Main);
	const float Hp = (*Other)->Attributes().GetHealth();
	const float Front = Main->Attributes().GetHealth();
	if (!TestTrue(TEXT("Powered cannon"), F.Commit(F.Start(*Hero, false))))
	{
		return false;
	}
	F.Battle->Tick(.2f);
	TestTrue(TEXT("Splash and primary hit"),
			 (*Other)->Attributes().GetHealth() < Hp && Main->Attributes().GetHealth() < Front);
	TestFalse(TEXT("One charge spent"),
			  Hero->GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateMountPower));
	TestTrue(TEXT("Destroy selected device"), F.ExecuteHit(*Cannon, F.Battle->RoundId()));
	F.Battle->Tick(.6f);
	TestTrue(TEXT("Automatic remount"), Gun->Occupied() && Hero->IsFighting());
	TestTrue(TEXT("One device still allows upgrade"),
			 F.Commit(F.Start(*Hero)) && Gun->Occupied() &&
				 Hero->GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateMountPower));
	TestTrue(TEXT("Last device eliminated"), F.ExecuteHit(*Gun, F.Battle->RoundId()));
	TestTrue(TEXT("Pilot retires through GAS and releases grants"), Hero->IsEliminated() && Hero->GrantCount() == 0);
	return true;
}
#endif
