#pragma once
#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/EGAbilityFixture.h"

/** Only opening cards and draw weights are controlled. Selection still passes through all public commands. */
struct FEGRewardFixture : FEGAbilityFixture
{
    TStrongObjectPtr<UEGRunDataAsset> Rules;
    FName RewardId;
    TArray<FGuid> Ids;

    bool Select(FName Pick,TArray<FName> Cards={FName(TEXT("Elysia")),FName(TEXT("Eden"))},FName Later=NAME_None)
    {
        auto* Template=EGGameData::Campaign();
        if (!Template) return false;
        Rules.Reset(DuplicateObject<UEGRunDataAsset>(Template,GetTransientPackage()));
        if (!Rules.IsValid()) return false;
        RewardId=Pick;
        Rules->StigmataCatalog=DuplicateObject<UDataTable>(Template->StigmataCatalog,Rules.Get());
        Rules->StartingCards.Reset();
        Rules->RandomOpeningCards=0;
        for (auto Name:Cards)
        {
            const auto* Card=Rules->CardPool.FindByPredicate([Name](const UEGCardDataAsset* Item)
            {
                return Item->HeroAsset->StatRowHandle.RowName==Name;
            });
            if (!Card) return false;
            Rules->StartingCards.Add(*Card);
        }
        for (auto Name:{Pick,Later})
        {
            if (Name.IsNone()) continue;
            auto* Row=Rules->StigmataCatalog->FindRow<FEGStigmataCatalogRow>(Name,TEXT("Focused draw"));
            if (!Row) return false;
            Row->Weight=1000000;
        }
        if (!Init(110500,Rules.Get())) return false;
        for (const auto& R:Economy->Party().Records) Ids.Add(R.Id);
        for (int32 I=0;I<Ids.Num();++I)
            if (!Deploy(Ids[I],{1+2*I,1})) return false;
        if (!ResolveRound(true) || !ResolveRound(true)) return false;
        if (!Director->Choose(Pick,Rewards->Offer().Revision)) return false;
        if (!Later.IsNone() && (!ResolveRound(true) || !ResolveRound(true) ||
            !Director->Choose(Later,Rewards->Offer().Revision))) return false;
        return Rewards->Owns(Pick) && Director->CanTrade();
    }

    bool Route(FName Id)
    {
        while (Director->Stage()<=6)
        {
            if (!ResolveRound(true)) return false;
            if (Director->Phase()!=EEGRunPhase::Reward) continue;
            const auto Offer=Rewards->Offer();
            if (Offer.bRoutes) return Director->Choose(Id,Offer.Revision);
            if (!Director->Choose(Offer.Ids[0],Offer.Revision)) return false;
        }
        return false;
    }

    bool Fight()
    {
        if (!Director->BeginCombat()) return false;
        HoldAI();
        Starter=Economy->Unit(Ids[0]);
        for (auto* Candidate:Battle->Team(EEGTeam::Enemies))
            if (Candidate->CanBeTargeted() && !Candidate->Spec().OwnerId.IsValid() && !Candidate->Spec().bEliteCopy)
            {Enemy=Candidate;break;}
        if (!Enemy && Starter) Enemy=Battle->Nearest(*Starter,EEGTeam::Enemies);
        return Starter && Enemy;
    }

    AEGChessUnit& Ally(int32 Index) const { return *Economy->Unit(Ids[Index]); }
    FEGRewardTotals Record() const { return Battle->RewardResults().FindRef(RewardId); }

    static FEGCombatResolution Direct(AEGChessUnit& Source,AEGChessUnit& Victim,float Flat=20.f,
        FGameplayTag Kind=EGTags::DamageTypeBasic)
    {
        FEGDamageRequest Request(Kind,0.f,Flat);
        Request.bIgnoreDefense=true;
        return FEGCombatEffects::Damage(Source,Victim,Request);
    }

    bool Close()
    {
        auto* Actor=Starter;
        return Director->Concede() && (!Actor || (!Actor->GrantCount() && Actor->GetAbilitySystemComponent()->
            GetActiveEffects(FGameplayEffectQuery()).IsEmpty())) && Battle->Interceptors().Num()==0 && Battle->Objects().IsEmpty();
    }
};
#endif
