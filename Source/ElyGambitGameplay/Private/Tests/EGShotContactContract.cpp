#if WITH_DEV_AUTOMATION_TESTS

#include "Tests/EGAbilityFixture.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGShotContactSpec, "ElyGambit.Contract.GAS.ConfirmedShot",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGShotContactSpec::RunTest(const FString&)
{
	int32 Contacts = 0;
	int32 Removed = 0;
	FEGAbilityFixture F;
	auto* Hero = F.WithHero(TEXT("Sakura"));
	if (!TestNotNull(TEXT("Frontal evasion"), Hero)) return false;
	F.HoldAI();
	auto& Enemy = *F.Enemy;
	F.Near(*Hero, Enemy, 190.f);
	auto Fire = [&](AEGChessUnit& Shooter, AEGChessUnit& Target)
	{
		auto* Shot = F.Battle->SpawnObject<AEGCombatProjectile>(Shooter, Shooter.GroundPosition() + FVector::UpVector * 190.);
		if (!TestNotNull(TEXT("Projectile"), Shot)) return false;
		Shot->Launch(Target, .3f, FEGDamageRequest(EGTags::DamageTypeBasic, .5f));
		const auto Handle = Shot->ObserveContact(AEGCombatProjectile::FConfirmedContact::FDelegate::CreateLambda(
			[&Removed](const AEGCombatProjectile&) { ++Removed; }));
		Shot->ForgetContact(Handle);
		Shot->ObserveContact(AEGCombatProjectile::FConfirmedContact::FDelegate::CreateLambda(
			[&, Shot](const AEGCombatProjectile& Confirmed)
			{
				++Contacts;
				TestTrue(TEXT("Only the resolved shot broadcasts while still valid"),
						 Shot == &Confirmed && IsValid(Shot) && Confirmed.Progress() == 1.f &&
						 Confirmed.Round() == F.Battle->RoundId());
			}));
		return true;
	};
	const float Before = Hero->Attributes().GetHealth();
	if (!Fire(Enemy, *Hero)) return false;
	F.Battle->Tick(.31f);
	TestEqual(TEXT("Evade has no contact cue"), Contacts, 0);
	TestEqual(TEXT("Frontal shot was evaded"), Hero->Attributes().GetHealth(), Before);
	if (!Fire(Enemy, *Hero)) return false;
	F.Battle->Tick(.28f);
	TestEqual(TEXT("No early contact"), Contacts, 0);
	F.Battle->Tick(.04f);
	TestTrue(TEXT("Actual hit through the cooldown"), Hero->Attributes().GetHealth() < Before);
	TestEqual(TEXT("Single confirmed contact"), Contacts, 1);
	if (!Fire(*Hero, Enemy)) return false;
	F.ExecuteHit(Enemy, F.Battle->RoundId());
	TestTrue(TEXT("Destroyed target"), Enemy.IsEliminated());
	F.Battle->Tick(.35f);
	TestEqual(TEXT("No false hit on a target that died in flight"), Contacts, 1);
	auto* Next = F.Battle->Nearest(*Hero, EEGTeam::Enemies);
	if (!TestNotNull(TEXT("Second target"), Next) || !Fire(*Hero, *Next)) return false;
	F.Battle->Tick(.12f);
	TestTrue(TEXT("Interrupted round"), F.Director->Concede());
	TestTrue(TEXT("Cleanup"), F.Battle->Objects().IsEmpty());
	TestEqual(TEXT("Cancellation never discharges on the previous target"), Contacts, 1);
	TestEqual(TEXT("Unsubscribed listener stays silent"), Removed, 0);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGLaunchClockSpec, "ElyGambit.Contract.GAS.LaunchClock",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGLaunchClockSpec::RunTest(const FString&)
{
	FEGAbilityFixture F;
	auto* Hero = F.WithHero(TEXT("Sakura"));
	if (!TestNotNull(TEXT("Live shooter"), Hero)) return false;
	F.HoldAI();
	const FVector Origin = Hero->GroundPosition() + FVector::UpVector * 190.;
	TWeakObjectPtr<AEGCombatProjectile> Missile;
	const auto Handle = F.Battle->OnSimulationStep.AddLambda([&](float)
	{
		Missile = F.Battle->SpawnObject<AEGCombatProjectile>(*Hero, Origin);
		if (auto* Shot = Missile.Get())
			Shot->Launch(*F.Enemy, .4f, FEGDamageRequest(EGTags::DamageTypeBasic, .5f));
	});
	F.World->Tick(LEVELTICK_All, .234f);
	F.Battle->OnSimulationStep.Remove(Handle);
	auto* Shot = Missile.Get();
	if (!TestNotNull(TEXT("Spawned during the world tick"), Shot)) return false;
	TestEqual(TEXT("No pre-launch time charged"), Shot->Age(), 0.f);
	TestTrue(TEXT("Launch at original socket"), Shot->GetActorLocation().Equals(Origin, .01));
	F.Battle->Tick(.334f);
	if (!TestNotNull(TEXT("Still flying at sample five"), Missile.Get())) return false;
	TestEqual(TEXT("Only post-release time counts"), Shot->Age(), .334f, .001f);
	TestTrue(TEXT("Departed"), Shot->Progress() > .8f && !Shot->GetActorLocation().Equals(Origin, .01));
	F.Battle->Tick(.067f);
	TestFalse(TEXT("Normal arrival and cleanup"), Missile.IsValid());
	return !HasAnyErrors();
}

#endif
