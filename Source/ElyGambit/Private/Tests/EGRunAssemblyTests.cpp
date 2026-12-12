#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Game/EGRunAssembly.h"
#include "Tests/EGProductionTestAssets.h"
#include "Data/EGHeroDefinition.h"
#include "Game/EGCardManager.h"
#include "Game/EGMatchManager.h"
#include "Placement/EGBoardScene.h"
#include "Placement/EGDeploymentBoard.h"
#include "Actor/EGBoard.h"
#include "Engine/GameInstance.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGRunAssemblyTest,
 "ElyGambit.Run.AssemblyModes",
 EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FEGRunAssemblyTest::RunTest(const FString&)
{
 TestEqual(TEXT("Native mode defaults to legacy compatibility"),
  GetDefault<AEGDemoGameMode>()->RunAssemblyMode,EEGRunAssemblyMode::LegacyAuto);
 TStrongObjectPtr<UEGRunDefinition> Seed(EGProductionTestAssets::ResolveRun(*this));
 if(!TestNotNull(TEXT("Production seed"),Seed.Get()))return false;
 const FString OriginalPath=TEXT("/Game/Blueprints/Game/Board7x7/MonsterSkills20261026/DA_TwoStageRun_Monsters.DA_TwoStageRun_Monsters");
 if(!TestEqual(TEXT("Legacy seed identity"),Seed->GetPathName(),OriginalPath))return false;
 if(!TestEqual(TEXT("Seed retains two authored stages"),Seed->Stages.Num(),2))return false;
 TestFalse(TEXT("Seed itself is not seven-stage"),Seed->bSevenStageRules);
 const int32 SeedGold=Seed->StartingGold,SeedCardCount=Seed->CardPool.Num();
 const auto SeedStartingCard=Seed->StartingCard;
 TStrongObjectPtr<UEGRunDefinition> Owner(NewObject<UEGRunDefinition>());
 TStrongObjectPtr<UEGRunDefinition> Alias(DuplicateObject<UEGRunDefinition>(Seed.Get(),Owner.Get()));
 if(!TestNotNull(TEXT("A distinct seed identity"),Alias.Get()))return false;
 const FString OfficialMap=TEXT("L_ElysianBoard_7x7");
 UEGRunDefinition* Result=nullptr;FString Error;

 TestTrue(TEXT("Authored mode accepts official map"),EGRunAssembly::Resolve(
  EEGRunAssemblyMode::UseAuthoredDefinition,Owner.Get(),Seed.Get(),OfficialMap,Result,Error));
 TestTrue(TEXT("Authored mode preserves exact seed"),Result==Seed.Get());
 TestTrue(TEXT("Legacy mode accepts different map"),EGRunAssembly::Resolve(
  EEGRunAssemblyMode::LegacyAuto,Owner.Get(),Seed.Get(),TEXT("AnotherMap"),Result,Error));
 TestTrue(TEXT("Legacy other map keeps authored seed"),Result==Seed.Get());
 TestTrue(TEXT("Legacy mode accepts different seed"),EGRunAssembly::Resolve(
  EEGRunAssemblyMode::LegacyAuto,Owner.Get(),Alias.Get(),OfficialMap,Result,Error));
 TestTrue(TEXT("Legacy other seed keeps authored definition"),Result==Alias.Get());

 if(!TestTrue(TEXT("Legacy official combination builds"),EGRunAssembly::Resolve(
  EEGRunAssemblyMode::LegacyAuto,Owner.Get(),Seed.Get(),OfficialMap,Result,Error)))return false;
 TStrongObjectPtr<UEGRunDefinition> Legacy(Result);
 if(!TestNotNull(TEXT("Legacy runtime definition"),Legacy.Get()))return false;
 if(!TestTrue(TEXT("Explicit assembly works outside official map and seed path"),EGRunAssembly::Resolve(
  EEGRunAssemblyMode::BuildSevenStageFromSeed,Owner.Get(),Alias.Get(),TEXT("AnotherMap"),Result,Error)))return false;
 TStrongObjectPtr<UEGRunDefinition> Explicit(Result);
 if(!TestNotNull(TEXT("Explicit runtime definition"),Explicit.Get()))return false;
 TestTrue(TEXT("Legacy build is a private run"),Legacy.Get()!=Seed.Get()&&Legacy->GetOuter()==Owner.Get());
 TestTrue(TEXT("Explicit build is a private run"),Explicit.Get()!=Alias.Get()&&Explicit->GetOuter()==Owner.Get());
 TestTrue(TEXT("Both builds enable campaign rules"),Legacy->bSevenStageRules&&Explicit->bSevenStageRules);
 TestEqual(TEXT("Legacy stage count"),Legacy->Stages.Num(),7);
 TestEqual(TEXT("Explicit stage count"),Explicit->Stages.Num(),7);
 TestEqual(TEXT("Starting gold matches legacy"),Explicit->StartingGold,Legacy->StartingGold);
 TestEqual(TEXT("Opening count matches legacy"),Explicit->StartingCards,Legacy->StartingCards);
 TestEqual(TEXT("Population matches legacy"),Explicit->CardRules.DeploymentLimit,Legacy->CardRules.DeploymentLimit);
 TestTrue(TEXT("Card pool matches legacy"),Explicit->CardPool==Legacy->CardPool);
 for(int32 I=0;I<FMath::Min(Explicit->Stages.Num(),Legacy->Stages.Num());++I)
 {
  const auto& A=Legacy->Stages[I];const auto& B=Explicit->Stages[I];
  TestEqual(TEXT("Stage identity matches"),B.StageId,A.StageId);
  TestEqual(TEXT("Stage time matches"),B.StageBattleTimeLimit,A.StageBattleTimeLimit);
  TestEqual(TEXT("Stage income matches"),B.CompletionGold,A.CompletionGold);
  TestEqual(TEXT("Stage enemy count matches"),B.Enemies.Num(),A.Enemies.Num());
  for(int32 J=0;J<FMath::Min(A.Enemies.Num(),B.Enemies.Num());++J)
  {
   const auto& EnemyA=A.Enemies[J];const auto& EnemyB=B.Enemies[J];
   TestEqual(TEXT("Enemy cell matches"),EnemyB.Cell,EnemyA.Cell);
   TestEqual(TEXT("Enemy level matches"),EnemyB.Level,EnemyA.Level);
   TestEqual(TEXT("Enemy copy rule matches"),EnemyB.bCorruptedCopy,EnemyA.bCorruptedCopy);
   if(TestNotNull(TEXT("Legacy enemy definition"),EnemyA.Definition.Get())&&
      TestNotNull(TEXT("Explicit enemy definition"),EnemyB.Definition.Get()))
   {
    TestEqual(TEXT("Enemy identity matches"),EnemyB.Definition->HeroId,EnemyA.Definition->HeroId);
    TestEqual(TEXT("Enemy health matches"),EnemyB.Definition->GetBaseStats().MaxHealth,EnemyA.Definition->GetBaseStats().MaxHealth);
    TestEqual(TEXT("Enemy attack matches"),EnemyB.Definition->GetBaseStats().AttackPower,EnemyA.Definition->GetBaseStats().AttackPower);
   }
  }
  if(!A.OrdinaryMonsterDefinitions.IsEmpty()&&!B.OrdinaryMonsterDefinitions.IsEmpty())
  {
   TestTrue(TEXT("Generated monsters are private to their own run"),
    A.OrdinaryMonsterDefinitions[0]!=B.OrdinaryMonsterDefinitions[0]&&
    A.OrdinaryMonsterDefinitions[0]->GetOuter()==Legacy.Get()&&B.OrdinaryMonsterDefinitions[0]->GetOuter()==Explicit.Get());
  }
 }
 TestEqual(TEXT("Seed remains two stages after assembly"),Seed->Stages.Num(),2);
 TestFalse(TEXT("Seed campaign flag remains unchanged"),Seed->bSevenStageRules);
 TestEqual(TEXT("Seed economy remains unchanged"),Seed->StartingGold,SeedGold);
 TestEqual(TEXT("Seed pool remains unchanged"),Seed->CardPool.Num(),SeedCardCount);
 TestTrue(TEXT("Seed opening remains unchanged"),Seed->StartingCard==SeedStartingCard);

 Result=Seed.Get();
 TestFalse(TEXT("Missing seed fails"),EGRunAssembly::Resolve(EEGRunAssemblyMode::UseAuthoredDefinition,Owner.Get(),nullptr,OfficialMap,Result,Error));
 TestTrue(TEXT("Missing seed leaves no result"),Result==nullptr&&!Error.IsEmpty());
 Result=Seed.Get();
 TestFalse(TEXT("Unknown mode fails"),EGRunAssembly::Resolve(static_cast<EEGRunAssemblyMode>(255),Owner.Get(),Seed.Get(),OfficialMap,Result,Error));
 TestTrue(TEXT("Unknown mode leaves no result"),Result==nullptr&&!Error.IsEmpty());
 TStrongObjectPtr<UEGRunDefinition> InvalidSeed(NewObject<UEGRunDefinition>());
 TestFalse(TEXT("Invalid seed cannot build campaign"),EGRunAssembly::Resolve(
  EEGRunAssemblyMode::BuildSevenStageFromSeed,Owner.Get(),InvalidSeed.Get(),OfficialMap,Result,Error));
 TestTrue(TEXT("Failed build leaves no result"),Result==nullptr&&!Error.IsEmpty());

 // Exercise the actual StartPlay integration in independent fixture worlds.
 for(const EEGRunAssemblyMode Mode:{EEGRunAssemblyMode::LegacyAuto,EEGRunAssemblyMode::UseAuthoredDefinition,EEGRunAssemblyMode::BuildSevenStageFromSeed})
 {
  if(!GEngine)return false;
  TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GEngine));Instance->InitializeStandalone();
  UWorld* World=Instance->GetWorld();if(!TestNotNull(TEXT("Assembly fixture world"),World))return false;
  ON_SCOPE_EXIT {World->BeginTearingDown();World->EndPlay(EEndPlayReason::Quit);Instance->Shutdown();World->DestroyWorld(false);GEngine->DestroyWorldContext(World);};
  World->GetWorldSettings()->DefaultGameMode=AEGDemoGameMode::StaticClass();FURL URL;World->SetGameMode(URL);
  auto* GameMode=World->GetAuthGameMode<AEGDemoGameMode>();
  if(!TestNotNull(TEXT("Assembly fixture mode"),GameMode))return false;
  GameMode->RunAssemblyMode=Mode;GameMode->RunDefinition=Seed.Get();
  auto* Scene=World->SpawnActor<AEGBoardSceneSettings>();auto* Grid=World->SpawnActor<AEGDeploymentBoard>();
  auto* Cards=World->SpawnActor<AEGCardManager>();auto* Board=World->SpawnActor<AEGBoard>();
  if(!Scene||!Grid||!Cards||!Board)return false;
  Grid->Columns=7;Grid->Rows=7;Grid->PlayerRows=3;Grid->NeutralRows=1;
  Cards->Board=Grid;Scene->Manager=Cards;Scene->Board=Grid;Scene->CombatBoard=Board;
  World->InitializeActorsForPlay(URL);World->BeginPlay();
  const bool bExplicit=Mode==EEGRunAssemblyMode::BuildSevenStageFromSeed;
  if(!TestNotNull(TEXT("Startup selected a run"),GameMode->RunDefinition.Get())||
     !TestNotNull(TEXT("Startup created match"),GameMode->GetMatch()))return false;
  TestEqual(TEXT("Startup selected expected stage count"),GameMode->GetMatch()->GetStageCount(),bExplicit?7:2);
  TestEqual(TEXT("Startup run type follows mode"),GameMode->RunDefinition->bSevenStageRules,bExplicit);
  TestEqual(TEXT("Startup retains authored seed except in explicit build"),GameMode->RunDefinition.Get()==Seed.Get(),!bExplicit);
 }
 return true;
}
#endif
