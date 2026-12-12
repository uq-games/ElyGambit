#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/GarbageCollection.h"
#include "Character/EGChessUnit.h"
#include "Components/EGHeroSkillComponent.h"
#include "Data/EGHeroDefinition.h"
#include "Game/EGChessGameMode.h"
#include "Game/EGHeroRoster.h"
#include "Game/EGMatchManager.h"
#include "UI/EGInspectionSelection.h"
#include "UI/EGUnitInspectionView.h"
#include "UI/WidgetController/EGOverlayWidgetController.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGInspectionSelectionLifecycleTest,
 "ElyGambit.UI.InspectionSelectionLifecycle", EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FEGInspectionSelectionLifecycleTest::RunTest(const FString&)
{
 TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GEngine));
 Instance->InitializeStandalone();
 UWorld* World=Instance->GetWorld();
 ON_SCOPE_EXIT
 {
  if(World){World->BeginTearingDown();World->EndPlay(EEndPlayReason::Quit);}
  Instance->Shutdown();
  if(World){World->DestroyWorld(false);GEngine->DestroyWorldContext(World);}
 };
 if(!TestNotNull(TEXT("Standalone world"),World))return false;
 World->GetWorldSettings()->DefaultGameMode=AEGChessGameMode::StaticClass();
 FURL URL;World->SetGameMode(URL);World->InitializeActorsForPlay(URL);World->BeginPlay();
 auto* Mode=World->GetAuthGameMode<AEGChessGameMode>();
 auto* Player=World->SpawnActor<APlayerController>();
 if(!TestNotNull(TEXT("Mode"),Mode)||!TestNotNull(TEXT("Roster"),Mode->GetRoster())||
    !TestNotNull(TEXT("Player"),Player)||!TestNotNull(TEXT("Match"),Mode->GetMatch()))return false;
 auto* Roster=Mode->GetRoster();
 TStrongObjectPtr<UEGHeroDefinition> Definition(NewObject<UEGHeroDefinition>());
 Definition->HeroId=TEXT("InspectionLifecycle");
 const FGuid Id=Roster->AddHero(Definition.Get());
 if(!TestTrue(TEXT("Roster hero created"),Id.IsValid())||
    !TestTrue(TEXT("Hero remains deployed across stages"),Roster->SetDeployment(Id,{0,1})))return false;
 auto* First=Mode->SpawnRosterHero(Id);
 if(!TestNotNull(TEXT("First combat incarnation"),First))return false;

 TStrongObjectPtr<UEGOverlayWidgetController> Controller(NewObject<UEGOverlayWidgetController>(Instance.Get()));
 TStrongObjectPtr<UEGOverlayWidgetController> OtherController(NewObject<UEGOverlayWidgetController>(Instance.Get()));
 FEGWidgetControllerParams Params;Params.PlayerController=Player;
 Controller->SetWidgetControllerParams(Params);Controller->BindCallbacksToDependencies();
 TStrongObjectPtr<UEGInspectionSelection> Selection(NewObject<UEGInspectionSelection>(Instance.Get()));
 int32 Changes=0,Destroyed=0,Invalidated=0;
 Selection->OnChanged.AddLambda([&](){++Changes;});
 Selection->OnActorDestroyed.AddLambda([&](){++Destroyed;});
 Selection->OnSelectionInvalidated.AddLambda([&](){++Invalidated;});
 ON_SCOPE_EXIT {Selection->Clear();Selection->OnChanged.Clear();Selection->OnActorDestroyed.Clear();Selection->OnSelectionInvalidated.Clear();Controller->Shutdown();OtherController->Shutdown();};
 Selection->SetController(Controller.Get());
 Selection->SelectUnit(First,Roster);Selection->SelectUnit(First,Roster);
 TestTrue(TEXT("Selection tracks persistent hero"),Selection->HasSelection()&&Selection->GetHeroId()==Id);
 TestEqual(TEXT("Repeated selection binds one attribute listener"),First->OnAttributeChanged.GetAllObjects().FilterByPredicate([&](UObject* O){return O==Selection.Get();}).Num(),1);
 TestEqual(TEXT("Repeated selection binds one status listener"),First->GetHeroSkill()->OnStatusChanged.GetAllObjects().FilterByPredicate([&](UObject* O){return O==Selection.Get();}).Num(),1);
 const int32 BeforeChange=Changes;
 First->OnAttributeChanged.Broadcast(TEXT("Health"),100.f,90.f);
 TestEqual(TEXT("Attribute update notifies view once"),Changes,BeforeChange+1);
 First->GetHeroSkill()->OnStatusChanged.Broadcast();
 TestEqual(TEXT("Status update notifies view once"),Changes,BeforeChange+2);
 Roster->OnHeroChanged.Broadcast(FGuid::NewGuid());
 TestEqual(TEXT("Unrelated hero change is ignored"),Changes,BeforeChange+2);
 TestTrue(TEXT("Snapshot has selected definition"),Selection->CaptureView().Definition==Definition.Get());

 auto* Other=World->SpawnActor<AEGChessUnit>();
 if(!TestNotNull(TEXT("Second independent unit"),Other)||
    !TestTrue(TEXT("Independent unit initialized"),Other->InitializeUnit(Definition.Get(),FGuid::NewGuid(),EEGFaction::Enemy)))return false;
 Selection->SelectUnit(Other,Roster);
 TestFalse(TEXT("Changing unit unbinds old actor"),First->OnAttributeChanged.GetAllObjects().Contains(Selection.Get()));
 TestFalse(TEXT("Unrelated unit does not retain old roster"),Roster->OnHeroChanged.GetAllObjects().Contains(Selection.Get()));
 Selection->SelectUnit(First,Roster);
 TestFalse(TEXT("Changing back unbinds other actor"),Other->OnAttributeChanged.GetAllObjects().Contains(Selection.Get()));

 if(!TestTrue(TEXT("Enter combat"),Mode->GetMatch()->EnterCombat()))return false;
 Selection->Rebind();
 TestTrue(TEXT("Controller finds active incarnation"),Selection->GetUnit()==First);
 Selection->SetController(nullptr);Selection->Rebind();
 TestNull(TEXT("Unbound controller releases incarnation"),Selection->GetUnit());
 TestFalse(TEXT("Old actor no longer subscribed"),First->OnAttributeChanged.GetAllObjects().Contains(Selection.Get()));
 Selection->SetController(Controller.Get());Selection->Rebind();
 TestTrue(TEXT("Rebound controller finds same incarnation"),Selection->GetUnit()==First);
 // Two actual controller objects in the same world: the second starts without a
 // player source, then receives one. The selection must consult the new object.
 Selection->SetController(OtherController.Get());Selection->Rebind();
 TestNull(TEXT("New controller without a player does not use the old controller's actor"),Selection->GetUnit());
 TestFalse(TEXT("Switching controllers unbinds the previous actor"),First->OnAttributeChanged.GetAllObjects().Contains(Selection.Get()));
 const int32 ChangesAfterSwitch=Changes;
 First->OnAttributeChanged.Broadcast(TEXT("Health"),90.f,80.f);
 TestEqual(TEXT("Old actor no longer notifies after controller switch"),Changes,ChangesAfterSwitch);
 auto* OtherPlayer=World->SpawnActor<APlayerController>();
 if(!TestNotNull(TEXT("Second controller player"),OtherPlayer))return false;
 FEGWidgetControllerParams OtherParams;OtherParams.PlayerController=OtherPlayer;
 OtherController->SetWidgetControllerParams(OtherParams);OtherController->BindCallbacksToDependencies();
 Selection->Rebind();
 TestTrue(TEXT("New controller resolves the active actor through its own player"),Selection->GetUnit()==First);

 if(!TestTrue(TEXT("Resolve stage"),Mode->ResolveCombat(true))||!TestTrue(TEXT("Advance stage"),Mode->NextStage()))return false;
 TestEqual(TEXT("Destroyed actor emitted one loss"),Destroyed,1);
 TestTrue(TEXT("Roster identity survives actor teardown"),Selection->HasSelection()&&Selection->GetHeroId()==Id);
 if(!TestTrue(TEXT("Enter next combat"),Mode->GetMatch()->EnterCombat()))return false;
 Selection->Rebind();
 auto* Second=Selection->GetUnit();
 if(!TestNotNull(TEXT("New incarnation found through controller"),Second))return false;
 TestTrue(TEXT("New incarnation differs from destroyed one"),Second!=First);
 TestTrue(TEXT("New actor has selection listener"),Second->OnAttributeChanged.GetAllObjects().Contains(Selection.Get()));
 Selection->Clear();Selection->Clear();
 TestFalse(TEXT("Repeated clear unbinds new actor"),Second->OnAttributeChanged.GetAllObjects().Contains(Selection.Get()));
 TestFalse(TEXT("Repeated clear unbinds roster"),Roster->OnHeroChanged.GetAllObjects().Contains(Selection.Get()));
 TestFalse(TEXT("Repeated clear invalidates selection"),Selection->HasSelection());

 const int32 ExistingActorListeners=Second->OnAttributeChanged.GetAllObjects().Num();
 TWeakObjectPtr<UEGInspectionSelection> WeakDisposable;
 {
  TStrongObjectPtr<UEGInspectionSelection> Disposable(NewObject<UEGInspectionSelection>(Instance.Get()));
  WeakDisposable=Disposable.Get();Disposable->SelectUnit(Second,nullptr);
  TestTrue(TEXT("Temporary model subscribed to actor"),Second->OnAttributeChanged.GetAllObjects().Contains(Disposable.Get()));
 }
 CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
 TestFalse(TEXT("Gameplay delegate does not retain discarded model"),WeakDisposable.IsValid());
 TestEqual(TEXT("Discarded model removes only its own listener"),Second->OnAttributeChanged.GetAllObjects().Num(),ExistingActorListeners);

 Selection->SelectUnit(Second,Roster);
 Roster->ResetRun();
 TestEqual(TEXT("Roster reset invalidates selection once"),Invalidated,1);
 TestFalse(TEXT("Roster reset clears selection and actor bindings"),Selection->HasSelection());
 TestFalse(TEXT("Roster reset unbinds actor"),Second->OnAttributeChanged.GetAllObjects().Contains(Selection.Get()));
 return true;
}
#endif
