#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/EGAbilityFixture.h"
#include "EngineUtils.h"

#include "Abilities/GA_Human.h"
#include "Abilities/GA_EdenAponia.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGChargeContract, "ElyGambit.Contract.GAS.Heroes.HumanBowAndEntry",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGChargeContract::RunTest(const FString&)
{
	FEGAbilityFixture F;
	if (!F.Begin())
	{
		return false;
	}
	auto* Hero = F.Add(TEXT("Hero_Human"), *F.Starter, {2, 2});
	if (!TestNotNull(TEXT("Awakened form"), Hero))
	{
		return false;
	}
	F.HoldAI();
	const auto& Stats = Hero->Attributes();
	TestEqual(TEXT("Opening mana"), Stats.GetMana(), 20.f);
	TestEqual(TEXT("Crystal mirror"), Stats.GetShield(), Stats.GetMaxHealth() * .2f, .01f);
	auto* First = F.Battle->Nearest(*Hero, EEGTeam::Enemies);
	auto* Behind = F.Battle->Nearest(*First, EEGTeam::Enemies);
	if (!TestNotNull(TEXT("Second opponent"), Behind))
	{
		return false;
	}
	F.Near(*Hero, *First, 300.f);
	F.Near(*Behind, *First, -350.f);
	FEGCombatEffects::Shield(*First, *First, 2000.f, 25.f);
	const float Before = Behind->Attributes().GetHealth();
	for (int32 I = 0; I < 5; ++I)
	{
		if (!TestTrue(TEXT("Release bow"), F.Commit(F.Start(*Hero, false))))
		{
			return false;
		}
		F.Battle->Tick(.5f);
		TestEqual(TEXT("Mana per completed bow, never per victim"), Stats.GetMana(), 30.f + 10.f * I, .01f);
		TestEqual(TEXT("Fifth arrow pierces"), Before > Behind->Attributes().GetHealth(), I == 4);
	}
	FGuid Token;
	int32 Ended = 0;
	F.Battle->OnBeginInterlude.BindLambda(
		[&](FGuid Id, AEGChessUnit& Caster, FGameplayTag Cue)
		{
			Token = Id;
			return &Caster == Hero && Cue.IsValid();
		});
	const auto End = F.Battle->OnEndInterlude.AddLambda(
		[&](FGuid Id)
		{
			if (Token == Id)
			{
				++Ended;
			}
		});
	ON_SCOPE_EXIT
	{
		F.Battle->OnBeginInterlude.Unbind();
		F.Battle->OnEndInterlude.Remove(End);
	};
	auto* Entry = F.Start(*Hero);
	if (!TestTrue(TEXT("Entry acquired a pause token"), Entry && Token.IsValid() && F.Battle->Suspended()))
	{
		return false;
	}
	const auto Surface = [&F, Hero]() -> AEGStarSeaField*
	{
		for (TActorIterator<AEGStarSeaField> It(F.World); It; ++It)
		{
			if (IsValid(*It) && It->GetOwner() == Hero)
			{
				return *It;
			}
		}
		return nullptr;
	};
	auto* FirstSurface = Surface();
	TestTrue(TEXT("Visible field created before camera return without spending Origin"),
			 FirstSurface && FirstSurface->Remaining() == 0.f && !UGA_Human_CrystalMirror::Get(*Hero)->InOrigin());
	const auto Old = Token;
	const auto Time = F.Battle->Elapsed();
	F.Battle->Tick(1.f);
	TestEqual(TEXT("Paused combat clock"), F.Battle->Elapsed(), Time);
	Entry->K2_CancelAbility();
	TestTrue(TEXT("Cancelling a paused transform removes its field"), !IsValid(FirstSurface) && !Surface());
	TestEqual(TEXT("Cancel returned cost"), Stats.GetMana(), Stats.GetMaxMana());
	TestTrue(TEXT("Release on cancel"), !F.Battle->Suspended() && Ended == 1);
	Entry = F.Start(*Hero);
	if (!Entry)
	{
		return false;
	}
	TestFalse(TEXT("Stale media callback rejected"), F.Battle->ReleaseInterlude(Old));
	TestTrue(TEXT("Only owning movie can resume"), F.Battle->Suspended() && F.Battle->ReleaseInterlude(Token));
	TestTrue(TEXT("Entry remains a valid damage target after the movie"),
			 Hero->CanBeTargeted() && !Hero->GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateInvulnerable));
	TestTrue(TEXT("No early finisher or Origin on resume"),
			 Surface() && Surface()->Remaining() == 0.f &&
			 !Hero->GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateFinisherReady) &&
			 !UGA_Human_CrystalMirror::Get(*Hero)->InOrigin());
	F.Commit(Entry);
	TestEqual(TEXT("No post-release refund"), Stats.GetMana(), 0.f);
	TestFalse(TEXT("Cancellation does not leak a form"),
			  Hero->GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateBlockManaGain));
	return true;
}

struct FEGOriginRun
{
	FEGAbilityFixture F;
	AEGChessUnit* Hero = nullptr;
	int32 Steps = 0;
};

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FEGOriginTick, TSharedPtr<FEGOriginRun>, Run, FAutomationTestBase*,
											   Test);

bool FEGOriginTick::Update()
{
	auto& F = Run->F;
	auto& Hero = *Run->Hero;
	auto* ASC = Hero.GetAbilitySystemComponent();
	F.World->Tick(LEVELTICK_All, .1f);
	if (++Run->Steps < 15)
	{
		return false;
	}
	auto* Phase = UGA_Human_CrystalMirror::Get(Hero);
	if (!Test->TestTrue(TEXT("Normal recovery starts Star Sea"), Phase && Phase->InOrigin()))
	{
		return true;
	}
	Test->TestTrue(TEXT("Periodic provider active"), ASC->HasMatchingGameplayTag(EGTags::StateSong));
	Test->TestEqual(TEXT("Periodic mana blocked"), Hero.Attributes().GetMana(), 0.f, .001f);
	Test->TestEqual(TEXT("Direct mana blocked"), FEGCombatEffects::Mana(*F.Starter, Hero, 20.f), 0.f);
	Test->TestFalse(TEXT("Immune to control"),
					FEGCombatEffects::State(*F.Enemy, Hero, EGTags::ControlFreeze, 3.f).IsValid());
	int32 Contacts = 0;
	const auto Listener = F.Battle->OnCombatResolved.AddLambda(
		[&](AEGChessUnit& From, AEGChessUnit& To, const FEGCombatResolution& Hit)
		{
			if (&From == &Hero && &To == F.Enemy && Hit.Hit())
			{
				++Contacts;
			}
		});
	ON_SCOPE_EXIT
	{
		F.Battle->OnCombatResolved.Remove(Listener);
	};
	Test->TestTrue(TEXT("Scepter"), F.Commit(F.Start(Hero, false)));
	Test->TestEqual(TEXT("First contact"), Contacts, 1);
	F.Battle->Tick(.3f);
	Test->TestEqual(TEXT("Two trailing contacts"), Contacts, 3);
	F.Battle->Tick(8.1f);
	auto* Spec = ASC->FindAbilitySpecFromClass(UGA_Human_Finisher::StaticClass());
	auto* CastAbility = Spec ? Cast<UGA_Human_Finisher>(Spec->GetPrimaryInstance()) : nullptr;
	if (!Test->TestTrue(TEXT("Field starts one finisher"), CastAbility && CastAbility->IsActive()))
	{
		return true;
	}
	Test->TestTrue(TEXT("Finisher retains targetability without immunity"),
				   Hero.CanBeTargeted() && !ASC->HasMatchingGameplayTag(EGTags::StateInvulnerable));
	const auto Health = F.Enemy->Attributes().GetShield() + F.Enemy->Attributes().GetHealth();
	if (!Test->TestTrue(TEXT("Finisher impact"), F.Commit(CastAbility)))
	{
		return true;
	}
	Test->TestTrue(TEXT("Manta hit"), F.Enemy->Attributes().GetShield() + F.Enemy->Attributes().GetHealth() < Health);
	Test->TestTrue(TEXT("Back to bow"), !Phase->InOrigin() && Phase->Index() == 0 &&
											!ASC->HasMatchingGameplayTag(EGTags::StateFinisherReady) &&
											!ASC->HasMatchingGameplayTag(EGTags::StateControlImmune));
	Test->TestEqual(TEXT("Mana restored on future effects"), FEGCombatEffects::Mana(*F.Starter, Hero, 30.f), 30.f);
	Test->TestFalse(TEXT("No second finisher"),
					ASC->TryActivateAbilitiesByTag(FGameplayTagContainer(EGTags::AbilityFinisher), false));
	Test->TestEqual(TEXT("No extra ultimate credit"), F.Battle->Stats().FindChecked(F.Starter->Id()).Ultimates, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGOriginContract, "ElyGambit.Contract.GAS.Heroes.HumanOriginAndFinisher",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGOriginContract::RunTest(const FString&)
{
	auto Run = MakeShared<FEGOriginRun>();
	auto& F = Run->F;
	if (!F.Begin())
	{
		return false;
	}
	Run->Hero = F.Add(TEXT("Hero_Human"), *F.Starter, {2, 2});
	if (!TestNotNull(TEXT("Form"), Run->Hero))
	{
		return false;
	}
	F.HoldAI();
	F.Near(*Run->Hero, *F.Enemy, 180.f);
	FEGCombatEffects::Shield(*F.Enemy, *F.Enemy, 3000.f, 15.f);
	FEGCombatEffects::Apply(*F.Starter, *Run->Hero, UGE_Eden_Song::StaticClass(), EGTags::StateSong, 10.f, 5.f);
	if (!TestNotNull(TEXT("Uninterrupted cast"), F.Start(*Run->Hero)))
	{
		return false;
	}
	ADD_LATENT_AUTOMATION_COMMAND(FEGOriginTick(Run, this));
	return true;
}
#endif
