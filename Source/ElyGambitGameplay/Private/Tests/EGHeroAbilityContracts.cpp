#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/EGAbilityFixture.h"

#include "Abilities/GA_EdenAponia.h"
#include "Abilities/GA_Griseo.h"
#include "Abilities/GA_Sakura.h"
#include "GameplayEffect.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGRainContract, "ElyGambit.Contract.GAS.Heroes.Elysia",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGRainContract::RunTest(const FString&)
{
	FEGAbilityFixture F;
	if (!TestTrue(TEXT("Authored opening"), F.Begin()))
	{
		return false;
	}
	F.HoldAI();
	auto& Archer = *F.Starter;
	auto* Victim = F.Battle->Nearest(Archer, EEGTeam::Enemies);
	if (!TestNotNull(TEXT("Enemy in range"), Victim))
	{
		return false;
	}
	float Normal = 0.f;
	for (int32 I = 1; I <= 5; ++I)
	{
		const float Before = Victim->Attributes().GetHealth();
		if (!TestTrue(TEXT("Arrow action"), F.Commit(F.Start(Archer, false))))
		{
			return false;
		}
		TestEqual(TEXT("No instant double hit"), Victim->Attributes().GetHealth(), Before);
		F.Battle->Tick(.18f);
		const float Loss = Before - Victim->Attributes().GetHealth();
		if (I == 1)
		{
			Normal = Loss;
		}
		TestTrue(TEXT("Projectile reaches target"), Loss > 0.f);
		TestEqual(TEXT("Only fifth shot charged"), Loss, I == 5 ? Normal * 1.8f : Normal, .01f);
		TestEqual(TEXT("Seed cap"), Victim->GetAbilitySystemComponent()->GetTagCount(EGTags::StateFlowerSeed),
				  FMath::Min(4, I));
	}
	if (!TestTrue(TEXT("Rain cast"), F.Commit(F.Start(Archer))))
	{
		return false;
	}
	if (!TestTrue(TEXT("Ground area retained after cast"), F.Battle->Objects().Num() == 1))
	{
		return false;
	}
	const auto* Field = Cast<AEGDamageField>(F.Battle->Objects()[0]);
	if (!TestTrue(TEXT("Eight pulses"), Field && Field->Remaining() == 8))
	{
		return false;
	}
	const float Before = Victim->Attributes().GetHealth();
	F.Battle->Tick(.5f);
	const float First = Before - Victim->Attributes().GetHealth();
	TestFalse(TEXT("Seeds consumed"),
			  Victim->GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateFlowerSeed));
	const float SecondStart = Victim->Attributes().GetHealth();
	F.Battle->Tick(.5f);
	TestEqual(TEXT("Seeds empower one pulse only"), First, (SecondStart - Victim->Attributes().GetHealth()) * 1.8f,
			  .02f);
	F.Battle->Tick(3.05f);
	TestTrue(TEXT("Field finishes after final pulse"), F.Battle->Objects().IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGRebirthContract, "ElyGambit.Contract.GAS.Heroes.HuaAndCollapsedHua",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGRebirthContract::RunTest(const FString&)
{
	FEGAbilityFixture F;
	auto* Hero = F.WithHero(TEXT("Hua"));
	if (!TestNotNull(TEXT("First form"), Hero))
	{
		return false;
	}
	auto* Ascended = F.Add(TEXT("Hero_CollapsedHua"), *F.Starter, {0, 1});
	if (!TestNotNull(TEXT("Promoted form"), Ascended))
	{
		return false;
	}
	F.HoldAI();
	const auto Before = Hero->GroundPosition();
	const float HP = F.Enemy->Attributes().GetHealth();
	auto* Leap = F.Start(*Hero);
	if (!TestTrue(TEXT("Reserved landing without dropping aggro"), Leap && F.Nav->Reservations() == 1 &&
																	 Hero->CanBeTargeted()))
	{
		return false;
	}
	if (!TestTrue(TEXT("Leap damage"), F.Commit(Leap)))
	{
		return false;
	}
	TestTrue(TEXT("Landing committed once"), F.Nav->Reservations() == 0 && !Before.Equals(Hero->GroundPosition(), .1f));
	TestTrue(TEXT("Impact damages enemy"), F.Enemy->Attributes().GetHealth() < HP);
	const float Max = Ascended->Attributes().GetMaxHealth();
	auto* Burn = F.Start(*Ascended);
	if (!TestNotNull(TEXT("Burn"), Burn))
	{
		return false;
	}
	TestEqual(TEXT("Sacrifice pays current health"), Ascended->Attributes().GetHealth(), Max * .7f, .01f);
	Burn->K2_CancelAbility();
	TestEqual(TEXT("Pre-release cancellation restores health"), Ascended->Attributes().GetHealth(), Max, .01f);
	TestTrue(TEXT("Completed burn"), F.Commit(F.Start(*Ascended)));
	TestEqual(TEXT("Independent ally shield based on actual sacrifice"), F.Starter->Attributes().GetShield(),
			  Max * .15f, .02f);
	for (auto* Form : {Hero, Ascended})
	{
		const auto& Stats = Form->Attributes();
		const float Attack = Stats.GetAttackPower();
		const auto First = F.Fixed(*F.Enemy, *Form, Stats.GetMaxHealth() * 2.f, true);
		TestTrue(TEXT("Execution honors first revival"),
				 First.bPrevented && !First.bLethal && Form->IsFighting() && !Form->CanBeTargeted() && !Form->CanAct());
		F.Battle->Tick(1.9f);
		TestFalse(TEXT("Can not act during recovery"), Form->CanAct());
		F.Battle->Tick(.2f);
		TestTrue(TEXT("Resumed"), Form->CanBeTargeted() && Form->CanAct());
		TestEqual(TEXT("Half-health comeback"), Stats.GetHealth(), Stats.GetMaxHealth() * .5f, .01f);
		TestEqual(TEXT("Only promoted form gains power"), Stats.GetAttackPower(),
				  Attack * (Form == Ascended ? 1.25f : 1.f), .01f);
		TestTrue(TEXT("Second fatal blow sticks"), F.ExecuteHit(*Form, F.Battle->RoundId()));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGCompanionContract, "ElyGambit.Contract.GAS.Heroes.PardoAndCan",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGCompanionContract::RunTest(const FString&)
{
	FEGAbilityFixture F;
	auto* Owner = F.WithHero(TEXT("Pardo"));
	if (!TestNotNull(TEXT("A deployed card owns the reward"), Owner))
	{
		return false;
	}
	F.HoldAI();
	const int32 Before = F.Economy->Wallet().Gold;
	const FName Key = Owner->Spec().Definition->HeroTag.GetTagName();
	for (int32 I = 1; I <= 10; ++I)
	{
		FEGDamageRequest Attack(EGTags::DamageTypeBasic, 0.f, 2.f);
		const auto Receipt = FEGCombatEffects::Damage(*Owner, *F.Enemy, Attack);
		TestTrue(TEXT("Effective hit"), Receipt.Hit());
		TestEqual(TEXT("Exactly one coin after five hits"), F.Battle->PendingGold().FindRef(Key), I >= 5 ? 1 : 0);
	}
	TestEqual(TEXT("No wallet write during combat"), F.Economy->Wallet().Gold, Before);
	if (!TestTrue(TEXT("Throw"), F.Commit(F.Start(*Owner))))
	{
		return false;
	}
	TestTrue(TEXT("No duplicate during flight"), F.Battle->FindSummonsByTag(Owner->Id()).IsEmpty());
	F.Battle->Tick(.45f);
	auto Pets = F.Battle->FindSummonsByTag(Owner->Id());
	if (!TestTrue(TEXT("One pet on arrival"), Pets.Num() == 1))
	{
		return false;
	}
	auto* Pet = Pets[0];
	F.HoldAI();
	TestTrue(TEXT("Can gets its own basic and a reversible aura"),
			 Pet->GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateCanHaste) &&
				 Pet->Attributes().GetAttackSpeed() > Pet->Spec().Stats.AttackSpeed);
	// Its landing is already a legal melee cell. The arrival tick can start the attack.
	UEGGameplayAbility* Bite = nullptr;
	for (const auto& Spec : Pet->GetAbilitySystemComponent()->GetActivatableAbilities())
	{
		auto* Active = Cast<UEGGameplayAbility>(Spec.GetPrimaryInstance());
		if (Active && Active->IsActive() && Active->Action() == EGTags::BasicAttack)
		{
			Bite = Active;
			break;
		}
	}
	if (!Bite)
	{
		Bite = F.Start(*Pet, false);
	}
	TestTrue(TEXT("Pet basic activated from a legal landing"),
			 Bite && Bite->Target() && F.Nav->InAttackRange(*Pet, *Bite->Target()) && F.Commit(Bite));
	if (!TestTrue(TEXT("Relay"), F.Commit(F.Start(*Owner))))
	{
		return false;
	}
	F.Battle->Tick(.45f);
	TestTrue(TEXT("Second throw reuses the same actor"), Pets == F.Battle->FindSummonsByTag(Owner->Id()));
	const auto Round = F.Battle->RoundId();
	if (!TestTrue(TEXT("Settle"), F.Director->Concede() && F.Director->FinishSettlement(Round)))
	{
		return false;
	}
	TestEqual(TEXT("One bonus on top of normal income"), F.Economy->Wallet().Gold,
			  Before + F.Campaign->Stage(1)->Income + 1);
	TestFalse(TEXT("Receipt cannot be spent twice"), F.Director->FinishSettlement(Round));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGKnightContract, "ElyGambit.Contract.GAS.Heroes.GriseoAdultAndKnight",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGKnightContract::RunTest(const FString&)
{
	FEGAbilityFixture F;
	auto* Artist = F.WithHero(TEXT("Griseo"));
	if (!TestNotNull(TEXT("Artist"), Artist))
	{
		return false;
	}
	auto* Adult = F.Add(TEXT("Hero_GriseoAdult"), *F.Starter, {1, 1});
	if (!TestNotNull(TEXT("Adult"), Adult))
	{
		return false;
	}
	F.HoldAI();
	auto Children = F.Battle->FindSummonsByTag(Artist->Id());
	auto Upgraded = F.Battle->FindSummonsByTag(Adult->Id());
	if (!TestTrue(TEXT("Exactly one knight each"), Children.Num() == 1 && Upgraded.Num() == 1))
	{
		return false;
	}
	auto* Knight = Upgraded[0];
	auto* ASC = Artist->GetAbilitySystemComponent();
	TestTrue(TEXT("Aura granted"), ASC->HasMatchingGameplayTag(EGTags::StateKnightAura));
	TestEqual(TEXT("Aura scale"), Artist->Attributes().GetAttackSpeed(), Artist->Spec().Stats.AttackSpeed * 1.1f,
			  .001f);
	const auto First = F.Fixed(*F.Enemy, *Artist, 100.f);
	TestTrue(TEXT("Bubble consumes a damage event"), First.bResolved && First.bPrevented && First.HealthLoss == 0.f &&
														 !ASC->HasMatchingGameplayTag(EGTags::StateBubble) &&
														 ASC->HasMatchingGameplayTag(EGTags::StateBubbleGuard));
	const auto Second = F.Fixed(*F.Enemy, *Artist, 100.f);
	TestEqual(TEXT("Break mitigation"), Second.HealthLoss, 70.f, .01f);
	if (!TestTrue(TEXT("Painting field"), F.Commit(F.Start(*Artist))))
	{
		return false;
	}
	TestTrue(TEXT("Bubble refreshed"), ASC->HasMatchingGameplayTag(EGTags::StateBubble));
	TestTrue(TEXT("Standing inside field"), ASC->HasMatchingGameplayTag(EGTags::StatePaintGuard));
	Artist->SetActorLocation(Artist->GetActorLocation() + FVector(1200., 0, 0));
	F.Battle->Tick(.05f);
	TestFalse(TEXT("Leaving field removes only field effect"), ASC->HasMatchingGameplayTag(EGTags::StatePaintGuard));
	TestTrue(TEXT("Meteor"), F.Commit(F.Start(*Adult)));
	TestTrue(TEXT("Team gains meteor haste"), ASC->HasMatchingGameplayTag(EGTags::StateMeteorHaste));
	if (!TestTrue(TEXT("Summoner dies"), F.ExecuteHit(*Adult, F.Battle->RoundId())))
	{
		return false;
	}
	TestTrue(TEXT("Knight and its aura survive summoner"),
			 Knight->IsFighting() && ASC->HasMatchingGameplayTag(EGTags::StateKnightAura));
	F.Near(*Knight, *F.Enemy);
	TestTrue(TEXT("Knight attacks"), F.Commit(F.Start(*Knight, false)));
	TestTrue(TEXT("Knight defeated"), F.ExecuteHit(*Knight, F.Battle->RoundId()));
	TestFalse(TEXT("Aura ends with knight"), ASC->HasMatchingGameplayTag(EGTags::StateKnightAura));
	return true;
}
#endif
