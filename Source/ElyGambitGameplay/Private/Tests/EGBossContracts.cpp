#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/EGAbilityFixture.h"
#include "Abilities/EGBossPhaseComponent.h"
#include "Abilities/GA_Boss.h"
#include "Misc/ScopeExit.h"

struct FEGBossArena : FEGAbilityFixture
{
    UEGBossPhaseComponent* Phase=nullptr;
    bool ReachBoss()
    {
        if (!Opening()) return false;
        for (int32 Stage=1;Stage<=6;++Stage)
        {
            if (!ResolveRound(true)) return false;
            if (Director->Phase()==EEGRunPhase::Reward)
            {
                const auto Offer=Rewards->Offer();
                if (Offer.Ids.IsEmpty() || !Director->Choose(Offer.bRoutes ? FName(TEXT("Unity")) : Offer.Ids[0],Offer.Revision))
                    return false;
            }
        }
        if (Director->Stage()!=7 || !Director->BeginCombat()) return false;
        HoldAI();
        const auto Allies=Battle->Team(EEGTeam::Allies);
        const auto Bosses=Battle->Team(EEGTeam::Enemies);
        if (Allies.IsEmpty() || Bosses.Num()!=1) return false;
        Starter=Allies[0];
        Enemy=Bosses[0];
        Phase=Enemy->FindComponentByClass<UEGBossPhaseComponent>();
        return Phase && Phase->Life()==EEGBossLife::First;
    }
    bool SecondLife()
    {
        if (!ReachBoss()) return false;
        ExecuteHit(*Enemy,Battle->RoundId());
        if (!Phase->Wall()) return false;
        ExecuteHit(*Enemy,Battle->RoundId());
        return Phase->Life()==EEGBossLife::Second;
    }
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGBarrierContract,"ElyGambit.Contract.GAS.Boss.PhasesAndNavigation",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FEGBarrierContract::RunTest(const FString&)
{
    FEGBossArena F;
    if (!TestTrue(TEXT("Enter authored final with two signets and a route"),F.ReachBoss())) return false;
    auto& Boss=*F.Enemy;
    auto& Hero=*F.Starter;
    auto* ASC=Boss.GetAbilitySystemComponent();
    auto& Phase=*F.Phase;
    const auto& Data=EGGameData::Config()->Boss;
    const auto First=Phase.OpeningHealth();
    TestEqual(TEXT("First life uses stage scaling"),First,
        Boss.Spec().Stats.MaxHealth*Data.LowHealthMultiplier*Data.FirstLifeHealthMultiplier,.05f);
    TestEqual(TEXT("Full opening life"),Boss.Attributes().GetHealth(),First,.05f);
    TestEqual(TEXT("No fictitious healing credit"),F.Battle->Stats().FindChecked(Boss.Id()).Healing,0.f);
    F.Near(Hero,Boss,-230.f);
    TestTrue(TEXT("First pulse warned"),F.Commit(F.Start(Boss)) && Phase.PulsePending());
    auto FirstHit=F.Fixed(Hero,Boss,First*3.f,true);
    if (!TestTrue(TEXT("Fatal execution cannot skip wall"),FirstHit.bPrevented && !FirstHit.bLethal &&
        Phase.Life()==EEGBossLife::Barrier && Phase.Wall() && !Phase.PulsePending())) return false;
    TestEqual(TEXT("Hp protected before fatal signal"),Boss.Attributes().GetHealth(),1.f,.01f);
    TestTrue(TEXT("Barrier locks only its owner's actions"),ASC->HasMatchingGameplayTag(EGTags::StateBossBarrier) &&
        !Boss.CanAct() && Boss.CanBeTargeted() && Hero.CanAct());
    TestEqual(TEXT("One world divider"),F.Nav->DividerCount(),1);
    TestTrue(TEXT("Pushed to legal side"),F.Nav->Allows(Hero.Team(),Hero.GroundPosition(),Hero.Radius()));
    TestFalse(TEXT("No reservation behind divider"),F.Nav->Reserve(Hero,{0,6}));
    TArray<FIntPoint> Route;
    TestFalse(TEXT("Blocked grid path"),F.Nav->FindPath({3,1},{3,6},{},Route));
    TestTrue(TEXT("Same side A* intact"),F.Nav->FindPath({1,1},{2,3},{},Route));
    F.Nav->Relocate(Hero,Boss.GroundPosition());
    TestTrue(TEXT("Warp respects wall"),F.Nav->Allows(Hero.Team(),Hero.GroundPosition(),Hero.Radius()));
    TestTrue(TEXT("Contact closer than boss pivot"),FVector::Dist2D(F.Nav->Contact(Hero,Boss),Hero.GroundPosition())<
        FVector::Dist2D(Boss.GroundPosition(),Hero.GroundPosition()));
    const auto Barrier=Phase.Wall()->Health();
    TestEqual(TEXT("Independent wall pool"),Barrier,First*Data.BarrierHealthRatio,.05f);
    auto AgainstWall=F.Fixed(Hero,Boss,50.f);
    TestTrue(TEXT("Barrier receipt never damages the life"),AgainstWall.BarrierLoss>=50.f &&
        AgainstWall.HealthLoss==0.f && !AgainstWall.bLethal);
    const auto Last=F.Fixed(Hero,Boss,First*2.f,true);
    if (!TestTrue(TEXT("Break commits after hit"),Last.bShieldBroken && !Last.bLethal &&
        Phase.Life()==EEGBossLife::Second && !Phase.Wall() && ASC->HasMatchingGameplayTag(EGTags::StateBossWeakness) &&
        ASC->HasMatchingGameplayTag(EGTags::StateBossPhase2))) return false;
    TestEqual(TEXT("No wall lease remains"),F.Nav->DividerCount(),0);
    TestTrue(TEXT("Path restored"),F.Nav->FindPath({3,1},{3,6},{},Route));
    TestEqual(TEXT("No overkill spill into next life"),Boss.Attributes().GetHealth(),
        First*Data.SecondLifeHealthMultiplier/Data.FirstLifeHealthMultiplier,.05f);
    TestEqual(TEXT("Timed weakness"),F.Fixed(Hero,Boss,100.f).HealthLoss,120.f,.05f);
    TestFalse(TEXT("No first-life pulse in phase two"),F.Start(Boss)!=nullptr);
    TestTrue(TEXT("Last life can die"),F.ExecuteHit(Boss,F.Battle->RoundId()));
    TestTrue(TEXT("Component released on death"),Boss.IsEliminated() && !Boss.FindComponentByClass<UEGBossPhaseComponent>());
    F.Battle->Tick(.016f);
    TestTrue(TEXT("One victory"),F.Director->Settlement().bWon);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGBarrierFailureContract,"ElyGambit.Contract.GAS.Boss.TimeoutAndEnrage",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FEGBarrierFailureContract::RunTest(const FString&)
{
    FEGBossArena F;
    if (!TestTrue(TEXT("Enter final"),F.ReachBoss())) return false;
    auto& Boss=*F.Enemy;
    auto& Hero=*F.Starter;
    auto* ASC=Boss.GetAbilitySystemComponent();
    F.Near(Hero,Boss,-250.f);
    const auto Loss=[&](){return F.Battle->Stats().FindChecked(Hero.Id()).DamageTaken;};
    const auto Start=Loss();
    if (!TestTrue(TEXT("Pulse"),F.Commit(F.Start(Boss)))) return false;
    F.Battle->Tick(.75f);
    TestEqual(TEXT("Telegraph before impact"),Loss(),Start);
    F.Battle->Tick(.35f);
    TestTrue(TEXT("Timed damage at locked point"),Loss()>Start);
    F.ExecuteHit(Boss,F.Battle->RoundId());
    if (!TestNotNull(TEXT("Registered wall"),F.Phase->Wall())) return false;
    const auto Before=Loss();
    F.Battle->Tick(F.Phase->Wall()->Remaining()+.01f);
    TestTrue(TEXT("Expired barrier punishes and opens phase two"),F.Phase->Life()==EEGBossLife::Second &&
        !ASC->HasMatchingGameplayTag(EGTags::StateBossWeakness) && F.Nav->DividerCount()==0 && Loss()>Before);
    F.Battle->Tick(EGGameData::Balance().BossNormalRealSeconds-F.Battle->Elapsed()+.01f);
    TestTrue(TEXT("Overtime grants rage"),ASC->HasMatchingGameplayTag(EGTags::StateBossEnraged));
    const auto Power=Boss.Attributes().GetDamageMultiplier();
    F.Battle->Tick(5.f);
    TestEqual(TEXT("Rage increases once per step"),Boss.Attributes().GetDamageMultiplier(),Power+.1f,.001f);
    return true;
}
struct FEGBossCastRun
{
    FEGBossArena F;
    int32 Step=0;
    float Previous=0.f;
    bool bObservedMimic=false;
};

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FEGBossTick,TSharedPtr<FEGBossCastRun>,Run,FAutomationTestBase*,Test);

bool FEGBossTick::Update()
{
    auto& F=Run->F;
    F.World->Tick(LEVELTICK_All,.1f);
    const int32 Step=++Run->Step;
    auto* ASC=F.Enemy->GetAbilitySystemComponent();
    if (!F.Enemy->IsFighting() || !F.Starter->IsFighting() || !IsValid(F.Phase))
    {
        Test->AddError(TEXT("Lost an actor during a protected skill timing test"));
        return true;
    }
    auto* Spec=ASC->FindAbilitySpecFromClass(UGA_Boss_Mimic::StaticClass());
    if (Spec && Spec->IsActive()) Run->bObservedMimic=true;
    if (Step==10)
    {
        Test->TestEqual(TEXT("Spread warning has no instant damage"),
            F.Battle->Stats().FindChecked(F.Enemy->Id()).DamageDealt,Run->Previous);
    }
    if (Step==25)
    {
        const float Now=F.Battle->Stats().FindChecked(F.Enemy->Id()).DamageDealt;
        Test->TestTrue(TEXT("Spread resolves through combat ledger"),Now>Run->Previous);
        Test->TestFalse(TEXT("Gap before mimic"),Run->bObservedMimic);
    }
    if (Step<50) return false;
    Test->TestTrue(TEXT("Mimic selected a deployed data profile"),Run->bObservedMimic &&
        F.Phase->LastEcho() && F.Phase->LastEcho()->Echo.Target!=EEGEchoTarget::Disabled);
    Test->TestFalse(TEXT("Mimic action fully released"),ASC->HasMatchingGameplayTag(EGTags::Casting));
    Test->TestFalse(TEXT("Weakness has expired"),ASC->HasMatchingGameplayTag(EGTags::StateBossWeakness));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGBossSkillContract,"ElyGambit.Contract.GAS.Boss.SpreadMimicAndSeed",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FEGBossSkillContract::RunTest(const FString&)
{
    auto Run=MakeShared<FEGBossCastRun>();
    auto& F=Run->F;
    if (!TestTrue(TEXT("Second life"),F.SecondLife())) return false;
    auto& Actor=*F.Enemy;
    auto& Victim=*F.Starter;
    F.Near(Victim,Actor,-200.f);
    FEGCombatEffects::Shield(Victim,Victim,10000.f,30.f);
    for (int32 I=0; I<3; ++I)
    {
        FEGDamageRequest Basic(EGTags::DamageTypeBasic,0.f,3.f);
        Basic.bCanEvade=false;
        Basic.bIgnoreDefense=true;
        FEGCombatEffects::Damage(Actor,Victim,Basic);
        TestEqual(TEXT("Third mark detonates once"),Victim.GetAbilitySystemComponent()->GetTagCount(EGTags::StateBossMark),(I+1)%3);
    }
    Run->Previous=F.Battle->Stats().FindChecked(Actor.Id()).DamageDealt;
    TestTrue(TEXT("Mark added damage beyond three trivial hits"),Run->Previous>9.f);
    F.Battle->Tick(3.01f);
    auto* Spec=Actor.GetAbilitySystemComponent()->FindAbilitySpecFromClass(UGA_Boss_Spread::StaticClass());
    if (!TestTrue(TEXT("Spread activated on schedule"),Spec && Spec->IsActive())) return false;
    ADD_LATENT_AUTOMATION_COMMAND(FEGBossTick(Run,this));
    return true;
}
#endif
