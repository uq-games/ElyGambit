#include "Tests/EGCatalogFixture.h"
#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "UObject/StrongObjectPtr.h"
#include "Actor/EGBoard.h"
#include "Placement/EGDeploymentBoard.h"
#include "Game/EGPieceTestGameMode.h"
#include "Data/EGHeroDefinition.h"
#include "Character/EGChessUnit.h"
#include "Components/EGCombatComponent.h"
#include "Components/EGBattleContextComponent.h"
#include "Components/EGHeroSkillComponent.h"
#include "AbilitySystem/Abilities/EGUltimateAbility.h"
#include "AbilitySystem/EGAttributeSet.h"
#include "AbilitySystemComponent.h"

namespace
{
// A running round owns the units and drives the same post-physics board tick
// as a normal fight. Positions and stats are controlled by each test.
struct FPathfindingFixture
{
 TStrongObjectPtr<UGameInstance> Instance{NewObject<UGameInstance>(GEngine)};
 UWorld* World=nullptr;
 AEGPieceTestGameMode* Mode=nullptr;
 AEGDeploymentBoard* Grid=nullptr;
 UEGHeroDefinition* Definition=nullptr;

 bool Init()
 {
  Instance->InitializeStandalone();
  World=Instance->GetWorld();
  if(!World)return false;
  World->GetWorldSettings()->DefaultGameMode=AEGPieceTestGameMode::StaticClass();
  FURL URL;World->SetGameMode(URL);
  Grid=World->SpawnActor<AEGDeploymentBoard>();
  if(!Grid)return false;
  Grid->Columns=7;Grid->Rows=7;Grid->PlayerRows=3;Grid->NeutralRows=1;
  Grid->CellWidth=500.f;Grid->CellDepth=500.f;
  World->InitializeActorsForPlay(URL);World->BeginPlay();
  Mode=World->GetAuthGameMode<AEGPieceTestGameMode>();
  if(!Mode||!Mode->EnterCombat())return false;
  Mode->BattleRules->CompleteOpeningForTests();
  if(!Mode->BattleRules->IsCombatRunning()||!Mode->GetBoard())return false;
  Mode->GetBoard()->UseLayout(Grid);
  for(AEGChessUnit* Unit:Mode->BattleRules->Units())
  {
   if(!Unit)continue;
   Unit->GetCombat()->SetComponentTickEnabled(false);
   Unit->SetActorLocation(FVector(10000.f+Unit->GetUniqueID()*600.f,10000.f,88.f),false,nullptr,ETeleportType::TeleportPhysics);
  }
  Definition=NewObject<UEGHeroDefinition>(Instance.Get());
  EGFixture::Stats(Definition).bBoardMovement=true;
  EGFixture::Stats(Definition).MoveSpeed=350.f;
  EGFixture::Stats(Definition).AttackRange=150.f;
  EGFixture::Skill(Definition).UltimateAbility=UEGUltimateAbility::StaticClass();
  return true;
 }

 ~FPathfindingFixture()
 {
  if(!World)return;
  World->BeginTearingDown();World->EndPlay(EEndPlayReason::Quit);
  Instance->Shutdown();World->DestroyWorld(false);GEngine->DestroyWorldContext(World);
 }

 FVector At(FIntPoint Cell) const {return Grid->CellToWorld(Cell)+FVector(0,0,88);}

 AEGChessUnit* Spawn(FVector Point,EEGFaction Faction,bool bTick=true)
 {
  AEGChessUnit* Unit=Mode->SpawnBattleSummon(Definition,1,Point,Faction);
  if(!Unit)return nullptr;
  Unit->GetCombat()->SetComponentTickEnabled(bTick);
  auto* ASC=Unit->GetAbilitySystemComponent();
  ASC->SetNumericAttributeBase(UEGAttributeSet::GetMaxHealthAttribute(),100000.f);
  ASC->SetNumericAttributeBase(UEGAttributeSet::GetHealthAttribute(),100000.f);
  ASC->SetNumericAttributeBase(UEGAttributeSet::GetManaAttribute(),0.f);
  return Unit;
 }

 void Tick(float Delta=.05f) const {++GFrameCounter;World->Tick(LEVELTICK_All,Delta);}
};

bool Separated(const AEGChessUnit* A,const AEGChessUnit* B)
{
 return FVector::Dist2D(A->GetActorLocation(),B->GetActorLocation())>=
  UEGCombatComponent::BlockingRadius(A)+UEGCombatComponent::BlockingRadius(B)-.1f;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGBoardRouteBenchmark,
 "ElyGambit.Pathfinding.RouteBenchmark",EAutomationTestFlags::EditorContext|EAutomationTestFlags::PerfFilter)
bool FEGBoardRouteBenchmark::RunTest(const FString&)
{
 FPathfindingFixture E;
 if(!TestTrue(TEXT("Running combat fixture"),E.Init()))return false;
 auto* Mover=E.Spawn(E.At({0,3}),EEGFaction::Player,false);
 if(!TestNotNull(TEXT("Mover"),Mover))return false;
 auto* Combat=Mover->GetCombat();
 const FVector Start=Mover->GetActorLocation();
 const FVector End=E.At({6,3});
 auto Measure=[&](const TCHAR* Label,const TArray<FVector>& Goals,bool bExpected,int32 Iterations)
 {
  TArray<FVector> Route,Reference;
  FVector Goal=FVector::ZeroVector,Chosen=FVector::ZeroVector;
  auto Plan=[&](){return Combat->PlanBoardRoute(Goals,Route,Goal,nullptr,nullptr,true,Goals.Num());};
  const bool bFound=Plan();
  TestEqual(Label,bFound,bExpected);
  TestEqual(TEXT("Only reachable goals produce waypoints"),!Route.IsEmpty(),bFound);
  Reference=Route;
  FString Points;
  FVector Previous=Start;
  for(const FVector Point:Reference)
  {
   TestTrue(TEXT("Every segment clears current bodies"),Combat->IsBoardPathClear(Previous,Point));
   Points+=Point.ToString()+TEXT(" ");
   Previous=Point;
  }
  if(bFound)
  {
   Chosen=Goal;
   TestTrue(TEXT("Route terminates at a requested goal"),Goals.Contains(Chosen)&&Previous.Equals(Chosen));
  }
  bool bStable=true;
  TArray<double> Batches;
  for(int32 Batch=0;Batch<7;++Batch)
  {
   const double Begin=FPlatformTime::Seconds();
   for(int32 I=0;I<Iterations;++I)
   {
    const bool bResult=Plan();
    bStable&=bResult==bFound&&Route==Reference&&(!bFound||Chosen==Goal);
   }
   Batches.Add((FPlatformTime::Seconds()-Begin)*1.e6/Iterations);
  }
  TestTrue(TEXT("Repeated searches match the first result"),bStable);
  Batches.Sort();
  AddInfo(FString::Printf(TEXT("RouteBench %s median_us=%.3f min_us=%.3f max_us=%.3f samples=%d path=%s"),
   Label,Batches[3],Batches[0],Batches.Last(),7*Iterations,*Points));
 };
 Measure(TEXT("Direct"),{End},true,500);
 for(int32 Y=1;Y<=5;++Y)
  if(!TestNotNull(TEXT("Obstacle"),E.Spawn(E.At({3,Y}),EEGFaction::Enemy,false)))return false;
 Measure(TEXT("Detour"),{End},true,16);
 Measure(TEXT("Alternative"),{End,E.At({2,6})},true,16);
 Measure(TEXT("Occupied"),{E.At({3,3})},false,16);
 for(int32 Y:{0,6})
  if(!TestNotNull(TEXT("Close gap"),E.Spawn(E.At({3,Y}),EEGFaction::Enemy,false)))return false;
 Measure(TEXT("Unreachable"),{End},false,16);
 // A moving unit can be ignored, but not its promised landing. Releasing
 // the reservation must immediately change the next search in this frame.
 auto* Jumper=E.Spawn(E.At({6,0}),EEGFaction::Player,false);
 if(!TestNotNull(TEXT("Jumping ally"),Jumper))return false;
 if(!TestTrue(TEXT("Landing belongs to the active round"),
  Jumper->GetHeroSkill()->Configure(E.Mode->BattleRules,1,false)))return false;
 Jumper->GetHeroSkill()->bInFlight=true;
 Jumper->RefreshBoardCollision();
 FVector Landing,Selected;
 if(!TestTrue(TEXT("Reserve destination"),Jumper->GetCombat()->ReserveBoardLanding(E.At({1,3}),Landing)))return false;
 const TArray<AEGChessUnit*> Movers{Jumper};
 TArray<FVector> Path;
 auto PlanLanding=[&](){return Combat->PlanBoardRoute({Landing},Path,Selected,nullptr,nullptr,true,1,&Movers);};
 TestFalse(TEXT("Ignored mover retains landing protection"),PlanLanding());
 Jumper->GetCombat()->ReleaseBoardLanding(E.Mode->BattleRules->GetRoundId());
 TestTrue(TEXT("Released landing is immediately reachable"),PlanLanding()&&Selected.Equals(Landing));
 Jumper->Destroy();
 return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGORCAHeadOnPass,
 "ElyGambit.Pathfinding.ORCAHeadOnPass",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FEGORCAHeadOnPass::RunTest(const FString&)
{
 FPathfindingFixture E;if(!TestTrue(TEXT("Running combat fixture"),E.Init()))return false;
 auto* A=E.Spawn(E.At({1,3}),EEGFaction::Player,false);
 auto* B=E.Spawn(E.At({5,3}),EEGFaction::Player,false);
 auto* GoalA=E.Spawn(E.At({6,3}),EEGFaction::Enemy,false);
 auto* GoalB=E.Spawn(E.At({0,3}),EEGFaction::Enemy,false);
 if(!TestTrue(TEXT("Head-on participants spawned"),A&&B&&GoalA&&GoalB))return false;
 bool bSafe=true;
 for(int32 Frame=0;Frame<600&&(!A->GetCombat()->IsInAttackReach(GoalA)||!B->GetCombat()->IsInAttackReach(GoalB));++Frame)
 {
  E.Mode->GetBoard()->RequestCombatMove(A,GoalA);
  E.Mode->GetBoard()->RequestCombatMove(B,GoalB);
  E.Tick();
  bSafe&=Separated(A,B)&&Separated(A,GoalA)&&Separated(A,GoalB)&&Separated(B,GoalA)&&Separated(B,GoalB);
 }
 TestTrue(TEXT("Head-on movers remain separated throughout"),bSafe);
 TestTrue(TEXT("First mover reaches the target beyond the other mover"),A->GetCombat()->IsInAttackReach(GoalA));
 TestTrue(TEXT("Second mover reaches the target beyond the other mover"),B->GetCombat()->IsInAttackReach(GoalB));
 return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGORCADiagonalAndDetour,
 "ElyGambit.Pathfinding.DiagonalDirectAndObstacleDetour",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FEGORCADiagonalAndDetour::RunTest(const FString&)
{
 FPathfindingFixture E;if(!TestTrue(TEXT("Running combat fixture"),E.Init()))return false;
 auto* Mover=E.Spawn(E.At({1,1}),EEGFaction::Player);
 auto* Enemy=E.Spawn(E.At({5,5}),EEGFaction::Enemy,false);
 if(!TestTrue(TEXT("Diagonal participants spawned"),Mover&&Enemy))return false;
 const FVector Start=Mover->GetActorLocation();
 const double Minimum=FVector::Dist2D(Start,Enemy->GetActorLocation())-Mover->GetCombat()->GetEffectiveAttackRange(Enemy);
 double Travel=0.;
 for(int32 Frame=0;Frame<400&&!Mover->GetCombat()->IsInAttackReach(Enemy);++Frame)
 {const FVector Before=Mover->GetActorLocation();E.Tick();Travel+=FVector::Dist2D(Before,Mover->GetActorLocation());}
 TestTrue(TEXT("Diagonal chase enters attack range"),Mover->GetCombat()->IsInAttackReach(Enemy));
 TestTrue(TEXT("Open diagonal uses a nearly straight path"),FMath::Abs(Travel-Minimum)<5.);
 Mover->SetActorLocation(Start,false,nullptr,ETeleportType::TeleportPhysics);
 Mover->GetCombat()->ResetCombat();
 auto* Obstacle=E.Spawn(E.At({3,3}),EEGFaction::Player,false);
 if(!TestNotNull(TEXT("Stationary obstacle"),Obstacle))return false;
 bool bSafe=true;Travel=0.;
 for(int32 Frame=0;Frame<600&&!Mover->GetCombat()->IsInAttackReach(Enemy);++Frame)
 {const FVector Before=Mover->GetActorLocation();E.Tick();Travel+=FVector::Dist2D(Before,Mover->GetActorLocation());bSafe&=Separated(Mover,Obstacle);}
 TestTrue(TEXT("Stationary obstacle is never overlapped"),bSafe);
 TestTrue(TEXT("Mover reaches attack range around the obstacle"),Mover->GetCombat()->IsInAttackReach(Enemy));
 TestTrue(TEXT("Blocked route travels farther than direct approach"),Travel>Minimum+10.);
 return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGORCAIndividualInvalidation,
 "ElyGambit.Pathfinding.IndividualInvalidationNoGlobalFreeze",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FEGORCAIndividualInvalidation::RunTest(const FString&)
{
 FPathfindingFixture E;if(!TestTrue(TEXT("Running combat fixture"),E.Init()))return false;
 auto* A=E.Spawn(E.At({1,1}),EEGFaction::Player);
 auto* B=E.Spawn(E.At({5,1}),EEGFaction::Player);
 auto* TargetA=E.Spawn(E.At({1,6}),EEGFaction::Enemy,false);
 auto* TargetB=E.Spawn(E.At({5,6}),EEGFaction::Enemy,false);
 if(!TestTrue(TEXT("Independent pursuers spawned"),A&&B&&TargetA&&TargetB))return false;
 for(int32 Frame=0;Frame<10;++Frame)E.Tick();
 TestTrue(TEXT("Second pursuer has an active board move"),E.Mode->GetBoard()->HasCombatMove(B));
 const FGuid Stun=FGuid::NewGuid();A->GetCombat()->AddExternalActionBlock(Stun);
 const FVector Before=B->GetActorLocation();
 E.Tick();
 const float Travel=FVector::Dist2D(Before,B->GetActorLocation());
 TestTrue(TEXT("Blocking one pursuer does not freeze the other"),Travel>=B->GetAttributes()->GetMoveSpeed()*.05f*.9f);
 TestFalse(TEXT("Blocked unit cannot act"),A->GetCombat()->CanAct());
 A->GetCombat()->RemoveExternalActionBlock(Stun);
 const FVector Outside=E.At({0,1})-FVector(350.,0.,0.);
 A->SetActorLocation(Outside,false,nullptr,ETeleportType::TeleportPhysics);
 E.Tick();
 const double FirstRecoveryStep=FVector::Dist2D(A->GetActorLocation(),Outside);
 TestTrue(TEXT("External displacement can recover toward the board without teleporting"),
  A->GetActorLocation().X>Outside.X&&FirstRecoveryStep<=A->GetAttributes()->GetMoveSpeed()*.05f+.1f);
 for(int32 Frame=0;Frame<25;++Frame)E.Tick();
 FIntPoint RecoveredCell;
 TestTrue(TEXT("Displaced unit returns to the board"),E.Grid->TryWorldToCell(A->GetActorLocation(),RecoveredCell)&&
  A->GetCombat()->IsBoardLocationFree(A->GetActorLocation()));

 FVector Goal;
 TestTrue(TEXT("Pursuer has an approach reserved before expiration"),A->GetCombat()->GetChaseGoalForTests(Goal));
 A->GetCombat()->SetComponentTickEnabled(false);
 for(int32 Frame=0;Frame<3;++Frame)E.Tick();
 TestFalse(TEXT("An unrefreshed movement request expires"),E.Mode->GetBoard()->HasCombatMove(A));
 TestFalse(TEXT("Expiration releases the approach reservation"),A->GetCombat()->GetChaseGoalForTests(Goal));
 return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGORCAImmediateAction,
 "ElyGambit.Pathfinding.ImmediateAttackAndUltimateResponsiveness",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FEGORCAImmediateAction::RunTest(const FString&)
{
 FPathfindingFixture E;if(!TestTrue(TEXT("Running combat fixture"),E.Init()))return false;
 auto* Mover=E.Spawn(E.At({1,1}),EEGFaction::Player);
 auto* Enemy=E.Spawn(E.At({5,1}),EEGFaction::Enemy,false);
 if(!TestTrue(TEXT("Action participants spawned"),Mover&&Enemy))return false;
 for(int32 Frame=0;Frame<10;++Frame)E.Tick();
 if(!TestTrue(TEXT("Mover is chasing"),E.Mode->GetBoard()->HasCombatMove(Mover)))return false;
 Mover->GetAbilitySystemComponent()->SetNumericAttributeBase(UEGAttributeSet::GetManaAttribute(),Mover->GetAttributes()->GetMaxMana());
 E.Tick();
 TestTrue(TEXT("Full mana triggers ultimate on the next decision frame"),Mover->GetAttributes()->GetMana()<Mover->GetAttributes()->GetMaxMana());
 Mover->GetAbilitySystemComponent()->SetNumericAttributeBase(UEGAttributeSet::GetManaAttribute(),0.f);
 Mover->GetCombat()->ResetCombat();
 const FVector Direction=(Enemy->GetActorLocation()-Mover->GetActorLocation()).GetSafeNormal2D();
 Mover->SetActorLocation(Enemy->GetActorLocation()-Direction*(Mover->GetCombat()->GetEffectiveAttackRange(Enemy)+2.f),false,nullptr,ETeleportType::TeleportPhysics);
 const float BeforeHealth=Enemy->GetAttributes()->GetHealth();
 bool bAttackedOnEntry=false;
 for(int32 Frame=0;Frame<5&&!bAttackedOnEntry;++Frame)
 {
  const bool bWasInRange=Mover->GetCombat()->IsInAttackReach(Enemy);
  E.Tick();
  if(!bWasInRange&&Mover->GetCombat()->IsInAttackReach(Enemy))
   bAttackedOnEntry=Enemy->GetAttributes()->GetHealth()<BeforeHealth;
 }
 TestTrue(TEXT("First frame entering range triggers a basic attack"),bAttackedOnEntry);
 TestFalse(TEXT("Arrival releases board movement"),E.Mode->GetBoard()->HasCombatMove(Mover));
 return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGORCAStallRetarget,
 "ElyGambit.Pathfinding.StallRetargetInFormalCombat",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FEGORCAStallRetarget::RunTest(const FString&)
{
 FPathfindingFixture E;if(!TestTrue(TEXT("Running combat fixture"),E.Init()))return false;
 auto* Mover=E.Spawn(E.At({0,2}),EEGFaction::Player);
 auto* Blocked=E.Spawn(E.At({3,3}),EEGFaction::Enemy,false);
 auto* Alternative=E.Spawn(E.At({0,6}),EEGFaction::Enemy,false);
 if(!TestTrue(TEXT("Retarget participants spawned"),Mover&&Blocked&&Alternative))return false;
 const FVector Center=Blocked->GetActorLocation();
 for(int32 Index=0;Index<6;++Index)
 {
  const double Angle=Index*UE_DOUBLE_PI/3.;
  if(!E.Spawn(Center+FVector(500.*FMath::Cos(Angle),500.*FMath::Sin(Angle),0),EEGFaction::Player,false))return false;
 }
 bool bSelectedBlocked=false,bSwitched=false;
 FVector StallAnchor=Mover->GetActorLocation();
 float StallSeconds=0.f,SecondsBeforeSwitch=0.f;
 for(int32 Frame=0;Frame<400&&!bSwitched;++Frame)
 {
  E.Tick();
  bSelectedBlocked|=Mover->GetCombat()->GetTarget()==Blocked;
  bSwitched=bSelectedBlocked&&Mover->GetCombat()->GetTarget()==Alternative;
  if(FVector::Dist2D(StallAnchor,Mover->GetActorLocation())>70.f)
  {StallAnchor=Mover->GetActorLocation();StallSeconds=0.f;}
  else if(bSelectedBlocked)StallSeconds+=.05f;
  if(bSwitched)SecondsBeforeSwitch=StallSeconds;
 }
 TestTrue(TEXT("Initially pursues the nearer surrounded enemy"),bSelectedBlocked);
 TestTrue(TEXT("Stalled pursuit switches to the reachable enemy"),bSwitched);
 TestTrue(TEXT("Switch follows sustained lack of progress"),SecondsBeforeSwitch>=1.8f);
 if(bSwitched)
 {
  for(int32 Frame=0;Frame<300&&!Mover->GetCombat()->IsInAttackReach(Alternative);++Frame)E.Tick();
  TestTrue(TEXT("Retargeted pursuer reaches the alternative enemy"),Mover->GetCombat()->IsInAttackReach(Alternative));
 }
 return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGORCADenseCrowding,
 "ElyGambit.Pathfinding.DenseMeleeCrowdingZeroOverlap",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FEGORCADenseCrowding::RunTest(const FString&)
{
 FPathfindingFixture E;if(!TestTrue(TEXT("Running combat fixture"),E.Init()))return false;
 TArray<AEGChessUnit*> Units;
 for(int32 Index=0;Index<4;++Index)
 {
  Units.Add(E.Spawn(E.At({Index*2,0}),EEGFaction::Player));
  Units.Add(E.Spawn(E.At({Index*2,6}),EEGFaction::Enemy));
 }
 for(auto* Unit:Units)if(!TestNotNull(TEXT("Crowding participant"),Unit))return false;
 bool bSafe=true;double TotalTravel=0.;int32 StallFrames=0,MaxStallFrames=0;
 for(int32 Frame=0;Frame<300;++Frame)
 {
  TArray<FVector> Before;for(auto* Unit:Units)Before.Add(Unit->GetActorLocation());
  E.Tick();
  double FrameTravel=0.;int32 InReachThisFrame=0;
  for(int32 I=0;I<Units.Num();++I)
  {
   FrameTravel+=FVector::Dist2D(Before[I],Units[I]->GetActorLocation());
   for(auto* Other:Units)if(Units[I]->GetCombat()->IsInAttackReach(Other)){++InReachThisFrame;break;}
   for(int32 J=0;J<I;++J)bSafe&=Separated(Units[I],Units[J]);
  }
  TotalTravel+=FrameTravel;
  StallFrames=FrameTravel<1.&&InReachThisFrame<6?StallFrames+1:0;
  MaxStallFrames=FMath::Max(MaxStallFrames,StallFrames);
 }
 TestTrue(TEXT("All eight units remain separated every frame"),bSafe);
 TestTrue(TEXT("Crowded battle makes aggregate movement progress"),TotalTravel>1000.);
 TestTrue(TEXT("Crowded pursuit does not freeze globally for two seconds"),MaxStallFrames<40);
 int32 InReach=0;
 for(auto* Unit:Units)for(auto* Other:Units)if(Unit->GetCombat()->IsInAttackReach(Other)){++InReach;break;}
 TestTrue(TEXT("Most units can close to an enemy"),InReach>=6);
 return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGPursuitShortObstacleDetour,
 "ElyGambit.Pathfinding.ShortObstacleDetour",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FEGPursuitShortObstacleDetour::RunTest(const FString&)
{
 FPathfindingFixture E;
 if(!TestTrue(TEXT("Running combat fixture"),E.Init()))return false;

 // Reproduce the recorded chase once the front enemy had stopped beside Hua.
 // Both obstacles retain the live board's 200 cm blocking radius.
 const FVector Start(40.,267.,88.);
 auto* Mover=E.Spawn(Start,EEGFaction::Enemy);
 auto* Blocker=E.Spawn(FVector(-645.,93.,88.),EEGFaction::Enemy,false);
 auto* Target=E.Spawn(FVector(-1051.,46.,88.),EEGFaction::Player,false);
 if(!TestTrue(TEXT("Recorded pursuit geometry spawned"),Mover&&Blocker&&Target))return false;

 auto* Combat=Mover->GetCombat();
 const float Required=UEGCombatComponent::BlockingRadius(Mover)+UEGCombatComponent::BlockingRadius(Blocker);
 const FVector DirectApproach=Target->GetActorLocation()+
  (Start-Target->GetActorLocation()).GetSafeNormal2D()*(Combat->GetEffectiveAttackRange(Target)-1.f);
 TestTrue(TEXT("The obstacle initially occupies the direct pursuit segment"),
  !Combat->IsBoardPathClear(Start,DirectApproach));
 TestTrue(TEXT("The obstacle and target start without overlap"),Separated(Blocker,Target));

 double Travel=0.;
 bool bSeparated=true;
 for(int32 Frame=0;Frame<180&&!Combat->IsInAttackReach(Target);++Frame)
 {
  const FVector Before=Mover->GetActorLocation();
  E.Tick();
  Travel+=FVector::Dist2D(Before,Mover->GetActorLocation());
  bSeparated&=Separated(Mover,Blocker)&&Separated(Mover,Target);
 }
 TestTrue(TEXT("The pursuer remains outside both capsules on every frame"),bSeparated);
 TestTrue(TEXT("The pursuer reaches the single enemy around the obstacle"),Combat->IsInAttackReach(Target));
 // Tangent-and-arc geometry for the two 400 cm circles gives a shortest path
 // of approximately 972 cm from this start to the 411 cm attack ring.
 // The observed pre-fix recording travelled approximately 1187 cm.
 TestTrue(TEXT("The detour stays near the shortest safe route"),Travel<=1100.);
 AddInfo(FString::Printf(TEXT("Recorded-geometry detour: %.1f cm, analytic lower bound about 972 cm, required separation %.1f cm."),
  Travel,Required));
 return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGPursuitAccessibleAlternative,
 "ElyGambit.Pathfinding.AccessibleAlternativeAndTaunt",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FEGPursuitAccessibleAlternative::RunTest(const FString&)
{
 FPathfindingFixture E;
 if(!TestTrue(TEXT("Running combat fixture"),E.Init()))return false;
 auto* Mover=E.Spawn(FVector(-1300.,-400.,88.),EEGFaction::Player);
 auto* Near=E.Spawn(FVector(200.,-400.,88.),EEGFaction::Enemy,false);
 auto* Alternative=E.Spawn(FVector(-1300.,1250.,88.),EEGFaction::Enemy,false);
 TArray<AEGChessUnit*> Obstacles;
 for(const double Y:{-900.,-400.,100.})
  Obstacles.Add(E.Spawn(FVector(-300.,Y,88.),EEGFaction::Player,false));
 if(!TestTrue(TEXT("Pursuer, both enemies and three obstacles spawned"),
  Mover&&Near&&Alternative&&Obstacles.Num()==3&&Obstacles[0]&&Obstacles[1]&&Obstacles[2]))return false;
 if(!TestTrue(TEXT("Pursuer is bound to the battle that owns taunt"),
  Mover->GetHeroSkill()->Configure(E.Mode->BattleRules,1,false)))return false;

 auto* Combat=Mover->GetCombat();
 Mover->GetAbilitySystemComponent()->SetNumericAttributeBase(UEGAttributeSet::GetAttackSpeedAttribute(),0.f);
 TestTrue(TEXT("The screened enemy is nearer by centre distance"),
  FVector::Dist2D(Mover->GetActorLocation(),Near->GetActorLocation())<
  FVector::Dist2D(Mover->GetActorLocation(),Alternative->GetActorLocation()));
 const FVector NearApproach=Near->GetActorLocation()+
  (Mover->GetActorLocation()-Near->GetActorLocation()).GetSafeNormal2D()*(Combat->GetEffectiveAttackRange(Near)-1.f);
 TestFalse(TEXT("The closer enemy's direct approach is obstructed"),
  Combat->IsBoardPathClear(Mover->GetActorLocation(),NearApproach));
 const FVector AlternativeApproach=Alternative->GetActorLocation()+
  (Mover->GetActorLocation()-Alternative->GetActorLocation()).GetSafeNormal2D()*(Combat->GetEffectiveAttackRange(Alternative)-1.f);
 TestTrue(TEXT("The farther enemy has a clear direct approach"),
  Combat->IsBoardPathClear(Mover->GetActorLocation(),AlternativeApproach));
 // The closer enemy remains reachable by going around the three-body barrier.
 const FVector NearSide=Near->GetActorLocation()+FVector(0.,Combat->GetEffectiveAttackRange(Near)-1.f,0.);
 TArray<FVector> NearRoute;
 FVector NearChosen;
 if(!TestTrue(TEXT("The screened enemy has a reachable attack position"),
  Combat->PlanBoardRoute({NearSide},NearRoute,NearChosen)))return false;
 double NearDistance=0.;
 FVector RoutePoint=Mover->GetActorLocation();
 for(const FVector& Waypoint:NearRoute)
 {
  NearDistance+=FVector::Dist2D(RoutePoint,Waypoint);
  RoutePoint=Waypoint;
 }
 const double AlternativeDistance=FVector::Dist2D(Mover->GetActorLocation(),AlternativeApproach);
 TestTrue(TEXT("The screened route is materially longer than the clear route"),NearDistance>AlternativeDistance*1.2);
 AddInfo(FString::Printf(TEXT("Screened reachable approach %.1f cm; clear alternative %.1f cm."),
  NearDistance,AlternativeDistance));

 // Follow the normal component decision and board tick. The clear option must
 // be selected before the existing two-second no-progress fallback.
 bool bSelectedAlternative=false;
 for(int32 Frame=0;Frame<38&&!bSelectedAlternative;++Frame)
 {
  E.Tick();
  bSelectedAlternative=Combat->GetTarget()==Alternative;
 }
 TestTrue(TEXT("A shorter reachable attack approach is selected before the stall timeout"),bSelectedAlternative);
 if(!bSelectedAlternative)return false;

 // Small movements must not make comparable target costs oscillate every frame.
 int32 TargetChanges=0;
 auto* Previous=Combat->GetTarget();
 const FVector AlternativePosition=Alternative->GetActorLocation();
 for(int32 Frame=0;Frame<20;++Frame)
 {
  const float Offset=Frame%2==0?15.f:-15.f;
  Alternative->SetActorLocation(AlternativePosition+FVector(Offset,0.,0.),false,nullptr,ETeleportType::TeleportPhysics);
  E.Tick();
  if(Combat->GetTarget()!=Previous){++TargetChanges;Previous=Combat->GetTarget();}
 }
 TestEqual(TEXT("Small target movement does not cause rapid retargeting"),TargetChanges,0);
 TestEqual(TEXT("The clear target remains selected while pursuing"),Combat->GetTarget(),Alternative);

 Mover->GetHeroSkill()->SetTaunt(Near,2.f);
 E.Tick();
 TestTrue(TEXT("Taunt applied"),Mover->GetHeroSkill()->IsTauntActive());
 TestEqual(TEXT("Active taunt overrides a cheaper pursuit"),Combat->GetTarget(),Near);
 bool bSeparated=true;
 for(auto* Obstacle:Obstacles)bSeparated&=Separated(Mover,Obstacle);
 TestTrue(TEXT("Retargeting leaves the pursuer outside the stationary bodies"),bSeparated);
 return true;
}
#endif
