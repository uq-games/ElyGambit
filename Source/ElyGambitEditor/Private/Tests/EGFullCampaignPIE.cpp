#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

#include "Animation/SkeletalMeshActor.h"
#include "Board/EGChessUnit.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "EngineUtils.h"
#include "Presentation/EGCombatAnimInstance.h"
#include "Presentation/EGSettlementDirector.h"
#include "Camera/CameraActor.h"
#include "Combat/EGBattleSubsystem.h"
#include "EGGameConfigDataAsset.h"
#include "Editor.h"
#include "Editor/UnrealEdEngine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/EGChessPlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/PackageName.h"
#include "PlayInEditorDataTypes.h"
#include "Presentation/EGAudioSubsystem.h"
#include "Presentation/EGAvatarComponent.h"
#include "Presentation/EGCombatCue.h"
#include "Presentation/EGPresentationWorldSubsystem.h"
#include "Presentation/EGTransitionSubsystem.h"
#include "Run/EGEconomySubsystem.h"
#include "Run/EGRunDirectorSubsystem.h"
#include "Run/EGStigmataSubsystem.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Tests/AutomationEditorCommon.h"
#include "UnrealClient.h"
#include "UnrealEdGlobals.h"
#include "Widgets/SWindow.h"

namespace
{
class FEGStartInWindow final : public IAutomationLatentCommand
{
public:
    virtual bool Update() override
    {
        auto* Settings=DuplicateObject<ULevelEditorPlaySettings>(GetDefault<ULevelEditorPlaySettings>(),GetTransientPackage());
        Settings->NewWindowWidth=1920;
        Settings->NewWindowHeight=1080;
        FRequestPlaySessionParams Request;
        Request.EditorPlaySettings=Settings;
        TSharedRef<SWindow> Window=SNew(SWindow).ScreenPosition(FVector2D(0,0)).ClientSize(FVector2D(1920,1080))
            .AutoCenter(EAutoCenter::None).CreateTitleBar(false).UseOSWindowBorder(false)
            .SizingRule(ESizingRule::FixedSize).SaneWindowPlacement(false).AdjustInitialSizeAndPositionForDPIScale(false);
        FSlateApplication::Get().AddWindow(Window);
        Request.CustomPIEWindow=Window;
        if (!GUnrealEd->CheckForPlayerStart()) FAutomationEditorCommonUtils::SetPlaySessionStartToActiveViewport(Request);
        GUnrealEd->RequestPlaySession(Request);
        return true;
    }
};

int32 CardRank(const UEGCardDataAsset* Card)
{
    if (!Card || !Card->HeroAsset) return 100;
    static const TArray<FName> Priority{TEXT("Human"),TEXT("Eden"),TEXT("Elysia"),TEXT("VillV"),
        TEXT("Aponia"),TEXT("Mobius"),TEXT("Griseo"),TEXT("Pardo"),TEXT("Hua"),TEXT("Sakura")};
    const int32 Found=Priority.IndexOfByKey(Card->HeroAsset->StatRowHandle.RowName);
    return Found==INDEX_NONE?15:Found;
}

// A legal player policy. It observes the public shop, pays every cost and never touches combat state or the RNG.
TOptional<FEGOrder> NextPurchase(const UEGEconomySubsystem& Economy)
{
    const auto& Party=Economy.Party();
    for (const auto& Card:Party.Records)
    {
        if (Card.Location!=EEGLocation::Hand) continue;
        const auto* Same=Party.Records.FindByPredicate([&](const auto& Existing)
            {return Existing.IsDeployed() && Existing.BaseCard==Card.BaseCard;});
        if (!Same) continue;
        auto Order=Economy.NewOrder(EEGOrder::Merge,Card.Id);
        Order.Target=Same->Id;
        if (Economy.Preview(Order)==EEGOrderResult::Success) return Order;
    }
    const bool bRoom=Party.Count(EEGLocation::Board)<Economy.Wallet().Population;
    if (bRoom)
    {
        const FEGUnitRecord* Best=nullptr;
        for (const auto& Card:Party.Records)
            if (!Card.IsDeployed() && (!Best || CardRank(Card.Card)<CardRank(Best->Card))) Best=&Card;
        if (Best)
        {
            const bool bClose=Best->Hero()->FindStats()->AttackRange<850.f;
            for (int32 Row=0;Row<3;++Row)
                for (int32 X:{3,2,4,1,5,0,6})
                {
                    auto Order=Economy.NewOrder(EEGOrder::Deploy,Best->Id);
                    Order.Cell={X,bClose?2-Row:Row};
                    if (Economy.Preview(Order)==EEGOrderResult::Success) return Order;
                }
        }
    }
    int32 Score=MAX_int32;
    TOptional<FEGOrder> Buy;
    for (int32 I=0;I<Economy.Wallet().Shop.Num();++I)
    {
        auto* Card=Economy.ShopCard(I);
        if (!Card) continue;
        const bool bDuplicate=Party.Records.ContainsByPredicate([Card](const auto& Hero){return Hero.IsDeployed() && Hero.Card==Card;});
        if (!bRoom && !bDuplicate) continue;
        auto Order=Economy.NewOrder(EEGOrder::Buy);
        Order.Slot=I;
        const int32 Rank=CardRank(Card)+(bRoom && bDuplicate?20:0);
        if (Rank<Score && Economy.Preview(Order)==EEGOrderResult::Success)
        {
            Score=Rank;
            Buy=Order;
        }
    }
    if (Buy) return Buy;
    if (Economy.Wallet().Gold>=Economy.RefreshCost()+3)
    {
        auto Refresh=Economy.NewOrder(EEGOrder::Refresh);
        if (Economy.Preview(Refresh)==EEGOrderResult::Success) return Refresh;
    }
    return {};
}

struct FEGOutputs
{
    int32 CueCount=0;
    int32 AudioCount=0;
    int32 ActiveSounds=0;
    int32 Releases=0;
    int32 Damage=0;
};

class FEGObserveCampaign final : public IAutomationLatentCommand
{
public:
    explicit FEGObserveCampaign(FAutomationTestBase* InTest):Test(InTest)
    {
        FParse::Value(FCommandLine::Get(),TEXT("EGBalanceSeed="),Seed);
        FString Choice=TEXT("Unity");
        FParse::Value(FCommandLine::Get(),TEXT("EGBalanceRoute="),Choice);
        Route=FName(*Choice);
        FParse::Value(FCommandLine::Get(),TEXT("EGContractOutput="),Folder);
        LastChange=FPlatformTime::Seconds();
    }
    virtual bool Update() override;
    ~FEGObserveCampaign()
    {
        if (FX.IsValid()) FX->OnSpawn.Remove(CueHandle);
        if (Audio.IsValid())
        {
            Audio->OnRequested.Remove(SoundHandle);
            Audio->OnStarted.Remove(StartHandle);
        }
        if (Battle.IsValid())
        {
            Battle->OnAction.Remove(ReleaseHandle);
            Battle->OnCombatResolved.Remove(DamageHandle);
        }
    }
private:
    void Log(const FString& Text)
    {
        Test->AddInfo(Text);
        UE_LOG(LogTemp,Display,TEXT("EG PIE %s"),*Text);
        LastChange=FPlatformTime::Seconds();
    }
    bool Fail(const FString& Message)
    {
        Test->AddError(Message);
        return true;
    }
    void Capture(const FString& Name)
    {
        if (Folder.IsEmpty() || Pictures.Contains(Name) || FScreenshotRequest::IsScreenshotRequested()) return;
        Pictures.Add(Name);
        FScreenshotRequest::RequestScreenshot(FPaths::Combine(Folder,Name+TEXT(".png")),true,false);
    }
    void Listen(UWorld& World)
    {
        Battle=World.GetSubsystem<UEGBattleSubsystem>();
        FX=World.GetSubsystem<UEGCueWorldSubsystem>();
        Audio=World.GetGameInstance()->GetSubsystem<UEGAudioSubsystem>();
        CueHandle=FX->OnSpawn.AddLambda([Stats=Outputs](FGameplayTag Tag,UNiagaraComponent* System)
            {if (Tag.IsValid() && System) ++Stats->CueCount;});
        SoundHandle=Audio->OnRequested.AddLambda([Stats=Outputs](FName,USoundBase*,EEGAudioBus){++Stats->AudioCount;});
        StartHandle=Audio->OnStarted.AddLambda([Stats=Outputs](FName,USoundBase*,EEGAudioBus){++Stats->ActiveSounds;});
        ReleaseHandle=Battle->OnAction.AddLambda([Stats=Outputs](AEGChessUnit&,FGameplayTag){++Stats->Releases;});
        DamageHandle=Battle->OnCombatResolved.AddLambda([Stats=Outputs](AEGChessUnit&,AEGChessUnit&,const FEGCombatResolution& R)
            {if (R.HealthLoss>0.f) ++Stats->Damage;});
    }
    FAutomationTestBase* Test;
    TSharedRef<FEGOutputs> Outputs=MakeShared<FEGOutputs>();
    TWeakObjectPtr<UEGCueWorldSubsystem> FX;
    TWeakObjectPtr<UEGAudioSubsystem> Audio;
    TWeakObjectPtr<UEGBattleSubsystem> Battle;
    FDelegateHandle CueHandle,SoundHandle,StartHandle,ReleaseHandle,DamageHandle;
    FName Route;
    int32 Seed=110500;
    FString Folder;
    TSet<FString> Pictures;
    double LastChange=0.;
    double Observed=0.;
    EEGSceneState Scene=EEGSceneState::Dormant;
    EEGRunPhase Phase=EEGRunPhase::Inactive;
    int32 Stage=0;
    int32 PreviousBeat=INDEX_NONE;
    int32 Started=0;
    int32 Recorded=0;
    int32 Orders=0;
    FGuid FirstRun;
    bool bMenu=false,bOrbit=false,bFinale=false,bRestart=false,bReturning=false;
    bool bPausedForMovie=false,bResumedAfterMovie=false;
    int32 DecodedBeforePause=0;
    float ClockAtPause=0.f;
};

bool FEGObserveCampaign::Update()
{
    const auto Now=FPlatformTime::Seconds();
    if (Now-LastChange>210.) return Fail(FString::Printf(TEXT("No progression: scene=%d stage=%d phase=%d"),int32(Scene),Stage,int32(Phase)));
    auto* World=GEditor?GEditor->PlayWorld.Get():nullptr;
    if (!World || !World->HasBegunPlay() || World->bIsTearingDown) return false;
    auto* View=World->GetSubsystem<UEGPresentationWorldSubsystem>();
    auto* PC=Cast<AEGChessPlayerController>(World->GetFirstPlayerController());
    auto* Director=World->GetSubsystem<UEGRunDirectorSubsystem>();
    if (!View || !Director || !PC) return false;
    if (Scene!=View->State() || Phase!=Director->Phase() || Stage!=Director->Stage())
    {
        Scene=View->State();
        Phase=Director->Phase();
        Stage=Director->Stage();
        Observed=Now;
        Log(FString::Printf(TEXT("scene=%s stage=%d phase=%s level=%s"),*UEnum::GetValueAsString(Scene),Stage,
            *UEnum::GetValueAsString(Phase),*World->GetMapName()));
    }
    const double Age=Now-Observed;
    if (Scene==EEGSceneState::Failed) return Fail(TEXT("Presentation reported a failed transition"));
    if (Scene==EEGSceneState::Menu)
    {
        if (Age<1.) return false;
        if (Director->Phase()!=EEGRunPhase::Inactive || Director->RunId().IsValid() || View->Streamed())
            return Fail(TEXT("Campaign resources or economy started before the menu command"));
        if (!PC->GetViewTarget() || !PC->GetViewTarget()->ActorHasTag(TEXT("EG.MenuCamera")))
            return Fail(TEXT("Formal menu camera not bound"));
        const auto* Camera=Cast<ACameraActor>(PC->GetViewTarget());
        const auto& Title=EGGameData::Config()->Title;
        if (!Camera || !FMath::IsNearlyEqual(Camera->GetCameraComponent()->FieldOfView,Title.FieldOfView,.01f))
            return Fail(TEXT("Title camera lost its lens"));
        int32 Staged=0;
        for (TActorIterator<ASkeletalMeshActor> It(World);It;++It)
        {
            if (!It->ActorHasTag(TEXT("EG.TitleDouble"))) continue;
            const auto* Body=It->GetSkeletalMeshComponent();
            const auto* Graph=Cast<UEGCombatAnimInstance>(Body->GetAnimInstance());
            if (It->IsHidden() || !Graph || !Graph->PassiveClip || Graph->PassiveTime<=0.f ||
                !FMath::IsNearlyEqual(Body->GlobalAnimRateScale,Title.IdleRate) ||
                !FMath::IsNearlyEqual(Body->GetComponentScale().Z,1.,.01))
                return Fail(TEXT("Expected two animated human-scale title doubles"));
            ++Staged;
        }
        if (Staged!=2) return Fail(TEXT("Missing a title double"));
        if (bReturning)
        {
            if (Battle.IsValid()) return Fail(TEXT("Previous battle world still retained after map return"));
            Log(TEXT("MENU_RETURN=checked"));
            return true;
        }
        if (!bMenu)
        {
            Capture(TEXT("Menu"));
            bMenu=true;
            return false;
        }
        if (Age>=1.5 && !View->StartGame()) return Fail(TEXT("Menu Start command rejected"));
        return false;
    }
    if (Scene==EEGSceneState::Loading || Scene==EEGSceneState::Dormant) return false;
    if (Scene==EEGSceneState::Opening)
    {
        if (!bMenu) return Fail(TEXT("Opening bypassed the configured menu"));
        if (!Battle.IsValid()) Listen(*World);
        if (Age>4.5) Capture(TEXT("OrbitWalk"));
        if (Age>9.) Capture(TEXT("OrbitSettle"));
        if (Age>.6)
        {
            Capture(TEXT("Orbit"));
            bOrbit=true;
        }
        return false;
    }
    if (!bOrbit || !View->Streamed() || !Battle.IsValid()) return Fail(TEXT("Preparation without completed presentation preload"));
    auto& Economy=*World->GetSubsystem<UEGEconomySubsystem>();
    auto& Rewards=*World->GetSubsystem<UEGStigmataSubsystem>();
    if (Scene==EEGSceneState::Transformation)
    {
        if (!World->IsPaused() || !Battle->Suspended() || !View->MovieFrame()) return Fail(TEXT("Interlude lost pause or media"));
        if (!bPausedForMovie)
        {
            ClockAtPause=Director->Time().Remaining;
            DecodedBeforePause=View->MoviesCompleted();
            bPausedForMovie=true;
        }
        if (!FMath::IsNearlyEqual(ClockAtPause,Director->Time().Remaining,.001f))
            return Fail(TEXT("A cinematic advanced the suspended round clock"));
        if (Age>.7) Capture(TEXT("Transformation"));
        return false;
    }
    if (bPausedForMovie)
    {
        if (World->IsPaused() || Battle->Suspended() || View->MoviesCompleted()!=DecodedBeforePause+1)
            return Fail(TEXT("The battle never recovered its media pause"));
        Log(TEXT("TRANSFORMATION=decoded_paused_resumed"));
        bResumedAfterMovie=true;
        bPausedForMovie=false;
    }
    if (Scene==EEGSceneState::Finale)
    {
        bFinale=true;
        if (View->Beat()!=PreviousBeat)
        {
            PreviousBeat=View->Beat();
            Observed=Now;
            Log(FString::Printf(TEXT("Finale=%d movie=%d speech=%d"),PreviousBeat,View->MovieFrame()!=nullptr,!View->Subtitle().IsEmpty()));
        }
        if (Age>.5) Capture(View->MovieFrame()?TEXT("FinaleMovie"):TEXT("FinaleDialogue"));
        return false;
    }
    if (Phase==EEGRunPhase::Settlement)
    {
        if (Scene!=EEGSceneState::Showdown) return Fail(TEXT("Settlement without chess master sequence"));
        if (Age>1.0) Capture(TEXT("MasterStrike"));
        return false;
    }
    if (bRestart)
    {
        if (Phase!=EEGRunPhase::Preparation || Age<.35) return false;
        if (FirstRun==Director->RunId() || !Director->Results().IsEmpty() || Director->Stage()!=1 ||
            Rewards.Read().Acquired.Num()!=0 || !Rewards.Read().Route.IsNone() || View->ImpactCount()!=0)
            return Fail(TEXT("New campaign retained a previous receipt, stage, route or director"));
        Log(TEXT("ROUND_TRIP=checked stage=1"));
        bReturning=true;
        if (!World->GetGameInstance()->GetSubsystem<UEGTransitionSubsystem>()->MainMenu()) return Fail(TEXT("Return to menu rejected"));
        return false;
    }
    while (Recorded<Director->Results().Num())
    {
        const auto& Result=Director->Results()[Recorded++];
        if (Result.Stage!=Recorded || !Result.RoundId.IsValid()) return Fail(TEXT("Duplicate or missing round receipt"));
        Log(FString::Printf(TEXT("receipt=%d won=%d elapsed=%.1f gold=%d corruption=%d impacts=%d"),
            Result.Stage,Result.bWon,Result.Time,Result.Gold,Director->Corruption(),View->ImpactCount()));
        if (View->ImpactCount()!=Recorded) return Fail(TEXT("Incorrect master impact count"));
    }
    if (Phase==EEGRunPhase::Reward)
    {
        if (Age<.5) return false;
        const auto Offer=Rewards.Offer();
        if (Offer.Ids.IsEmpty()) return Fail(TEXT("Empty reward"));
        Capture(Offer.bRoutes?TEXT("Routes"):TEXT("Rewards"));
        if (Age<.9) return false;
        FName Choice=Offer.bRoutes?Route:Offer.Ids[0];
        if (!Offer.bRoutes)
            for (FName Name:{FName(TEXT("Gold")),FName(TEXT("Discipline")),FName(TEXT("Daybreak")),FName(TEXT("Infinity"))})
                if (Offer.Ids.Contains(Name)) {Choice=Name;break;}
        if (!Offer.Ids.Contains(Choice) || !Director->Choose(Choice,Offer.Revision)) return Fail(TEXT("Reward rejected"));
        Log(FString::Printf(TEXT("reward=%s stage=%d"),*Choice.ToString(),Stage));
        return false;
    }
    if (Phase==EEGRunPhase::Preparation)
    {
        if (!FirstRun.IsValid())
        {
            for (TActorIterator<ASkeletalMeshActor> It(World);It;++It)
                if (It->ActorHasTag(TEXT("EG.TitleDouble"))) return Fail(TEXT("A menu double survived preparation"));
            int32 MasterPairs=0;
            for (TActorIterator<AEGSettlementDirector> It(World);It;++It)
            {
                if (It->IsHidden() || It->StationBody(true)->bHiddenInGame || It->StationBody(false)->bHiddenInGame)
                    return Fail(TEXT("Opening did not hand both visible masters to settlement"));
                ++MasterPairs;
            }
            if (MasterPairs!=1) return Fail(TEXT("Expected exactly one active settlement pair"));
            FirstRun=Director->RunId();
        }
        if (Director->Seed()!=Seed || Stage!=Started+1 || !Director->CanTrade()) return Fail(TEXT("Unexpected seed, stage or interactivity"));
        if (Age<.25) return false;
        auto Order=NextPurchase(Economy);
        if (Order)
        {
            if (++Orders>110 || Economy.Execute(*Order)!=EEGOrderResult::Success) return Fail(TEXT("Legal preparation transaction did not publish"));
            return false;
        }
        for (const auto* Unit:Economy.BoardUnits())
        {
            auto* Rig=Unit->FindComponentByClass<UEGAvatarComponent>();
            if (!Rig || !Rig->Ready()) return Fail(TEXT("Deployed piece has no live presentation"));
        }
        Capture(TEXT("Preparation"));
        if (Age<1.4) return false;
        FString Roster;
        for (const auto& R:Economy.Party().Records)
            if (R.IsDeployed()) Roster+=FString::Printf(TEXT(" %s-%d@%d,%d"),*R.Hero()->StatRowHandle.RowName.ToString(),R.Level,R.Cell.X,R.Cell.Y);
        Log(FString::Printf(TEXT("stage=%d gold=%d legal_orders=%d board=%s"),Stage,Economy.Wallet().Gold,Orders,*Roster));
        if (!Director->BeginCombat()) return Fail(TEXT("BeginCombat rejected"));
        ++Started;
        return false;
    }
    if (Phase==EEGRunPhase::Combat)
    {
        if (Age>2.) Capture(Stage==7?TEXT("Boss"):TEXT("Battle"));
        if (Age>.2)
            for (AEGChessUnit* Unit:Battle->Units())
            {
                auto* Rig=Unit->FindComponentByClass<UEGAvatarComponent>();
                if (!Rig || !Rig->Ready()) return Fail(FString::Printf(TEXT("Combatant without AnimGraph: %s"),*GetNameSafe(Unit->Spec().Definition)));
            }
        return false;
    }
    if (Phase==EEGRunPhase::Finished)
    {
        if (Age<.8) return false;
        Log(FString::Printf(TEXT("cues=%d requests=%d playing=%d commits=%d hits=%d"),
            Outputs->CueCount,Outputs->AudioCount,Outputs->ActiveSounds,Outputs->Releases,Outputs->Damage));
        if (!Director->Won()) return Fail(FString::Printf(TEXT("Natural defeat at stage %d"),Stage));
        int32 MovieCount=0;
        for (const auto& Entry:EGGameData::Config()->Finale) MovieCount+=!Entry.Movie.IsNull();
        if (MovieCount<1 || View->MoviesCompleted()<MovieCount || View->MoviesOpened()!=View->MoviesCompleted())
            return Fail(TEXT("Cinematic decoders did not complete all movies"));
        if (Route==TEXT("OriginFlower") && !bResumedAfterMovie)
            return Fail(TEXT("The solo route did not perform its transformation"));
        if (Recorded!=7 || Started!=7 || !bFinale || PreviousBeat!=EGGameData::Config()->Finale.Num()-1 ||
            Rewards.Read().Route!=Route || Outputs->CueCount==0 || Outputs->Releases==0 || Outputs->Damage==0 ||
            Outputs->AudioCount==0 || (World->AllowAudioPlayback() && Outputs->ActiveSounds==0))
            return Fail(TEXT("Incomplete seven-stage, finale, cue or audio evidence"));
        Log(FString::Printf(TEXT("OUTCOME=natural_victory stage=7 route=%s"),*Route.ToString()));
        bRestart=true;
        if (!Director->Restart(Seed+1)) return Fail(TEXT("Restart rejected"));
    }
    return false;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGFullCampaignPIE,"ElyGambit.Integration.FullFlow.Natural",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FEGFullCampaignPIE::RunTest(const FString&)
{
    if (!GEditor || !GUnrealEd || GEditor->PlayWorld || !FApp::CanEverRender())
    {
        AddError(TEXT("This integration contract requires an idle graphical editor"));
        return false;
    }
    FString Entry;
    if (!GConfig->GetString(TEXT("/Script/EngineSettings.GameMapsSettings"),TEXT("GameDefaultMap"),Entry,GEngineIni) ||
        !TestEqual(TEXT("Configured menu matches the primary catalog"),Entry,EGGameData::BoardMapName().ToString())) return false;
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(Entry));
    ADD_LATENT_AUTOMATION_COMMAND(FEGStartInWindow());
    ADD_LATENT_AUTOMATION_COMMAND(FEGObserveCampaign(this));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}
#endif
