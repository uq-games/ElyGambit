#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "AbilitySystem/EGCombatCalculation.h"
#include "AbilitySystem/EGCombatExecution.h"
#include "AbilitySystem/EGAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Character/EGChessUnit.h"
#include "Components/EGCombatComponent.h"
#include "Data/EGHeroDefinition.h"
#include "Data/EGStigmataBalance.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/WorldSettings.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGCombatCalculationBoundaries,
 "ElyGambit.Combat.Calculation.DefenseAndOrderedAttribution",
 EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FEGCombatCalculationBoundaries::RunTest(const FString&)
{
 const float Factor=EGCombatCalculation::DefenseFactor(100.f,100.f,1.f);
 TestTrue(TEXT("proportional armor halves equal damage"),FMath::IsNearlyEqual(Factor,.5f));
 TestTrue(TEXT("partial defense scale is applied before division"),FMath::IsNearlyEqual(EGCombatCalculation::DefenseFactor(100.f,100.f,.5f),2.f/3.f));
 TestEqual(TEXT("negative armor does not amplify damage"),EGCombatCalculation::DefenseFactor(100.f,-50.f,1.f),1.f);
 TestEqual(TEXT("minimum is applied after defense"),EGCombatCalculation::AfterDefense(20.f,15.f,Factor,false),15.f);
 TestEqual(TEXT("bypassed defense retains the raw amount"),EGCombatCalculation::AfterDefense(20.f,15.f,Factor,true),20.f);

 TArray<TPair<FName,float>> Bonuses;
 Bonuses.Emplace(TEXT("First"),50.f);Bonuses.Emplace(TEXT("Second"),50.f);
 const auto Parts=EGCombatCalculation::AttributeBonuses(100.f,Bonuses,200.f,0.f,.5f,1.f,75.f,75.f);
 if(TestEqual(TEXT("both ordered contributions are returned"),Parts.Num(),2))
 {
  TestEqual(TEXT("first modifier receives its uncapped contribution"),Parts[0].Value,25.f);
  TestEqual(TEXT("second modifier receives zero after health cap"),Parts[1].Value,0.f);
 }
 TestTrue(TEXT("unexplained actual loss suppresses attribution"),
  EGCombatCalculation::AttributeBonuses(100.f,Bonuses,200.f,0.f,.5f,1.f,75.f,60.f).IsEmpty());
 TestTrue(TEXT("unexplained raw modifiers suppress attribution"),
  EGCombatCalculation::AttributeBonuses(100.f,Bonuses,210.f,0.f,.5f,1.f,75.f,75.f).IsEmpty());
 return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGCombatRequestSettlement,
 "ElyGambit.Combat.Request.TypedSettlement",
 EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FEGCombatRequestSettlement::RunTest(const FString&)
{
 TStrongObjectPtr<UGameInstance> GI(NewObject<UGameInstance>(GEngine));
 GI->InitializeStandalone();UWorld* World=GI->GetWorld();
 ON_SCOPE_EXIT{World->BeginTearingDown();World->EndPlay(EEndPlayReason::Quit);GI->Shutdown();World->DestroyWorld(false);GEngine->DestroyWorldContext(World);};
 World->GetWorldSettings()->DefaultGameMode=AGameModeBase::StaticClass();
 FURL URL;World->SetGameMode(URL);World->InitializeActorsForPlay(URL);World->BeginPlay();
 auto* Definition=NewObject<UEGHeroDefinition>(GI.Get());
 Definition->BaseStats.MaxHealth=1000.f;Definition->BaseStats.MaxMana=100.f;
 const auto Spawn=[&](EEGFaction Faction,FVector Location)
 {
  FActorSpawnParameters Params;Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
  auto* Unit=World->SpawnActor<AEGChessUnit>(AEGChessUnit::StaticClass(),Location,FRotator::ZeroRotator,Params);
  if(!Unit||!Unit->InitializeUnit(Definition,FGuid::NewGuid(),Faction,1))return static_cast<AEGChessUnit*>(nullptr);
  Unit->GetCombat()->SetComponentTickEnabled(false);Unit->BeginCombat_Implementation();return Unit;
 };
 auto* Source=Spawn(EEGFaction::Player,FVector(0,0,88));
 auto* Target=Spawn(EEGFaction::Enemy,FVector(400,0,88));
 if(!TestNotNull(TEXT("source"),Source)||!TestNotNull(TEXT("target"),Target))return false;
 auto* SourceASC=Source->GetAbilitySystemComponent();auto* TargetASC=Target->GetAbilitySystemComponent();
 SourceASC->SetNumericAttributeBase(UEGAttributeSet::GetDamageMultiplierAttribute(),2.f);
 SourceASC->SetNumericAttributeBase(UEGAttributeSet::GetHealingMultiplierAttribute(),1.5f);
 TargetASC->SetNumericAttributeBase(UEGAttributeSet::GetDefenseAttribute(),100.f);
 FEGCombatRequest Request;Request.Source=Source;Request.Target=Target;Request.Amount=100.f;Request.ActionId=FGuid::NewGuid();
 TestTrue(TEXT("normal request settles"),FEGCombatExecution::Apply(Request));
 const float Constant=FMath::Max(.01f,UEGStigmataBalanceSettings::Get().DefenseConstant);
 TestTrue(TEXT("normal damage uses outgoing multiplier then defense"),FMath::IsNearlyEqual(Target->GetAttributes()->GetHealth(),1000.f-200.f*Constant/(Constant+100.f),.01f));
 TestEqual(TEXT("receipt retains action identity"),Target->LastCombatResolution.ActionId,Request.ActionId);
 const float BeforeLinked=Target->GetAttributes()->GetHealth();Request.Kind=EEGCombatRequestKind::LinkedDamage;
 TestTrue(TEXT("linked request settles"),FEGCombatExecution::Apply(Request));
 TestTrue(TEXT("linked damage bypasses outgoing multiplier and defense"),FMath::IsNearlyEqual(BeforeLinked-Target->GetAttributes()->GetHealth(),100.f,.01f));
 TestTrue(TEXT("linked receipt is marked"),Target->LastCombatResolution.bLinkedDamage);
 Request.Kind=EEGCombatRequestKind::PeriodicStigmataDamage;Request.StigmataId=TEXT("RefactorTest");
 TestTrue(TEXT("periodic stigmata request settles"),FEGCombatExecution::Apply(Request));
 TestTrue(TEXT("periodic receipt retains both flags"),Target->LastCombatResolution.bStigmataDamage&&Target->LastCombatResolution.bPeriodicDamage);
 const float BeforeHeal=Target->GetAttributes()->GetHealth();Request.Kind=EEGCombatRequestKind::Healing;Request.Amount=40.f;
 TestTrue(TEXT("healing request settles"),FEGCombatExecution::Apply(Request));
 TestTrue(TEXT("healing uses source multiplier and bypasses armor"),FMath::IsNearlyEqual(Target->GetAttributes()->GetHealth()-BeforeHeal,60.f,.01f));
 Request.Kind=EEGCombatRequestKind::EnvironmentDamage;Request.Amount=100.f;
 TestFalse(TEXT("environmental damage rejects an attributed source"),FEGCombatExecution::Apply(Request));
 Request.Source=nullptr;const float BeforeEnvironment=Target->GetAttributes()->GetHealth();
 TestTrue(TEXT("environmental request settles"),FEGCombatExecution::Apply(Request));
 TestTrue(TEXT("environmental damage keeps defense but has no outgoing multiplier"),FMath::IsNearlyEqual(BeforeEnvironment-Target->GetAttributes()->GetHealth(),100.f*Constant/(Constant+100.f),.01f));
 TestTrue(TEXT("environmental receipt is marked"),Target->LastCombatResolution.bEnvironmentDamage);
 Request.Source=Source;
 Request.Kind=EEGCombatRequestKind::Execution;Request.ActionId.Invalidate();
 TestFalse(TEXT("execution without action identity is rejected"),FEGCombatExecution::Apply(Request));
 Request.ActionId=FGuid::NewGuid();
 TestTrue(TEXT("execution request settles"),FEGCombatExecution::Apply(Request));
 TestFalse(TEXT("execution kills despite armor"),IEGCombatant::Execute_IsAlive(Target));
 return true;
}
#endif
