#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Tests/EGActionReentrancyProbe.h"
#include "../../../ElyGambit/Private/Tests/EGProductionTestAssets.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "UObject/StrongObjectPtr.h"
#include "Game/EGDemoGameMode.h"
#include "Game/EGPieceTestGameMode.h"
#include "Game/EGMatchManager.h"
#include "Game/EGCardManager.h"
#include "Data/EGRunDefinition.h"
#include "Data/EGCardDefinition.h"
#include "Data/EGHeroDefinition.h"
#include "Data/EGHeroConfig.h"
#include "Placement/EGBoardScene.h"
#include "Placement/EGDeploymentBoard.h"
#include "Actor/EGBoard.h"
#include "Character/EGDemoCombatUnit.h"
#include "Character/EGVillVEmplacement.h"
#include "Components/EGCombatComponent.h"
#include "AbilitySystem/EGAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "EGGameplayTags.h"

namespace
{
/** Real human assets with a private behavior subclass; no source assets are modified. */
struct FActionReentrancyWorld
{
 TStrongObjectPtr<UGameInstance> GI{NewObject<UGameInstance>(GEngine)};
 UWorld* World=nullptr;
 AEGDemoGameMode* Mode=nullptr;
 AEGCardManager* Cards=nullptr;
 AEGChessUnit* Human=nullptr;
 TArray<AEGChessUnit*> Enemies;
 bool bEntered=false;
 explicit FActionReentrancyWorld(FAutomationTestBase& Test,bool bFailOpening=false)
 {
  GI->InitializeStandalone();World=GI->GetWorld();
  if(!Test.TestNotNull(TEXT("Standalone world"),World))return;
  World->GetWorldSettings()->DefaultGameMode=AEGDemoGameMode::StaticClass();
  FURL URL;World->SetGameMode(URL);Mode=World->GetAuthGameMode<AEGDemoGameMode>();
  if(!Test.TestNotNull(TEXT("Game mode"),Mode))return;
  TSoftObjectPtr<UEGCardDefinition> FormalHuman;
  Mode->UnitClass=AEGDemoCombatUnit::StaticClass();Mode->RunDefinition=EGProductionTestAssets::ResolveRun(Test,&FormalHuman);
  auto* Scene=World->SpawnActor<AEGBoardSceneSettings>();auto* Grid=World->SpawnActor<AEGDeploymentBoard>();
  Cards=World->SpawnActor<AEGCardManager>();
  if(!Scene||!Grid||!Cards||!Mode->RunDefinition)return;
  Grid->Columns=Grid->Rows=7;Grid->PlayerRows=3;Grid->NeutralRows=1;Grid->CellWidth=Grid->CellDepth=500.f;
  Cards->Board=Grid;Scene->Manager=Cards;Scene->Board=Grid;
  Scene->CombatBoard=World->SpawnActor<AEGBoard>();Scene->CombatBoard->Dimensions={7,7};
  World->InitializeActorsForPlay(URL);World->BeginPlay();
  auto* Source=FormalHuman.LoadSynchronous();
  if(!Test.TestNotNull(TEXT("Formal human card"),Source)||!Source->HeroDefinition||!Source->HeroDefinition->SkillDefinition)return;
  auto* Card=DuplicateObject<UEGCardDefinition>(Source,GI.Get());
  Card->HeroDefinition=DuplicateObject<UEGHeroDefinition>(Source->HeroDefinition,Card);
  auto* Hero=Card->HeroDefinition.Get();
  Hero->SkillDefinition=DuplicateObject<UEGHeroSkillDefinition>(Source->HeroDefinition->SkillDefinition,Hero);
  Hero->SkillDefinition->BehaviorClass=UEGActionReentrancyHumanBehavior::StaticClass();
  if(!Cards->GrantCard(Card)||!Cards->TryDeployHandCard(Cards->GetHand().Last().InstanceId,{2,1}))return;
  UEGActionReentrancyHumanBehavior::bDestroyDuringBattleConfigure=bFailOpening;
  bEntered=Mode->EnterCombat();
  if(bEntered)Mode->BattleRules->CompleteOpeningForTests();
  UEGActionReentrancyHumanBehavior::bDestroyDuringBattleConfigure=false;
  for(auto* Unit:Mode->GetCombatUnits())if(IsValid(Unit))
  {
   Unit->GetCombat()->SetComponentTickEnabled(false);Unit->GetCharacterMovement()->DisableMovement();
   if(Unit->GetDefinition()->HeroKind==EEGHeroKind::ElysiaHerrscher)Human=Unit;
   else if(IEGCombatant::Execute_GetFaction(Unit)==EEGFaction::Enemy)Enemies.Add(Unit);
  }
  if(Human)for(int32 I=0;I<Enemies.Num();++I)Enemies[I]->SetActorLocation(Grid->CellToWorld({2+I,4})+FVector(0,0,88));
 }
 ~FActionReentrancyWorld()
 {
  UEGActionReentrancyHumanBehavior::bDestroyDuringBattleConfigure=false;
  if(World){World->BeginTearingDown();World->EndPlay(EEndPlayReason::Quit);GI->Shutdown();World->DestroyWorld(false);GEngine->DestroyWorldContext(World);}
 }
 bool Ready()const{return Human&&Enemies.Num()>0&&Mode&&Mode->BattleRules->IsCombatRunning();}
 void Tick(){++GFrameCounter;World->Tick(LEVELTICK_All,.05f);}
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGActionFinishReentrancy,
 "ElyGambit.Combat.ActionFinishReentrancy",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FEGActionFinishReentrancy::RunTest(const FString&)
{
 for(const auto Scenario:{EEGActionReentrancyProbeMode::Cancel,EEGActionReentrancyProbeMode::Stop,
                          EEGActionReentrancyProbeMode::Destroy,EEGActionReentrancyProbeMode::RejectRestart})
 {
  FActionReentrancyWorld E(*this);if(!TestTrue(TEXT("Real human battle fixture"),E.Ready()))return false;
  auto* Skill=E.Human->GetHeroSkill();auto* Behavior=Cast<UEGActionReentrancyHumanBehavior>(Skill->GetBehavior());
  if(!TestNotNull(TEXT("Instrumented production behavior"),Behavior))return false;
  TStrongObjectPtr<UEGActionReentrancyHumanBehavior> KeepBehavior(Behavior);
  TStrongObjectPtr<UEGActionReentrancyProbe> Probe(NewObject<UEGActionReentrancyProbe>(E.GI.Get()));
  Probe->Skill=Skill;Probe->Battle=E.Mode->BattleRules;Probe->Unit=E.Human;Probe->Mode=Scenario;
  Skill->OnStatusChanged.AddDynamic(Probe.Get(),&UEGActionReentrancyProbe::StatusChanged);
  const FDelegateHandle PresentationHandle=Behavior->OnPresentationPhaseChanged.AddUObject(Probe.Get(),&UEGActionReentrancyProbe::PresentationChanged);
  E.Human->GetAbilitySystemComponent()->SetNumericAttributeBase(UEGAttributeSet::GetManaAttribute(),100.f);
  if(!TestTrue(TEXT("Entry begins"),Skill->BeginAction(true)))return false;
  Skill->AnimationEvent(TEXT("Release"));Probe->bArmed=true;
  const FGuid OldRound=E.Mode->BattleRules->GetRoundId();
  Skill->AnimationEvent(TEXT("Finish"));
  TestEqual(TEXT("Completion status callback ran once"),Probe->OriginCallbacks,1);
  TestEqual(TEXT("Interrupted completion does not publish Origin"),Probe->OriginPublications,0);
  TestEqual(TEXT("Behavior action ended once"),KeepBehavior->Ended,1);
  if(Scenario!=EEGActionReentrancyProbeMode::Destroy)
  {
   TestFalse(TEXT("Interrupted entry leaves no Origin"),KeepBehavior->IsOriginActive());
   TestEqual(TEXT("Committed entry does not refund mana"),E.Human->GetAttributes()->GetMana(),0.f);
   TestFalse(TEXT("Action identity is cleared"),Skill->IsActionRunning()||Skill->ActionId.IsValid());
   TestFalse(TEXT("Acting tag removed"),E.Human->GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::Acting));
   TestFalse(TEXT("Casting tag removed"),E.Human->GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::Casting));
  }
  if(Scenario==EEGActionReentrancyProbeMode::RejectRestart)
  {
   TestFalse(TEXT("Configure is rejected while ActionEnded runs"),Probe->bConfigureAccepted);
   TestFalse(TEXT("A new battle is rejected before replacing its identity"),Probe->bStartAccepted);
   TestEqual(TEXT("Rejected restart preserves current round"),E.Mode->BattleRules->GetRoundId(),OldRound);
   TestTrue(TEXT("Next action starts after finishing transaction"),Skill->BeginAction(false));
   Skill->CancelAction();
  }
  if(Scenario==EEGActionReentrancyProbeMode::Stop)
  {
   TestFalse(TEXT("Stopped battle invalidates old round"),E.Mode->BattleRules->IsBattleActive());
   TestTrue(TEXT("A later round configures after teardown"),E.Mode->BattleRules->Start({}));
   TestTrue(TEXT("Later round has a new identity"),E.Mode->BattleRules->GetRoundId()!=OldRound);
  }
  if(Scenario==EEGActionReentrancyProbeMode::Destroy)
   TestTrue(TEXT("Destroy ends the owner synchronously"),!IsValid(E.Human)||E.Human->IsActorBeingDestroyed());
  KeepBehavior->OnPresentationPhaseChanged.Remove(PresentationHandle);
 }
 return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGActionRefundReentrancy,
 "ElyGambit.Combat.ActionRefundReentrancy",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FEGActionRefundReentrancy::RunTest(const FString&)
{
 FActionReentrancyWorld E(*this);if(!TestTrue(TEXT("Real human battle fixture"),E.Ready()))return false;
 auto* Skill=E.Human->GetHeroSkill();auto* ASC=E.Human->GetAbilitySystemComponent();
 auto* Behavior=Cast<UEGActionReentrancyHumanBehavior>(Skill->GetBehavior());
 if(!TestNotNull(TEXT("Human behavior"),Behavior))return false;
 ASC->SetNumericAttributeBase(UEGAttributeSet::GetManaAttribute(),100.f);
 if(!TestTrue(TEXT("Uncommitted entry starts"),Skill->BeginAction(true)))return false;
 TStrongObjectPtr<UEGActionReentrancyProbe> Probe(NewObject<UEGActionReentrancyProbe>(E.GI.Get()));
 Probe->Skill=Skill;Probe->Unit=E.Human;Probe->bArmed=true;
 E.Human->OnAttributeChanged.AddDynamic(Probe.Get(),&UEGActionReentrancyProbe::AttributeChanged);
 Skill->CancelAction();
 TestEqual(TEXT("Mana change is committed once despite recursive refund"),Probe->ManaIncreases,1);
 TestEqual(TEXT("Only the listener's explicit mana reduction follows the refund"),E.Human->GetAttributes()->GetMana(),50.f);
 TestEqual(TEXT("Behavior receives one ending"),Behavior->Ended,1);
 TestFalse(TEXT("Nested cancellation leaves no action"),Skill->IsActionRunning()||Skill->ActionId.IsValid());
 E.Human->OnAttributeChanged.RemoveDynamic(Probe.Get(),&UEGActionReentrancyProbe::AttributeChanged);
 return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGActionOpeningFailure,
 "ElyGambit.Combat.OpeningConfigureFailureRecovers",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FEGActionOpeningFailure::RunTest(const FString&)
{
 FActionReentrancyWorld E(*this,true);
 if(!TestNotNull(TEXT("Mode"),E.Mode)||!TestTrue(TEXT("Combat setup initially entered"),E.bEntered))return false;
 const FGuid FailedRound=E.Mode->BattleRules->GetRoundId();
 if(!TestTrue(TEXT("Injected failure has an active recovery round"),FailedRound.IsValid()&&E.Mode->BattleRules->IsOpeningFailurePending()))return false;
 const int32 Stage=E.Mode->GetMatch()->GetStageNumber(),Corruption=E.Mode->GetMatch()->GetCorruption();
 const int64 Gold=E.Cards->GetGold();const int32 HandCount=E.Cards->GetHand().Num();
 TestFalse(TEXT("Failed opening never starts combat"),E.Mode->BattleRules->IsCombatRunning());
 for(int32 I=0;I<10&&E.Mode->GetMatch()->GetPhase()==EEGMatchPhase::Combat;++I)E.Tick();
 TestEqual(TEXT("Same failed opening returns to preparation"),E.Mode->GetMatch()->GetPhase(),EEGMatchPhase::Preparation);
 TestFalse(TEXT("Failed battle is torn down"),E.Mode->BattleRules->IsBattleActive());
 TestEqual(TEXT("Recovery does not advance stage"),E.Mode->GetMatch()->GetStageNumber(),Stage);
 TestEqual(TEXT("Recovery does not add corruption"),E.Mode->GetMatch()->GetCorruption(),Corruption);
 TestEqual(TEXT("Recovery does not grant or spend gold"),E.Cards->GetGold(),Gold);
 TestEqual(TEXT("Recovery preserves hand count"),E.Cards->GetHand().Num(),HandCount);
 E.Mode->HandleOpeningFailure(FailedRound);E.Tick();
 TestEqual(TEXT("Stale recovery cannot affect the next state"),E.Mode->GetMatch()->GetPhase(),EEGMatchPhase::Preparation);
 return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGSummonSpawnTransaction,
 "ElyGambit.Combat.SummonSpawnTransaction",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FEGSummonSpawnTransaction::RunTest(const FString&)
{
 for(const bool bDevice:{false,true})for(const int32 Scenario:{1,2,3})
 {
  if(bDevice&&Scenario==3)continue;
  FActionReentrancyWorld E(*this);if(!TestTrue(TEXT("Spawn fixture running"),E.Ready()))return false;
  auto* Hero=E.Human;auto* Battle=E.Mode->BattleRules.Get();
  TStrongObjectPtr<UEGHeroDefinition> Definition(DuplicateObject<UEGHeroDefinition>(Hero->GetDefinition(),E.GI.Get()));
  Definition->SkillDefinition=DuplicateObject<UEGHeroSkillDefinition>(Hero->GetDefinition()->SkillDefinition,Definition.Get());
  Definition->SkillDefinition->BehaviorClass=UEGSpawnTransactionProbeBehavior::StaticClass();
  Definition->HeroKind=EEGHeroKind::Knight;
  if(bDevice)Definition->CombatActorClass=AEGVillVEmplacement::StaticClass();
  Hero->GetDefinition()->SummonDefinition=Definition.Get();
  const int32 UnitsBefore=E.Mode->GetBattleUnits().Num();const FGuid OldRound=Battle->GetRoundId();
  UEGSpawnTransactionProbeBehavior::Source=Hero;UEGSpawnTransactionProbeBehavior::Context=Battle;
  UEGSpawnTransactionProbeBehavior::Injection=Scenario;
  UEGSpawnTransactionProbeBehavior::bDuringBattleConfigure=Scenario!=2;
  UEGSpawnTransactionProbeBehavior::bRestartAccepted=false;UEGSpawnTransactionProbeBehavior::Fired=0;
  ON_SCOPE_EXIT{UEGSpawnTransactionProbeBehavior::Injection=0;UEGSpawnTransactionProbeBehavior::Source.Reset();UEGSpawnTransactionProbeBehavior::Context.Reset();};
  AEGChessUnit* Result=bDevice?E.Mode->SpawnBattleEmplacement(Definition.Get(),Hero,0,Hero->GetActorLocation()+FVector(600,0,0)):
   Battle->SpawnKnight(Hero,1.f,.25f);
  TestNull(TEXT("Interrupted spawn returns no unit"),Result);
  TestEqual(TEXT("Lifecycle injection reached configured stage"),UEGSpawnTransactionProbeBehavior::Fired,1);
  TestEqual(TEXT("Interrupted spawn leaves no extra combat unit"),E.Mode->GetBattleUnits().Num(),UnitsBefore);
  if(Scenario==2)
  {
   TestTrue(TEXT("Callback started a new round"),UEGSpawnTransactionProbeBehavior::bRestartAccepted);
   TestTrue(TEXT("New round identity differs"),Battle->IsBattleActive()&&Battle->GetRoundId()!=OldRound);
   TestEqual(TEXT("Old spawn did not enter new round"),Battle->SummonCount(),0);
  }
  if(Scenario==3)
  {
   TestTrue(TEXT("Source survives failed spawn"),IsValid(Hero)&&IEGCombatant::Execute_IsAlive(Hero));
   TestNotNull(TEXT("Failed configuration refunds knight reservation"),Battle->SpawnKnight(Hero,1.f,.25f));
  }
 }
 return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGPieceTestOpeningRecovery,
 "ElyGambit.Combat.PieceTestOpeningRecovery",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FEGPieceTestOpeningRecovery::RunTest(const FString&)
{
 TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GEngine));
 Instance->InitializeStandalone();UWorld* World=Instance->GetWorld();
 ON_SCOPE_EXIT
 {
  UEGActionReentrancyHumanBehavior::bDestroyDuringBattleConfigure=false;
  if(World){World->BeginTearingDown();World->EndPlay(EEndPlayReason::Quit);}
  Instance->Shutdown();
  if(World){World->DestroyWorld(false);GEngine->DestroyWorldContext(World);}
 };
 if(!TestNotNull(TEXT("Sandbox world"),World))return false;
 World->GetWorldSettings()->DefaultGameMode=AEGPieceTestGameMode::StaticClass();
 FURL URL;World->SetGameMode(URL);
 auto* Grid=World->SpawnActor<AEGDeploymentBoard>();
 if(!TestNotNull(TEXT("Sandbox board"),Grid))return false;
 Grid->Columns=Grid->Rows=7;Grid->PlayerRows=3;Grid->NeutralRows=1;Grid->CellWidth=Grid->CellDepth=500.f;
 World->InitializeActorsForPlay(URL);World->BeginPlay();
 auto* Mode=World->GetAuthGameMode<AEGPieceTestGameMode>();
 if(!TestNotNull(TEXT("Sandbox game mode"),Mode))return false;
 TSoftObjectPtr<UEGCardDefinition> FormalHuman;
 if(!TestNotNull(TEXT("Production seed"),EGProductionTestAssets::ResolveRun(*this,&FormalHuman)))return false;
 auto* Card=FormalHuman.LoadSynchronous();
 if(!TestNotNull(TEXT("Human card"),Card)||!Card->HeroDefinition||!Card->HeroDefinition->SkillDefinition)return false;
 TStrongObjectPtr<UEGHeroDefinition> Hero(DuplicateObject<UEGHeroDefinition>(Card->HeroDefinition,Instance.Get()));
 Hero->SkillDefinition=DuplicateObject<UEGHeroSkillDefinition>(Card->HeroDefinition->SkillDefinition,Hero.Get());
 Hero->SkillDefinition->BehaviorClass=UEGActionReentrancyHumanBehavior::StaticClass();
 Mode->AvailablePieces={Hero.Get()};
 if(!TestTrue(TEXT("Human is prepared in the sandbox"),Mode->ResetTest()))return false;
 UEGActionReentrancyHumanBehavior::bDestroyDuringBattleConfigure=true;
 if(!TestTrue(TEXT("Combat entry accepted"),Mode->EnterCombat()))return false;
 Mode->BattleRules->CompleteOpeningForTests();
 UEGActionReentrancyHumanBehavior::bDestroyDuringBattleConfigure=false;
 auto* Match=Mode->GetMatch();auto* Battle=Mode->BattleRules.Get();
 const FGuid FailedRound=Battle->GetRoundId();
 if(!TestTrue(TEXT("Injected failure remains pending for this round"),FailedRound.IsValid()&&Battle->IsOpeningFailurePending()))return false;
 const int32 OriginalCorruption=Match->GetCorruption(),OriginalStage=Match->GetStageNumber();
 TestFalse(TEXT("Direct defeat request is rejected while recovery is pending"),Mode->ResolveCombat(false));
 TestFalse(TEXT("Direct victory request is rejected while recovery is pending"),Mode->ResolveCombat(true));
 TestEqual(TEXT("Direct requests leave match in combat until rollback"),Match->GetPhase(),EEGMatchPhase::Combat);
 for(int32 I=0;I<10&&Match->GetPhase()==EEGMatchPhase::Combat;++I)
 {++GFrameCounter;World->Tick(LEVELTICK_All,.2f);}
 TestEqual(TEXT("Actual sandbox tick returns to preparation"),Match->GetPhase(),EEGMatchPhase::Preparation);
 TestEqual(TEXT("Failure does not advance the stage"),Match->GetStageNumber(),OriginalStage);
 TestEqual(TEXT("Failure does not add corruption"),Match->GetCorruption(),OriginalCorruption);
 TestFalse(TEXT("Failed battle has stopped"),Battle->IsBattleActive());
 TestTrue(TEXT("Sandbox can be reset after recovery"),Mode->ResetTest());
 TestEqual(TEXT("Reset remains in preparation"),Match->GetPhase(),EEGMatchPhase::Preparation);
 return true;
}
#endif
