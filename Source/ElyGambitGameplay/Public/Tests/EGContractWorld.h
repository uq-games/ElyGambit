#pragma once
#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystemGlobals.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "GameplayCueManager.h"
#include "GameplayCueSet.h"
#include "Board/EGBoardNavigationSubsystem.h"
#include "Board/EGChessBoard.h"
#include "Board/EGChessUnit.h"
#include "Combat/EGBattleSubsystem.h"
#include "Combat/EGUnitAIComponent.h"
#include "EGGameConfigDataAsset.h"
#include "EGGameplayTags.h"
#include "GAS/EGCombatEffects.h"
#include "GAS/EGAttributeSet.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "GameFramework/GameModeBase.h"
#include "Misc/AutomationTest.h"
#include "Run/EGEconomySubsystem.h"
#include "Run/EGRunDirectorSubsystem.h"
#include "Run/EGRunResourceSubsystem.h"
#include "Run/EGRunRosterSubsystem.h"
#include "Run/EGStigmataSubsystem.h"
#include "UObject/StrongObjectPtr.h"

/** A standalone engine world, real subsystems, and the authored run. Only public commands are used. */
struct FEGContractWorld
{
    TStrongObjectPtr<UGameInstance> Instance{NewObject<UGameInstance>(GEngine)};
    TSharedPtr<FStreamableHandle> CueAssets;
    UWorld* World=nullptr;
    AEGChessBoard* Grid=nullptr;
    UEGBoardNavigationSubsystem* Nav=nullptr;
    UEGEconomySubsystem* Economy=nullptr;
    UEGRunDirectorSubsystem* Director=nullptr;
    UEGRunRosterSubsystem* Roster=nullptr;
    UEGStigmataSubsystem* Rewards=nullptr;
    UEGBattleSubsystem* Battle=nullptr;
    const UEGRunDataAsset* Campaign=nullptr;

    bool Init(int32 Seed=110500,const UEGRunDataAsset* Custom=nullptr,bool bStart=true)
    {
        Instance->InitializeStandalone();
        World=Instance->GetWorld();
        if (!World) return false;
        World->GetWorldSettings()->DefaultGameMode=AGameModeBase::StaticClass();
        const FURL Url;
        if (!World->SetGameMode(Url)) return false;
        Grid=World->SpawnActor<AEGChessBoard>();
        if (!Grid) return false;
        World->InitializeActorsForPlay(Url);
        World->BeginPlay();
        // Isolated worlds do not have a title/streaming phase. Pin the same public GAS cue set
        // before the first action, so late class callbacks cannot target already destroyed actors.
        if (auto* Manager=UAbilitySystemGlobals::Get().GetGameplayCueManager())
            if (auto* Set=Manager->GetRuntimeCueSet())
            {
                TArray<FSoftObjectPath> Paths;
                for (const auto& Cue:Set->GameplayCueData)
                    if (Cue.GameplayCueNotifyObj.IsValid()) Paths.Add(Cue.GameplayCueNotifyObj);
                if (!Paths.IsEmpty())
                {
                    CueAssets=UAssetManager::GetStreamableManager().RequestSyncLoad(Paths);
                    if (!CueAssets || Paths.ContainsByPredicate([](const auto& Path){return !Path.ResolveObject();})) return false;
                }
            }
        Nav=World->GetSubsystem<UEGBoardNavigationSubsystem>();
        Economy=World->GetSubsystem<UEGEconomySubsystem>();
        Director=World->GetSubsystem<UEGRunDirectorSubsystem>();
        Battle=World->GetSubsystem<UEGBattleSubsystem>();
        Rewards=World->GetSubsystem<UEGStigmataSubsystem>();
        Roster=Instance->GetSubsystem<UEGRunRosterSubsystem>();
        Campaign=Custom ? Custom : EGGameData::Campaign();
        if (!Nav || !Economy || !Director || !Battle || !Roster || !Rewards || Nav->Board()!=Grid || !Campaign) return false;
        return !bStart || (Director->BeginRun(*Campaign,Seed,true) && Director->CanTrade());
    }

    bool Deploy(FGuid Id,FIntPoint Cell)
    {
        auto Order=Economy->NewOrder(EEGOrder::Deploy,Id);
        Order.Cell=Cell;
        return Economy->Execute(Order)==EEGOrderResult::Success;
    }

    bool Opening()
    {
        if (!Init() || Economy->Party().Records.Num()<2) return false;
        const auto First=Economy->Party().Records[0].Id;
        const auto Second=Economy->Party().Records[1].Id;
        return Deploy(First,{2,1}) && Deploy(Second,{4,2});
    }

    bool ExecuteHit(AEGChessUnit& Target,FGuid ExpectedRound)
    {
        const auto Attackers=Battle->Team(Target.Team()==EEGTeam::Allies ? EEGTeam::Enemies : EEGTeam::Allies);
        if (Attackers.IsEmpty()) return false;
        FEGDamageRequest Hit(EGTags::DamageExecution,0.f,Target.Attributes().GetMaxHealth()*2.f);
        Hit.ExpectedRound=ExpectedRound;
        return FEGCombatEffects::Damage(*Attackers[0],Target,Hit).bLethal;
    }

    // Controlled result for run transaction tests, distinct from the natural PIE regression.
    bool ResolveRound(bool bVictory)
    {
        if (!Director->BeginCombat()) return false;
        const FGuid Round=Battle->RoundId();
        if (bVictory)
        {
            // A lethal hit may consume a hull, a revival, or the first life. Do not bypass any of them.
            for (AEGChessUnit* Member:Battle->Units()) Member->Brain()->Stop();
            for (int32 Step=0;Step<32 && Battle->Running();++Step)
            {
                for (auto* Target:Battle->Team(EEGTeam::Enemies))
                    if (Target->CanBeTargeted()) ExecuteHit(*Target,Round);
                Battle->Tick(.125f);
            }
            if (Battle->Running() || !Director->Settlement().bWon) return false;
        }
        else if (!Director->Concede()) return false;
        return Director->Phase()==EEGRunPhase::Settlement && Director->FinishSettlement(Round);
    }

    ~FEGContractWorld()
    {
        if (!World) return;
        if (Director) Director->StopRun();
        World->BeginTearingDown();
        World->EndPlay(EEndPlayReason::Quit);
        Instance->Shutdown();
        World->DestroyWorld(false);
        GEngine->DestroyWorldContext(World);
    }
};
#endif
