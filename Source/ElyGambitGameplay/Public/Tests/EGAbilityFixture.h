#pragma once
#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/EGContractWorld.h"
#include "Combat/EGCombatObject.h"
#include "Combat/EGUnitAIComponent.h"
#include "Engine/AssetManager.h"
#include "GAS/EGGameplayAbility.h"

struct FEGAbilityFixture : FEGContractWorld
{
    AEGChessUnit* Starter=nullptr;
    AEGChessUnit* Enemy=nullptr;

    bool Begin()
    {
        if (!Init() || !Deploy(Economy->Party().Records[0].Id,{3,2}) || !Director->BeginCombat()) return false;
        const auto Allies=Battle->Team(EEGTeam::Allies);
        const auto Enemies=Battle->Team(EEGTeam::Enemies);
        if (Allies.IsEmpty() || Enemies.IsEmpty()) return false;
        Starter=Allies[0];
        Enemy=Enemies[0];
        return Starter && Enemy && Starter->IsFighting() && Enemy->IsFighting();
    }

    AEGChessUnit* WithHero(FName RowName)
    {
        auto* Run=EGGameData::Campaign();
        if (!Run) return nullptr;
        for (int32 Seed=0; Seed<2048; ++Seed)
        {
            FEGInventory Opening;
            if (!UEGEconomySubsystem::PlanOpening(*Run,Seed,Run->StartingGold,Opening)) return nullptr;
            if (Opening.Party.Records.Num()<2 || Opening.Party.Records[1].Hero()->StatRowHandle.RowName!=RowName) continue;
            if (!Init(Seed)) return nullptr;
            const auto First=Economy->Party().Records[0].Id;
            const auto Second=Economy->Party().Records[1].Id;
            if (!Deploy(First,{2,2}) || !Deploy(Second,{4,2}) || !Director->BeginCombat()) return nullptr;
            Starter=Economy->Unit(First);
            Enemy=Battle->Nearest(*Economy->Unit(Second),EEGTeam::Enemies);
            if (!Starter || !Enemy) return nullptr;
            return Economy->Unit(Second);
        }
        return nullptr;
    }

    void HoldAI() const
    {
        // Deliberate control of input only. Ability activation, timers, tags and GE execution remain live.
        for (AEGChessUnit* Member:Battle->Units())
            if (IsValid(Member)) Member->Brain()->Stop();
    }

    static UEGHeroDataAsset* Form(const TCHAR* Name)
    {
        const auto Id=FPrimaryAssetId(TEXT("Hero"),FName(*FString::Printf(TEXT("DA_%s"),Name)));
        return Cast<UEGHeroDataAsset>(UAssetManager::Get().GetPrimaryAssetPath(Id).ResolveObject());
    }

    AEGChessUnit* Add(const TCHAR* Name,AEGChessUnit& Owner,FIntPoint Cell)
    {
        auto* Data=Form(Name);
        return Data ? Battle->SpawnSummon(Owner,*Data,Cell) : nullptr;
    }

    static void Near(AEGChessUnit& Actor,AEGChessUnit& Other,float Range=195.f)
    {
        Actor.SetActorLocation(Actor.GetActorLocation()+Other.GroundPosition()-Actor.GroundPosition()+FVector(0,Range,0));
        Actor.Face(Other.GroundPosition());
    }

    static UEGGameplayAbility* Start(AEGChessUnit& Actor,bool bUltimate=true)
    {
        if (bUltimate) FEGCombatEffects::Mana(Actor,Actor,Actor.Attributes().GetMaxMana());
        auto* ASC=Actor.GetAbilitySystemComponent();
        const FGameplayTag Tag=bUltimate ? EGTags::Ultimate : EGTags::BasicAttack;
        if (!ASC->TryActivateAbilitiesByTag(FGameplayTagContainer(Tag),false)) return nullptr;
        for (const auto& Spec:ASC->GetActivatableAbilities())
        {
            auto* Active=Cast<UEGGameplayAbility>(Spec.GetPrimaryInstance());
            if (Active && Active->IsActive() && Active->Action()==Tag) return Active;
        }
        return nullptr;
    }

    /** An event task receives the same payload contract used in a world without a skeletal rig. */
    static bool Commit(UEGGameplayAbility* Ability,bool bStopAfter=true)
    {
        if (!Ability || !Ability->InRound() || Ability->ActiveClip()) return false;
        auto* Actor=Ability->Unit();
        FEGCombatEffects::Signal(*Actor,*Actor,EGTags::EventAnimHit,1.f,Ability);
        const bool bReleased=Ability->HasCommittedImpact();
        if (bStopAfter && Ability->IsActive()) Ability->K2_CancelAbility();
        return bReleased;
    }

    static FEGCombatResolution Fixed(AEGChessUnit& From,AEGChessUnit& To,float Amount,bool bExecution=false)
    {
        FEGDamageRequest Request(bExecution ? EGTags::DamageExecution : EGTags::DamageTypeEnvironment,0.f,Amount);
        Request.bAllowMana=false;
        Request.bCanEvade=false;
        Request.bIgnoreDefense=true;
        Request.bIgnoreBonuses=true;
        return FEGCombatEffects::Damage(From,To,Request);
    }
};
#endif
