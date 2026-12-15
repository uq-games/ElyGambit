#pragma once
#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/EGAbilityFixture.h"
#include "Abilities/EGBossPhaseComponent.h"
#include "Abilities/GA_Boss.h"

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

#endif
