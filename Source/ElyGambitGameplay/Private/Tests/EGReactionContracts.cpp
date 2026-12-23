#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/EGAbilityFixture.h"
#include "Abilities/GA_EdenAponia.h"
#include "Abilities/GA_Sakura.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGLinkContract, "ElyGambit.Contract.GAS.Heroes.MobiusNonRecursiveLink",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGLinkContract::RunTest(const FString&)
{
	FEGAbilityFixture F;
	auto* Hero = F.WithHero(TEXT("Mobius"));
	if (!TestNotNull(TEXT("Caster"), Hero))
	{
		return false;
	}
	F.HoldAI();
	auto& Enemy = *F.Enemy;
	F.Near(*Hero, Enemy, 450.f);
	if (!TestTrue(TEXT("Normal attack"), F.Commit(F.Start(*Hero, false))))
	{
		return false;
	}
	F.Battle->Tick(.35f);
	auto* Partner = F.Battle->Nearest(Enemy, EEGTeam::Enemies);
	if (!TestTrue(TEXT("Two marked enemies"),
				  Partner && Enemy.GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateLink) &&
					  Partner->GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateLink)))
	{
		return false;
	}
	int32 Pulses = 0;
	const auto Listener = F.Battle->OnCombatResolved.AddLambda(
		[&](AEGChessUnit&, AEGChessUnit&, const FEGCombatResolution& R)
		{
			if (R.Cause == EGTags::DamageTypeLinked)
			{
				++Pulses;
			}
		});
	ON_SCOPE_EXIT
	{
		F.Battle->OnCombatResolved.Remove(Listener);
	};
	const float Previous = Partner->Attributes().GetHealth();
	auto Layer = FEGCombatEffects::Shield(Enemy, Enemy, 120.f, 4.f);
	const auto Hit = F.Fixed(*F.Starter, Enemy, 100.f);
	TestEqual(TEXT("No propagation from shield"), Hit.HealthLoss, 0.f);
	TestEqual(TEXT("No proc for absorbed damage"), Pulses, 0);
	Enemy.GetAbilitySystemComponent()->RemoveActiveGameplayEffect(Layer);
	F.Fixed(*F.Starter, Enemy, 100.f);
	TestEqual(TEXT("One fifth life damage"), Previous - Partner->Attributes().GetHealth(), 20.f, .01f);
	TestEqual(TEXT("Linked damage cannot link again"), Pulses, 1);
	F.Fixed(*F.Starter, Enemy, 50.f, true);
	TestEqual(TEXT("Execution excluded from link"), Pulses, 1);
	F.Near(*Partner, Enemy, 220.f);
	if (!TestTrue(TEXT("Ultimate links surviving group"), F.Commit(F.Start(*Hero))))
	{
		return false;
	}
	TestTrue(TEXT("Group cannot be replaced by normal link"),
			 Enemy.GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateChainGroup) &&
				 Partner->GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateChainGroup));
	F.ExecuteHit(*Hero, F.Battle->RoundId());
	TestFalse(TEXT("Link removed with ability"),
			  Partner->GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateLink));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGSlashContract, "ElyGambit.Contract.GAS.Heroes.SakuraFacingAndExecution",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGSlashContract::RunTest(const FString&)
{
	FEGAbilityFixture F;
	auto* Hero = F.WithHero(TEXT("Sakura"));
	if (!TestNotNull(TEXT("Caster"), Hero))
	{
		return false;
	}
	F.HoldAI();
	auto* Enemy = F.Enemy;
	auto* Rear = F.Battle->Nearest(*Enemy, EEGTeam::Enemies);
	if (!TestNotNull(TEXT("Additional target"), Rear))
	{
		return false;
	}
	F.Near(*Hero, *Enemy, 190.f);
	F.Near(*Rear, *Hero, 240.f);
	const auto Hit = FEGDamageRequest(EGTags::DamageTypeBasic, 1.f);
	TestTrue(TEXT("Back hits cannot be dodged"), FEGCombatEffects::Damage(*Rear, *Hero, Hit).Hit());
	const auto Avoided = FEGCombatEffects::Damage(*Enemy, *Hero, Hit);
	TestTrue(TEXT("First frontal hit evaded"), Avoided.bResolved && Avoided.bEvaded && !Avoided.Hit());
	TestTrue(TEXT("Cooldown prevents second evade"), FEGCombatEffects::Damage(*Enemy, *Hero, Hit).Hit());
	const float Before = Enemy->Attributes().GetHealth();
	if (!TestTrue(TEXT("Counter cast"), F.Commit(F.Start(*Hero, false))))
	{
		return false;
	}
	F.Battle->Tick(.34f);
	TestEqual(TEXT("Delayed cut not immediate"), Enemy->Attributes().GetHealth(), Before);
	F.Battle->Tick(.02f);
	TestTrue(TEXT("Marked counter resolves"), Enemy->Attributes().GetHealth() < Before);
	F.Fixed(*Hero, *Enemy, Enemy->Attributes().GetHealth() - 10.f, true);
	FEGCombatEffects::Shield(*Enemy, *Enemy, 500.f, 5.f);
	const float RearHealth = Rear->Attributes().GetHealth();
	if (!TestTrue(TEXT("Fan cast"), F.Commit(F.Start(*Hero))))
	{
		return false;
	}
	TestTrue(TEXT("Fan retains marked victims"), Enemy->IsFighting());
	F.Battle->Tick(.36f);
	TestTrue(TEXT("Executes through shield"), Enemy->IsEliminated());
	TestEqual(TEXT("Rear unaffected"), Rear->Attributes().GetHealth(), RearHealth);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGDisciplineContract, "ElyGambit.Contract.GAS.Heroes.AponiaDiscipline",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGDisciplineContract::RunTest(const FString&)
{
	FEGAbilityFixture F;
	auto* Hero = F.WithHero(TEXT("Aponia"));
	if (!TestNotNull(TEXT("Caster"), Hero))
	{
		return false;
	}
	F.HoldAI();
	auto* ASC = Hero->GetAbilitySystemComponent();
	const float Before = Hero->Attributes().GetMana();
	for (int32 I = 0; I < 8; ++I)
	{
		FEGCombatEffects::Damage(*F.Starter, *F.Enemy, FEGDamageRequest(EGTags::DamageTypeBasic, 0.f, 1.f));
	}
	TestEqual(TEXT("Discipline capped at six grants"), ASC->GetTagCount(EGTags::StateDiscipline), 6);
	TestEqual(TEXT("Mana from real ally hits"), Hero->Attributes().GetMana(), Before + 16.f, .01f);
	if (!TestTrue(TEXT("Judgment"), F.Commit(F.Start(*Hero))))
	{
		return false;
	}
	TestFalse(TEXT("Stacks consumed"), ASC->HasMatchingGameplayTag(EGTags::StateDiscipline));
	TestTrue(TEXT("Judgment locks actions but retains targetability"),
			 ASC->HasMatchingGameplayTag(EGTags::StateJudgment) && ASC->HasMatchingGameplayTag(EGTags::Acting) &&
				 Hero->CanBeTargeted() && F.Fixed(*F.Enemy, *Hero, 10.f).HealthLoss > 0.f);
	const float InitialDamage = F.Battle->Stats().FindChecked(Hero->Id()).DamageDealt;
	F.Battle->Tick(3.95f);
	const float Penalties = F.Battle->Stats().FindChecked(Hero->Id()).DamageDealt;
	TestTrue(TEXT("Accumulated penalties released"), Penalties > InitialDamage);
	F.Battle->Tick(.1f);
	TestTrue(TEXT("Final judgment plus recovery"),
			 Hero->CanBeTargeted() && F.Battle->Stats().FindChecked(Hero->Id()).DamageDealt > Penalties &&
				 !ASC->HasMatchingGameplayTag(EGTags::Acting));
	return true;
}

struct FEGSongRun
{
	FEGAbilityFixture F;
	float InitialMana = 0.f;
	int32 Steps = 0;
};

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FEGSongTick, TSharedPtr<FEGSongRun>, Run, FAutomationTestBase*, Test);
bool FEGSongTick::Update()
{
	auto& F = Run->F;
	F.World->Tick(LEVELTICK_All, .1f);
	if (++Run->Steps < 14)
	{
		return false;
	}
	Test->TestEqual(TEXT("One period restored through the mana GE"), F.Starter->Attributes().GetMana(),
					Run->InitialMana + 3.f, .001f);
	Test->TestTrue(TEXT("Active gameplay effect still present"),
				   F.Starter->GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateSong));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGConcertContract, "ElyGambit.Contract.GAS.Heroes.EdenNotesAndPeriodicSong",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGConcertContract::RunTest(const FString&)
{
	auto Run = MakeShared<FEGSongRun>();
	auto& F = Run->F;
	auto* Hero = F.WithHero(TEXT("Eden"));
	if (!TestNotNull(TEXT("Caster"), Hero))
	{
		return false;
	}
	F.HoldAI();
	const float Initial = F.Starter->Attributes().GetMana();
	for (int32 I = 0; I < 3; ++I)
	{
		FEGCombatEffects::Damage(*Hero, *F.Enemy, FEGDamageRequest(EGTags::DamageTypeBasic, 0.f, 1.f));
	}
	TestEqual(TEXT("Third effective hit pays note"), F.Starter->Attributes().GetMana(), Initial + 10.f, .01f);
	F.Fixed(*F.Enemy, *F.Starter, 100.f);
	if (!TestTrue(TEXT("Concerto"), F.Commit(F.Start(*Hero))))
	{
		return false;
	}
	TestEqual(TEXT("Heals nearby heroes"), F.Starter->Attributes().GetHealth(), F.Starter->Attributes().GetMaxHealth(),
			  .01f);
	TestFalse(TEXT("No instant song tick"), F.Starter->Attributes().GetMana() > Initial + 10.001f);
	Run->InitialMana = F.Starter->Attributes().GetMana();
	ADD_LATENT_AUTOMATION_COMMAND(FEGSongTick(Run, this));
	return true;
}
#endif
