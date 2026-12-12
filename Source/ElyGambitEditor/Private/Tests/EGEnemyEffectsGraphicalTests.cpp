#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "AudioDeviceManager.h"
#include "AudioMixerBlueprintLibrary.h"
#include "UnrealClient.h"
#include "AssetCompilingManager.h"
#include "EGPIECueCapture.h"
#include "ShaderCompiler.h"
#include "Editor.h"
#include "Editor/UnrealEdEngine.h"
#include "UnrealEdGlobals.h"
#include "PlayInEditorDataTypes.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/SWindow.h"
#include "Engine/World.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/EGAttributeSet.h"
#include "AbilitySystem/EGCombatExecution.h"
#include "Actor/EGBoard.h"
#include "Actor/EGCorruptionMine.h"
#include "Actor/EGCorruptionSeed.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Character/EGChessUnit.h"
#include "Components/EGBattleContextComponent.h"
#include "Components/EGHitFeedbackComponent.h"
#include "Components/EGCombatComponent.h"
#include "Components/EGCorruptionCombatComponent.h"
#include "Components/EGHeroSkillComponent.h"
#include "Data/EGCardDefinition.h"
#include "Data/EGHeroDefinition.h"
#include "Data/EGEnvironmentTrapDefinition.h"
#include "Data/EGMonsterAttackDefinition.h"
#include "Data/EGRunDefinition.h"
#include "Game/EGCardManager.h"
#include "Game/EGDemoGameMode.h"
#include "Game/EGMatchManager.h"
#include "Interaction/EGCombatant.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Presentation/EGMonsterSkillVisual.h"
#include "Presentation/EGOpeningPresentation.h"
#include "Presentation/EGPresentationBurst.h"
#include "Presentation/EGSourceSummonDefinition.h"
#include "Presentation/EGTeleportVisual.h"
#include "Placement/EGPlacementVisuals.h"
#include "Presentation/EGCorruptionBossVisual.h"
#include "Presentation/EGCorruptionManifestation.h"
#include "Presentation/EGCorruptionPhantomVisual.h"
#include "Skills/EGCorruptionBossBehavior.h"

namespace
{
class FEnemyEffectsStartPIE final : public IAutomationLatentCommand
{
public:
 bool Update() override
 {
  auto* Settings=DuplicateObject<ULevelEditorPlaySettings>(GetDefault<ULevelEditorPlaySettings>(),GetTransientPackage());
  Settings->NewWindowWidth=1280;Settings->NewWindowHeight=720;
  FRequestPlaySessionParams Params;Params.EditorPlaySettings=Settings;
  TSharedRef<SWindow> Window=SNew(SWindow).ScreenPosition(FVector2D(0,0)).ClientSize(FVector2D(1280,720))
   .AutoCenter(EAutoCenter::None).CreateTitleBar(false).UseOSWindowBorder(false)
   .SizingRule(ESizingRule::FixedSize).SaneWindowPlacement(false).AdjustInitialSizeAndPositionForDPIScale(false);
  FSlateApplication::Get().AddWindow(Window);Params.CustomPIEWindow=Window;
  if(!GUnrealEd->CheckForPlayerStart())FAutomationEditorCommonUtils::SetPlaySessionStartToActiveViewport(Params);
  GUnrealEd->RequestPlaySession(Params);return true;
 }
};

template<typename T> int32 CountEffects(UWorld* World)
{
 int32 Count=0;for(TActorIterator<T> It(World);It;++It)if(IsValid(*It))++Count;return Count;
}

const UStaticMeshComponent* FindBossWarning(UWorld* World,FName SourceMaterial)
{
 if(World)
  for(TActorIterator<AEGCorruptionBossVisual> It(World);It;++It)
  {
   const auto* Ring=FindObject<UStaticMeshComponent>(*It,TEXT("CorruptionRing"));
   const auto* MID=Ring?Cast<UMaterialInstanceDynamic>(Ring->GetMaterial(0)):nullptr;
   if(Ring&&Ring->IsVisible()&&MID&&MID->Parent&&MID->Parent->GetFName()==SourceMaterial)return Ring;
  }
 return nullptr;
}

const UNiagaraComponent* FindPhantomCue(UWorld* World, FName SystemName)
{
 for(TActorIterator<AEGCorruptionPhantomVisual> It(World);It;++It)
 {
  TInlineComponentArray<UNiagaraComponent*> Cues(*It);
  for(const auto* Cue:Cues)
   if(Cue->GetAsset()&&Cue->GetAsset()->GetFName()==SystemName) return Cue;
 }
 return nullptr;
}

using EGPIECueCapture::SaveCueViewport;

class FPersonalShieldImpactCapture final : public IAutomationLatentCommand
{
 FAutomationTestBase* Test;
 TWeakObjectPtr<AEGChessUnit> Attacker,Target;
 FString Directory;
 double Deadline=FPlatformTime::Seconds()+110.;
 double HitAt=0.;
 int32 Case=0;
 bool bEntered=false,bSampled=false;

 static TArray<const UNiagaraComponent*> ActiveShields(const AEGChessUnit& Unit)
 {
  TArray<const UNiagaraComponent*> Result;
  TInlineComponentArray<UNiagaraComponent*> Niagara(&Unit);
  for(const auto* Particle:Niagara)
   if(IsValid(Particle)&&Particle->IsActive()&&Particle->GetAsset()&&
      Particle->GetAsset()->GetName().StartsWith(TEXT("NS_PersonalShield")))Result.Add(Particle);
  return Result;
 }
public:
 explicit FPersonalShieldImpactCapture(FAutomationTestBase* InTest):Test(InTest){}
 bool Update() override
 {
  if(FPlatformTime::Seconds()>Deadline){Test->AddError(TEXT("Timed out capturing the personal shield contacts"));return true;}
  UWorld* World=GEditor?GEditor->PlayWorld.Get():nullptr;
  auto* Mode=World?World->GetAuthGameMode<AEGDemoGameMode>():nullptr;
  auto* View=World&&World->GetGameViewport()?World->GetGameViewport()->Viewport:nullptr;
  if(!Mode||!Mode->GetCards()||!Mode->BattleRules||!View||View->GetSizeXY()!=FIntPoint(1280,720))return false;
  auto& Battle=*Mode->BattleRules;
  if(!bEntered)
  {
   if(!Mode->CanPrepare()||!Mode->AreStageResourcesReady())return false;
   for(const auto& Path:UEGHitFeedbackComponent::GetShieldPreloadPaths())
   {
    auto* System=Cast<UNiagaraSystem>(Path.TryLoad());
    if(!Test->TestNotNull(*Path.ToString(),System))return true;
    System->RequestCompile(false);
    System->WaitForCompilationComplete(true,false);
   }
   const auto Hand=Mode->GetCards()->GetHand();
   if(!Test->TestTrue(TEXT("Enter combat through a deployed opening card"),
       !Hand.IsEmpty()&&Mode->GetCards()->TryDeployHandCard(Hand[0].InstanceId,{3,1})&&Mode->EnterCombat()))return true;
   Battle.CompleteOpeningForTests();
   for(auto* Unit:Battle.Units())if(IsValid(Unit))
   {
    Unit->GetCombat()->SetComponentTickEnabled(false);
    Unit->GetHeroSkill()->SetComponentTickEnabled(false);
    if(IEGCombatant::Execute_GetFaction(Unit)==EEGFaction::Player)Attacker=Unit;
    else if(!Target.IsValid()&&!Unit->GetHitFeedback()->Profile.IsNull())Target=Unit;
   }
   if(!Test->TestTrue(TEXT("A real target has a combat hit profile"),Target.IsValid()&&Attacker.IsValid()))return true;
   Target->GetAbilitySystemComponent()->SetNumericAttributeBase(UEGAttributeSet::GetDefenseAttribute(),0.f);
   Directory=FPaths::ProjectSavedDir()/TEXT("VFXRework20261210/PersonalShieldImpactPIE")/Battle.GetRoundId().ToString(EGuidFormats::Digits);
   bEntered=true;
  }
  if(!Target.IsValid()||!Attacker.IsValid()){Test->AddError(TEXT("Shield fixture lost its combatants"));return true;}
  auto* Feedback=Target->GetHitFeedback();
  if(HitAt==0.)
  {
   const float Shields[]={0.f,26.f,8.f,3.f};
   Target->GetHeroSkill()->SetShield(Shields[Case]);
   if(!Test->TestTrue(TEXT("The real GE damage request resolves"),Battle.Damage(Attacker.Get(),Target.Get(),8.f,FGuid::NewGuid())))return true;
   const auto& Receipt=Target->LastCombatResolution;
   const bool bPersonalShield=Case!=0;
   const bool bDepleted=Case>=2;
   const bool bBodyHit=Case==0||Case==3;
   const auto ShieldsInView=ActiveShields(*Target.Get());
   if(!Test->TestTrue(TEXT("Receipt distinguishes body, full absorb, exact depletion and breakthrough"),
      (Receipt.HealthDelta<0.f)==bBodyHit&&(Receipt.ShieldAbsorbed>0.f)==bPersonalShield&&Receipt.PhaseShieldAbsorbed==0.f&&
      Receipt.bPersonalShieldDepleted==bDepleted)||
      !Test->TestEqual(TEXT("Only shield receipts activate one Niagara component"),ShieldsInView.Num(),bPersonalShield?1:0)||
      !Test->TestTrue(TEXT("The normal hit atlas only plays for actual health loss"),(Feedback->GetVisiblePartCount()>0)==bBodyHit))return true;
   if(bPersonalShield)
   {
    const FName Desired=bDepleted?TEXT("NS_PersonalShieldBreak"):TEXT("NS_PersonalShieldImpact");
    if(!Test->TestEqual(TEXT("The pooled shield cue uses the committed result"),ShieldsInView[0]->GetAsset()->GetFName(),Desired))return true;
    if(bDepleted)
    {
     bool bFound=false;
     const int32 FlashCount=ShieldsInView[0]->GetVariableInt(TEXT("User.BreakthroughCount"),bFound);
     if(!Test->TestTrue(TEXT("Only breakthrough emits a warm flash"),bFound&&FlashCount==(bBodyHit?1:0)))return true;
    }
   }
   HitAt=World->GetTimeSeconds();
   return false;
  }
  const double Age=World->GetTimeSeconds()-HitAt;
  if(!bSampled&&Age>=.12)
  {
   const TCHAR* Names[]={TEXT("BodyContact.png"),TEXT("ShieldHeld.png"),TEXT("ShieldDepleted.png"),TEXT("ShieldBreakthrough.png")};
   if(!SaveCueViewport(*Test,*View,Directory/Names[Case]))return true;
   bSampled=true;
  }
  if(Age<.50)return false;
  if(!Test->TestTrue(TEXT("Each contact expires and the target pool stops ticking"),ActiveShields(*Target.Get()).IsEmpty()&&
      Feedback->GetActiveBurstCount()==0&&!Feedback->IsComponentTickEnabled()))return true;
  HitAt=0.;bSampled=false;
  if(++Case<4)return false;
  Target->GetHeroSkill()->SetShield(26.f);
  if(!Test->TestTrue(TEXT("A shield cue is active before round teardown"),Battle.Damage(Attacker.Get(),Target.Get(),8.f,FGuid::NewGuid())&&
      !ActiveShields(*Target.Get()).IsEmpty()))return true;
  Battle.Stop();
  Test->TestTrue(TEXT("Round teardown clears the live shield cue"),ActiveShields(*Target.Get()).IsEmpty()&&Feedback->GetActiveBurstCount()==0);
  return true;
 }
};

class FEncounterCopyCapture final : public IAutomationLatentCommand
{
 FAutomationTestBase* Test;
 TArray<TWeakObjectPtr<AEGChessUnit>> Copies;
 FGuid Round;
 double Deadline=FPlatformTime::Seconds()+100.;
 bool bEntered=false;

 static TArray<AEGPresentationBurst*> RevealBursts(UWorld* World)
 {
  TArray<AEGPresentationBurst*> Result;
  for(TActorIterator<AEGPresentationBurst> It(World);It;++It)
  {
   if(It->IsActorBeingDestroyed())continue;
   const auto* Cue=Cast<UNiagaraComponent>(It->GetRootComponent());
   if(Cue&&Cue->GetAsset()&&Cue->GetAsset()->GetFName()==TEXT("NS_CorruptionManifest"))Result.Add(*It);
  }
  return Result;
 }
public:
 explicit FEncounterCopyCapture(FAutomationTestBase* InTest):Test(InTest){}
 bool Update() override
 {
  if(FPlatformTime::Seconds()>Deadline){Test->AddError(TEXT("Timed out waiting for the real stage-three copy reveal"));return true;}
  UWorld* World=GEditor?GEditor->PlayWorld.Get():nullptr;
  auto* Mode=World?World->GetAuthGameMode<AEGDemoGameMode>():nullptr;
  auto* View=World&&World->GetGameViewport()?World->GetGameViewport()->Viewport:nullptr;
  if(!Mode||!Mode->GetMatch()||!Mode->GetCards()||!Mode->GetBoard()||!Mode->BattleRules||
     !View||View->GetSizeXY()!=FIntPoint(1280,720))return false;
  auto* Match=Mode->GetMatch();
  const int32 Stage=Match->GetStageNumber();
  if(!bEntered)
  {
   if(!Mode->CanPrepare()||!Mode->AreStageResourcesReady())return false;
   if(Stage==1)
   {
    const auto Hand=Mode->GetCards()->GetHand();
    if(!Test->TestTrue(TEXT("Deploy a real card as the encounter copy source"),
        !Hand.IsEmpty()&&Mode->GetCards()->TryDeployHandCard(Hand[0].InstanceId,{3,1})))return true;
   }
   if(Stage<3)
   {
    if(!Test->TestTrue(TEXT("Control earlier outcomes to reach the first copy encounter"),
        Match->EnterCombat()&&Mode->ResolveCombat(true)&&Match->FinishSettlement()&&Mode->NextStage()))return true;
    return false;
   }

   if(!Test->TestTrue(TEXT("Preparation has no copy reveal burst"),RevealBursts(World).IsEmpty())||
      !Test->TestTrue(TEXT("Enter the production copy encounter"),Stage==3&&Mode->EnterCombat()))return true;
   for(auto* Unit:Mode->GetCombatUnits())if(IsValid(Unit))
   {
    Unit->GetCombat()->SetComponentTickEnabled(false);
    Unit->GetHeroSkill()->SetComponentTickEnabled(false);
    if(Unit->GetDefinition()&&Unit->GetDefinition()->bEliteEnemy)Copies.Add(Unit);
   }
   if(!Test->TestTrue(TEXT("Encounter has an elite copy"),!Copies.IsEmpty()))return true;
   Round=Mode->BattleRules->GetRoundId();
   Mode->BattleRules->CompleteOpeningForTests();
   bEntered=true;
   return false;
  }
  const auto Bursts=RevealBursts(World);
  if(!Test->TestEqual(TEXT("One fracture cue per committed copy"),Bursts.Num(),Copies.Num()))return true;
  if(Bursts[0]->GetGameTimeSinceCreation()<.13f)return false;
  const auto* Board=Mode->GetBoard();
  for(const auto& Copy:Copies)
  {
   if(!Test->TestTrue(TEXT("The committed copy is visible"),Copy.IsValid()&&!Copy->IsHidden()))return true;
   FVector Foot=Copy->GetActorLocation();
   Foot.Z=Board->CellToWorld(FIntPoint::ZeroValue).Z-Board->UnitCenterHeight+5.f;
   if(!Test->TestTrue(TEXT("Copy cue belongs to this round and matches the real cell"),
       Bursts.ContainsByPredicate([&](const AEGPresentationBurst* Burst)
       {return Burst->GetRoundId()==Round&&Burst->GetActorLocation().Equals(Foot,.1); })))return true;
  }
  const FString Path=FPaths::ProjectSavedDir()/TEXT("VFXRework20261210/EncounterCopyPIE")/
      Round.ToString(EGuidFormats::Digits)/TEXT("CopyManifest.png");
  if(!SaveCueViewport(*Test,*View,Path))return true;
  Test->TestTrue(TEXT("End this production combat"),Mode->ResolveCombat(false));
  Test->TestTrue(TEXT("Round teardown removes the copy reveal"),RevealBursts(World).IsEmpty());
  Test->AddInfo(FString::Printf(TEXT("Encounter copy cue: %s"),*Path));
  return true;
 }
};

/** Formal board and definitions; scripted actions, injected actors and frozen AI. */
class FEnemyEffectsCapture final : public IAutomationLatentCommand
{
 FAutomationTestBase* Test;
 TWeakObjectPtr<AEGChessUnit> Hero,Chest,Spore,Boss,Candidate;
 TWeakObjectPtr<AEGChessUnit> LethalMimicVictim;
 FVector LethalMimicPoint=FVector::ZeroVector;
 TWeakObjectPtr<UEGCorruptionCombatComponent> Rules;
 TWeakObjectPtr<UEGCorruptionBossBehavior> PulseBehavior;
 FDelegateHandle PulseHandle;
 TWeakObjectPtr<UWorld> RecordingWorld;
 FString Directory,AudioPath;
 double Deadline=0.,NextAt=0.,ExportDeadline=0.,CueAt=0.;
 int32 Step=0,MimicIndex=0,SampleIndex=0;
 bool bRecording=false,bSeenMimic=false,bPulseResolved=false;
 bool bSupportOnly=false;
 void StopAudio()
 {
  if(bRecording&&RecordingWorld.IsValid())
   UAudioMixerBlueprintLibrary::StopRecordingOutput(RecordingWorld.Get(),EAudioRecordingExportType::WavFile,TEXT("EnemyEffectsMaster"),Directory);
  bRecording=false;RecordingWorld.Reset();
 }
 bool Fail(const FString& Message){Test->AddError(Message);StopAudio();return true;}
 void Next(int32 InStep,double Delay=0.){Step=InStep;NextAt=FPlatformTime::Seconds()+Delay;}
 bool Capture(const TCHAR* Name)
 {
  UWorld* World=GEditor?GEditor->PlayWorld.Get():nullptr;
  auto* Client=World?World->GetGameViewport():nullptr;
  if(!Client||!Client->Viewport||Client->Viewport->GetSizeXY()!=FIntPoint(1280,720))return false;
  return SaveCueViewport(*Test,*Client->Viewport,Directory/Name);
 }
 bool CaptureSeries(const TCHAR* Name)
 {
  // Match the actors' simulation time so viewport readback stalls do not consume the sample window.
  const double SampleTimes[]={.12,.28};
  UWorld* World=GEditor?GEditor->PlayWorld.Get():nullptr;
  if(!World)return false;
  const double Age=World->GetTimeSeconds()-CueAt;
  if(Age<SampleTimes[SampleIndex])return false;
  Test->AddInfo(FString::Printf(TEXT("%s sampled %.3f s of play after cue"),Name,Age));
  Test->TestTrue(TEXT("Sample taken while the short effect is active"),Age<.65);
  if(Step==3||Step==5||Step==7)
  {
   const FName ExpectedAsset=Step==3?TEXT("NS_MonsterShield"):Step==5?TEXT("NS_MonsterHeal"):TEXT("NS_MonsterTeamSpeed");
   bool bFoundCue=false;
   if(World)
    for(TActorIterator<AEGMonsterEffectCueVisual> It(World);It;++It)
    {
     const auto* Niagara=It->FindComponentByClass<UNiagaraComponent>();
     const auto* System=Niagara?Niagara->GetAsset():nullptr;
     bFoundCue|=System&&System->GetFName()==ExpectedAsset&&Niagara->IsActive();
    }
   Test->TestTrue(FString::Printf(TEXT("%s is playing at capture"),*ExpectedAsset.ToString()),bFoundCue);
  }
  if(Step==9||Step==11)Test->TestTrue(TEXT("Pulse effect actor still active for screenshot"),World&&CountEffects<AEGCorruptionBossVisual>(World)>1);
  if(Step==9||Step==131)
  {
   const FName Source=Step==9?TEXT("MI_CorruptionPulseWarning"):TEXT("MI_CorruptionSpreadWarning");
   const auto* Ring=FindBossWarning(World,Source);
   const auto* MID=Ring?Cast<UMaterialInstanceDynamic>(Ring->GetMaterial(0)):nullptr;
   float Progress=0.f;
   if(MID)MID->GetScalarParameterValue(FMaterialParameterInfo(TEXT("WarningProgress")),Progress);
   Test->TestTrue(TEXT("Authored warning shows advancing fuse progress"),Progress>0.f&&Progress<1.f);
  }
  if(Step==15)Test->TestTrue(TEXT("Mimic actor still active for screenshot"),World&&CountEffects<AEGCorruptionPhantomVisual>(World)>0);
  const FString File=FString::Printf(TEXT("%s_%s.png"),Name,SampleIndex==0?TEXT("012s"):TEXT("028s"));
  if(!Capture(*File))return false;
  if(++SampleIndex<UE_ARRAY_COUNT(SampleTimes))return false;
  SampleIndex=0;return true;
 }
 AEGChessUnit* Spawn(AEGDemoGameMode* Mode,UEGHeroDefinition* Definition,FIntPoint Cell,EEGFaction Faction)
 {
  auto* Unit=Mode->SpawnBattleSummon(Definition,1,Mode->GetBoard()->CellToWorld(Cell),Faction);
  if(!Unit)return nullptr;
  Unit->GetCombat()->SetComponentTickEnabled(false);Unit->GetHeroSkill()->Configure(Mode->BattleRules,1,false);
  Mode->BattleRules->EnterUnit(Unit);return Unit;
 }
 bool Begin(AEGChessUnit* Unit,bool Ultimate,FName Event)
 {
  if(!IsValid(Unit))return false;
  auto* Skill=Unit->GetHeroSkill();Skill->CancelAction();Unit->GetCombat()->ResetCombat();
  if(Ultimate)Unit->GetAbilitySystemComponent()->SetNumericAttributeBase(UEGAttributeSet::GetManaAttribute(),Unit->GetAttributes()->GetMaxMana());
  if(!Skill->BeginAction(Ultimate))return false;
  Skill->AnimationEvent(Event);return true;
 }
public:
 explicit FEnemyEffectsCapture(FAutomationTestBase* InTest,bool bInSupportOnly=false):Test(InTest),bSupportOnly(bInSupportOnly){}
 ~FEnemyEffectsCapture(){StopAudio();if(PulseBehavior.IsValid())PulseBehavior->OnFirstPulse.Remove(PulseHandle);}
 bool Update() override
 {
  UWorld* World=GEditor?GEditor->PlayWorld.Get():nullptr;
  auto* Mode=World?World->GetAuthGameMode<AEGDemoGameMode>():nullptr;
  auto* Client=World?World->GetGameViewport():nullptr;
  if(Deadline==0.)
  {
   Deadline=FPlatformTime::Seconds()+240.;
   Directory=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("EnemyRework20261110/EffectsGraphical")/FGuid::NewGuid().ToString(EGuidFormats::Digits));
   IFileManager::Get().MakeDirectory(*Directory,true);AudioPath=Directory/TEXT("EnemyEffectsMaster.wav");
  }
  if(FPlatformTime::Seconds()>Deadline)return Fail(FString::Printf(TEXT("Enemy effects timed out at step %d, mimic %d"),Step,MimicIndex));
  if(!World||!Mode||!Mode->BattleRules||!Mode->GetBoard()||!Mode->RunDefinition||!Client||!Client->Viewport||Client->Viewport->GetSizeXY()!=FIntPoint(1280,720))return false;
  if(FPlatformTime::Seconds()<NextAt)return false;
  if(Step==0)
  {
   if(!Mode->CanPrepare()||!Mode->AreStageResourcesReady())return false;
   const auto Hand=Mode->GetCards()->GetHand();if(Hand.IsEmpty())return false;
   if(!Test->TestTrue(TEXT("Deploy opening hero"),Mode->GetCards()->TryDeployHandCard(Hand[0].InstanceId,{3,1}))||
      !Test->TestTrue(TEXT("Enter combat"),Mode->EnterCombat()))return true;
   Next(1);return false;
  }
  if(Step==1)
  {
   if(!Mode->BattleRules->IsCombatRunning())return false;
   for(auto* Unit:Mode->BattleRules->Units())if(IsValid(Unit))
   {
    Unit->GetCombat()->SetComponentTickEnabled(false);Unit->GetHeroSkill()->CancelAction();
    if(IEGCombatant::Execute_GetFaction(Unit)==EEGFaction::Player)Hero=Unit;
    else Unit->Destroy();
   }
   if(!Hero.IsValid()||!Mode->RunDefinition->Stages.IsValidIndex(3))return Fail(TEXT("Missing opening hero or production monster definitions"));
   UEGHeroDefinition *ChestDef=nullptr,*SporeDef=nullptr;
   for(const auto& Entry:Mode->RunDefinition->Stages[3].OrdinaryMonsterDefinitions)
    if(auto* D=Entry.Get();D&&D->MonsterAttack)
    {
     if(D->MonsterAttack->Ultimate==EEGMonsterUltimate::Shield)ChestDef=D;
     if(D->MonsterAttack->Ultimate==EEGMonsterUltimate::TeamSpeed)SporeDef=D;
    }
   if(!ChestDef||!SporeDef)return Fail(TEXT("Production chest/spore definitions missing"));
   Chest=Spawn(Mode,ChestDef,{3,4},EEGFaction::Enemy);Spore=Spawn(Mode,SporeDef,{4,4},EEGFaction::Enemy);
   if(!Chest.IsValid()||!Spore.IsValid())return Fail(TEXT("Could not spawn production monster fixtures"));
   if(!bSupportOnly)
   {
    if(!FAudioDeviceManager::GetAudioMixerDeviceFromWorldContext(World))return Fail(TEXT("PIE has no audio mixer device"));
    UAudioMixerBlueprintLibrary::StartRecordingOutput(World,180.f);RecordingWorld=World;bRecording=true;
   }
   Next(101,.3);return false;
  }
  if(!Hero.IsValid()||!Mode->BattleRules->IsBattleActive())return Fail(TEXT("Battle or hero lost during controlled effects test"));
  if(!Mode->BattleRules->IsCombatRunning())return false;
  if(Step==101){if(!Capture(TEXT("CaptureWarmup.png")))return false;Next(2,.1);return false;}
  if(Step==2)
  {
   if(!Test->TestTrue(TEXT("Chest starts shield through skill action"),Begin(Chest.Get(),true,TEXT("Release"))))return true;
   if(!Test->TestTrue(TEXT("Shield produces target visual"),CountEffects<AEGMonsterEffectCueVisual>(World)>0))return true;
   CueAt=World->GetTimeSeconds();
   Next(3);return false;
  }
  if(Step==3){if(!CaptureSeries(TEXT("ChestShield")))return false;Chest->GetHeroSkill()->AnimationEvent(TEXT("Finish"));Next(4,1.);return false;}
  if(Step==4)
  {
   if(!Test->TestEqual(TEXT("Shield cue expires"),CountEffects<AEGMonsterEffectCueVisual>(World),0))return true;
   Chest->GetAbilitySystemComponent()->SetNumericAttributeBase(UEGAttributeSet::GetHealthAttribute(),Chest->GetAttributes()->GetMaxHealth()*.5f);
   if(!Test->TestTrue(TEXT("Spore starts heal through skill action"),Begin(Spore.Get(),false,TEXT("Hit"))))return true;
   if(!Test->TestTrue(TEXT("Effective heal produces target visual"),CountEffects<AEGMonsterEffectCueVisual>(World)>0))return true;
   CueAt=World->GetTimeSeconds();
   Next(5);return false;
  }
  if(Step==5){if(!CaptureSeries(TEXT("SporeHeal")))return false;Spore->GetHeroSkill()->AnimationEvent(TEXT("Finish"));Next(6,1.);return false;}
  if(Step==6)
  {
   if(!Test->TestEqual(TEXT("Heal cue expires"),CountEffects<AEGMonsterEffectCueVisual>(World),0))return true;
   if(!Test->TestTrue(TEXT("Spore starts team speed through skill action"),Begin(Spore.Get(),true,TEXT("Release"))))return true;
   if(!Test->TestTrue(TEXT("Applied team speed produces target visual"),CountEffects<AEGMonsterEffectCueVisual>(World)>0))return true;
   CueAt=World->GetTimeSeconds();
   Next(7);return false;
  }
  if(Step==7){if(!CaptureSeries(TEXT("SporeTeamSpeed")))return false;Spore->GetHeroSkill()->AnimationEvent(TEXT("Finish"));Next(8,1.);return false;}
  if(Step==8)
  {
   if(!Test->TestEqual(TEXT("Team speed cues expire"),CountEffects<AEGMonsterEffectCueVisual>(World),0))return true;
   if(bSupportOnly)return true;
   Chest->Destroy();Spore->Destroy();
   auto* Definition=LoadObject<UEGHeroDefinition>(nullptr,TEXT("/Game/Blueprints/Characters/ElysiaCorruption/Data/ThreeUnits20261101/DA_Corruption.DA_Corruption"));
   Boss=Spawn(Mode,Definition,{3,5},EEGFaction::Enemy);
   if(!Boss.IsValid())return Fail(TEXT("Cannot spawn production boss"));
   Rules=UEGCorruptionCombatComponent::AttachBoss(Boss.Get(),Mode->BattleRules,10000.f,20.f,50);
   if(!Rules.IsValid())return Fail(TEXT("Cannot attach boss rules"));
   auto* BossSkill=Boss->GetHeroSkill();
   if(!Test->TestTrue(TEXT("Valid source shield returns success"),BossSkill->GrantSourceShield(TEXT("CorruptionMimic"),25.f,4.f)))return true;
   const float PriorShield=BossSkill->GetSourceShield(TEXT("CorruptionMimic"));
   if(!Test->TestTrue(TEXT("Successful source shield is positive"),PriorShield>0.f))return true;
   if(!Test->TestFalse(TEXT("Invalid source shield reports failure even when previous shield exists"),BossSkill->GrantSourceShield(TEXT("CorruptionMimic"),0.f,4.f)))return true;
   if(!Test->TestEqual(TEXT("Invalid shield leaves previous source unchanged"),BossSkill->GetSourceShield(TEXT("CorruptionMimic")),PriorShield))return true;
   BossSkill->RemoveSourceShield(TEXT("CorruptionMimic"));
   PulseBehavior=Cast<UEGCorruptionBossBehavior>(Boss->GetHeroSkill()->GetBehavior());
   if(!PulseBehavior.IsValid())return Fail(TEXT("Missing boss pulse behavior"));
   PulseHandle=PulseBehavior->OnFirstPulse.AddLambda([this,World](EEGCorruptionFirstPulseEvent Event,FGuid,FGuid,FVector,float,float)
    {if(Event==EEGCorruptionFirstPulseEvent::Resolved){bPulseResolved=true;CueAt=World->GetTimeSeconds();}});
   Hero->GetAbilitySystemComponent()->SetNumericAttributeBase(UEGAttributeSet::GetMaxHealthAttribute(),10000.f);
   Hero->GetAbilitySystemComponent()->SetNumericAttributeBase(UEGAttributeSet::GetHealthAttribute(),10000.f);
   if(!Test->TestTrue(TEXT("First pulse starts through boss skill action"),Begin(Boss.Get(),true,TEXT("Release"))))return true;
   const auto* Ring=FindBossWarning(World,TEXT("MI_CorruptionPulseWarning"));
   const double Spacing=FVector::Dist2D(Mode->GetBoard()->CellToWorld({0,0}),Mode->GetBoard()->CellToWorld({0,1}));
   if(!Test->TestTrue(TEXT("Pulse warning uses the authored material and combat radius"),Ring&&
      FMath::IsNearlyEqual(Ring->GetRelativeScale3D().X*50.,Spacing*Rules->FirstPulseRadiusCells,.05)))return true;
   CueAt=World->GetTimeSeconds();
   Next(9);return false;
  }
  if(Step==9){if(!CaptureSeries(TEXT("BossPulseWarning")))return false;Boss->GetHeroSkill()->AnimationEvent(TEXT("Finish"));Next(10);return false;}
  if(Step==10)
  {
   if(!bPulseResolved)return false;
   const FNiagaraVariableBase ScaleParameter(FNiagaraTypeDefinition::GetFloatDef(),TEXT("User.BoardScale"));
   const float Radius=FVector::Dist2D(Mode->GetBoard()->CellToWorld({0,0}),Mode->GetBoard()->CellToWorld({0,1}))*Rules->FirstPulseRadiusCells;
   bool bFoundImpact=false;
   for(TActorIterator<AEGCorruptionBossVisual> It(World);It;++It)
   {
    TArray<UNiagaraComponent*> Particles;It->GetComponents(Particles);
    for(const auto* FX:Particles)
     if(FX&&FX->IsActive()&&FX->GetAsset()&&FX->GetAsset()->GetFName()==TEXT("NS_CorruptionPulseImpact"))
      bFoundImpact|=FMath::IsNearlyEqual(FX->GetOverrideParameters().GetParameterValue<float>(ScaleParameter)*100.f,Radius,.05f);
   }
   if(!Test->TestTrue(TEXT("Pulse resolution plays its own burst at the same radius"),bFoundImpact)||
      !Test->TestNull(TEXT("Pulse resolution removes its warning"),FindBossWarning(World,TEXT("MI_CorruptionPulseWarning"))))return true;
   Next(11);return false;
  }
  if(Step==11){if(!CaptureSeries(TEXT("BossPulseBurst")))return false;Next(12,1.);return false;}
  if(Step==12)
  {
   if(!Test->TestEqual(TEXT("Pulse visuals expire"),CountEffects<AEGCorruptionBossVisual>(World),1))return true;
   TArray<FSoftObjectPath> MimicAssets=AEGCorruptionPhantomVisual::GetImpactPreloadPaths();
   MimicAssets.Append(FEGCorruptionManifestation::GetPreloadPaths());
   for(const auto& Path:MimicAssets)
   {
    UObject* Asset=Path.TryLoad();
    if(!Test->TestNotNull(*Path.ToString(),Asset))return true;
    if(auto* System=Cast<UNiagaraSystem>(Asset))
    {
     System->RequestCompile(false);
     System->WaitForCompilationComplete(true,false);
    }
   }
   Rules->FirstSpreadDelaySeconds=.1f;Rules->SpreadIntervalSeconds=1000.f;Rules->MimicIntervalSeconds=.1f;
   if(!Test->TestTrue(TEXT("Exhaust first boss life"),FEGCombatExecution::Damage(Hero.Get(),Boss.Get(),1000000.f)))return true;
   Rules->CompleteBarrierIntroForTests();
   if(!Test->TestTrue(TEXT("Break actual boss barrier"),FEGCombatExecution::Damage(Hero.Get(),Boss.Get(),1000000.f)))return true;
   // Freeze only the boss clock between candidates. Otherwise the deliberately
   // accelerated interval can start a Generic cast while no candidate exists.
   Rules->SetComponentTickEnabled(false);
   Hero->GetHeroSkill()->bSummon=true;Next(13,.2);return false;
  }
  if(Step==13)
  {
   if(Rules->GetBossPhase()!=EEGCorruptionBossPhase::Second)return false;
   if(MimicIndex>=3){StopAudio();ExportDeadline=FPlatformTime::Seconds()+30.;Next(16);return false;}
   const EEGHeroKind Kinds[]={EEGHeroKind::Griseo,EEGHeroKind::Aponia,EEGHeroKind::Sakura};
   UEGHeroDefinition* Selected=nullptr;
   for(const auto& Card:Mode->RunDefinition->CardPool)if(Card&&Card->HeroDefinition&&Card->HeroDefinition->HeroKind==Kinds[MimicIndex]){Selected=Card->HeroDefinition;break;}
   if(!Selected)return Fail(TEXT("Required production mimic hero is missing from card pool"));
   Candidate=Spawn(Mode,Selected,{4,1},EEGFaction::Player);if(!Candidate.IsValid())return Fail(TEXT("Cannot spawn mimic candidate"));
   Candidate->GetAbilitySystemComponent()->SetNumericAttributeBase(UEGAttributeSet::GetMaxHealthAttribute(),10000.f);
   Candidate->GetAbilitySystemComponent()->SetNumericAttributeBase(UEGAttributeSet::GetHealthAttribute(),10000.f);
   if(MimicIndex==1)
   {
    LethalMimicVictim=Spawn(Mode,Selected,{1,1},EEGFaction::Player);
    if(!LethalMimicVictim.IsValid())return Fail(TEXT("Cannot spawn the lethal-hit sample victim"));
    LethalMimicVictim->GetHeroSkill()->bSummon=true;
    LethalMimicVictim->GetAbilitySystemComponent()->SetNumericAttributeBase(UEGAttributeSet::GetHealthAttribute(),1.f);
    LethalMimicPoint=LethalMimicVictim->GetActorLocation();
   }
   bSeenMimic=false;Rules->SetComponentTickEnabled(true);Next(MimicIndex==0?130:14);return false;
  }
  if(Step==130)
  {
   if(Rules->GetBossCastKind()!=EEGCorruptionBossCast::Spread)return false;
   const auto* Ring=FindBossWarning(World,TEXT("MI_CorruptionSpreadWarning"));
   const double Spacing=FVector::Dist2D(Mode->GetBoard()->CellToWorld({0,0}),Mode->GetBoard()->CellToWorld({0,1}));
   if(!Test->TestTrue(TEXT("Real spread cast uses its own warning at the combat radius"),Ring&&
      FMath::IsNearlyEqual(Ring->GetRelativeScale3D().X*50.,Spacing*.8,.05)))return true;
   const UStaticMeshComponent* SeedWarning=nullptr;
   for(TActorIterator<AEGCorruptionSeed> It(World);It;++It)
    if(It->BelongsTo(Mode->BattleRules)){SeedWarning=FindObject<UStaticMeshComponent>(*It,TEXT("Warning"));break;}
   if(!Test->TestTrue(TEXT("The owned spread warning suppresses the duplicate seed ring"),
      SeedWarning&&!SeedWarning->IsVisible()))return true;
   CueAt=World->GetTimeSeconds();Next(131);return false;
  }
  if(Step==131)
  {
   if(!CaptureSeries(TEXT("BossSpreadWarning")))return false;
   Next(132);return false;
  }
  if(Step==132)
  {
   if(Rules->GetBossCastKind()==EEGCorruptionBossCast::Spread)return false;
   if(!Test->TestNull(TEXT("Resolved spread releases its warning"),FindBossWarning(World,TEXT("MI_CorruptionSpreadWarning"))))return true;
   Next(14);return false;
  }
  if(Step==14)
  {
   if(Rules->GetBossCastKind()==EEGCorruptionBossCast::Mimic)
   {
    if(!bSeenMimic)
    {
     bSeenMimic=true;
     const auto* Cue=FindPhantomCue(World,TEXT("NS_CorruptionManifest"));
     if(!Test->TestTrue(TEXT("Real mimic owns an active fracture reveal"),Cue&&Cue->IsActive()))return true;
     if(MimicIndex==0){CueAt=World->GetTimeSeconds();Next(140);}
    }
   }
   if(!bSeenMimic||Rules->GetBossCastKind()==EEGCorruptionBossCast::Mimic)return false;
   if(!Test->TestTrue(TEXT("Resolved mimic retains short phantom visual"),CountEffects<AEGCorruptionPhantomVisual>(World)>0))return true;
   if(MimicIndex==0&&(!Test->TestTrue(TEXT("Mimic applied its source shield"),Boss->GetHeroSkill()->GetSourceShield(TEXT("CorruptionMimic"))>0.f)||
     !Test->TestTrue(TEXT("Successful mimic shield has a target marker"),CountEffects<AEGMonsterEffectCueVisual>(World)>0)))return true;
   const auto* Trace=FindPhantomCue(World,TEXT("NS_CorruptionMimicTrace"));
   const auto* Area=FindPhantomCue(World,TEXT("NS_CorruptionMimicArea"));
   const AEGMonsterEffectCueVisual* Ward=nullptr;
   for(TActorIterator<AEGMonsterEffectCueVisual> It(World);It;++It)
   {
    const auto* Component=Cast<UNiagaraComponent>(It->GetRootComponent());
    if(Component&&Component->GetAsset()&&Component->GetAsset()->GetFName()==TEXT("NS_CorruptionMimicWard"))
    { Ward=*It;break; }
   }
   const auto* VictimCue=FindPhantomCue(World,TEXT("NS_CorruptionMimicVictim"));
   if(!Test->TestTrue(TEXT("Only the current mimic branch publishes its impact shape"),
       bool(Trace)==(MimicIndex==2)&&bool(Area)==(MimicIndex==2)&&bool(Ward)==(MimicIndex==0)&&bool(VictimCue)==(MimicIndex==1)))return true;
   if(Ward&&!Test->TestTrue(TEXT("Ward belongs to and tracks the boss that received the shield"),
       Ward->GetOwner()==Boss.Get()&&FVector::DistSquared(Ward->GetActorLocation(),Boss->GetActorLocation())<FMath::Square(500.)))return true;
   if(VictimCue)
   {
    bool bFoundLethalCue=false;
    int32 VictimCues=0;
    for(TActorIterator<AEGCorruptionPhantomVisual> It(World);It;++It)
    {
     TInlineComponentArray<UNiagaraComponent*> Cues(*It);
     for(const auto* Cue:Cues)if(Cue->GetAsset()&&Cue->GetAsset()->GetFName()==TEXT("NS_CorruptionMimicVictim"))
     {
      ++VictimCues;
      bFoundLethalCue|=FVector::DistSquared2D(Cue->GetComponentLocation(),LethalMimicPoint)<.01;
     }
    }
    if(!Test->TestTrue(TEXT("The full-field strike was lethal to the sample victim"),
          !LethalMimicVictim.IsValid()||!LethalMimicVictim->IsAlive_Implementation())||
       !Test->TestTrue(TEXT("Full-field impact includes surviving and lethal recipients"),VictimCues>=2&&bFoundLethalCue))return true;
   }
   if(Area&&Trace)
   {
    bool bHasScale=false,bHasEnd=false;
    const float Scale=Area->GetVariableFloat(TEXT("User.BoardScale"),bHasScale);
    const FVector End=Trace->GetComponentLocation()+Trace->GetVariableVec3(TEXT("User.TraceOffset"),bHasEnd);
    const auto* Board=Mode->GetBoard();
    const double Radius=FVector::Dist2D(Board->CellToWorld({0,0}),Board->CellToWorld({1,0}))*.6;
    if(!Test->TestTrue(TEXT("The area ring uses Sakura's true radius and the trace ends above its center"),
        bHasScale&&bHasEnd&&Trace->GetComponentRotation().IsNearlyZero()&&
        FMath::IsNearlyEqual(Scale*100.,Radius,.05)&&FVector::DistSquared2D(End,Area->GetComponentLocation())<.01))return true;
   }
   Rules->SetComponentTickEnabled(false);
   CueAt=World->GetTimeSeconds();
   Next(15);return false;
  }
  if(Step==140)
  {
   if(World->GetTimeSeconds()-CueAt<.13)return false;
   if(!Capture(TEXT("MimicManifest.png")))return false;
   Next(14);return false;
  }
  if(Step==15)
  {
   const TCHAR* Names[]={TEXT("MimicSelfShield"),TEXT("MimicAllTargets"),TEXT("MimicArea")};
   if(!CaptureSeries(Names[MimicIndex]))return false;
   Next(151);return false;
  }
  if(Step==151)
  {
   if(World->GetTimeSeconds()-CueAt<.63)return false;
   const auto* Cue=FindPhantomCue(World,TEXT("NS_CorruptionDissolve"));
   if(!Cue&&World->GetTimeSeconds()-CueAt<.78)return false;
   if(!Test->TestTrue(TEXT("Committed mimic owns an active dissolve cue"),Cue&&Cue->IsActive()))return true;
   if(MimicIndex==0&&!Capture(TEXT("MimicDissolve.png")))return false;
   Candidate->Destroy();Candidate.Reset();++MimicIndex;Next(13,1.2);return false;
  }
  if(Step==16)
  {
   if(!Test->TestEqual(TEXT("Mimic phantoms clean up"),CountEffects<AEGCorruptionPhantomVisual>(World),0))return true;
   const int64 Size=IFileManager::Get().FileSize(*AudioPath);
   if(Size>=44)
   {
    TArray<uint8> Bytes;if(FFileHelper::LoadFileToArray(Bytes,*AudioPath)&&Bytes.Num()>=44&&
     Bytes[0]=='R'&&Bytes[1]=='I'&&Bytes[2]=='F'&&Bytes[3]=='F'&&Bytes[8]=='W'&&Bytes[9]=='A'&&Bytes[10]=='V'&&Bytes[11]=='E')
    {
     const uint32 RiffSize=uint32(Bytes[4])|(uint32(Bytes[5])<<8)|(uint32(Bytes[6])<<16)|(uint32(Bytes[7])<<24);
     if(RiffSize>=36&&int64(RiffSize)+8<=Size)
     {Test->AddInfo(TEXT("PIE master mix for listening: ")+AudioPath);Test->AddInfo(TEXT("Frozen AI and boss clock between candidate changes, injected actors, explicit animation events, accelerated boss intervals and scripted damage; not natural play, audio acceptance, performance or packaged validation."));return true;}
    }
   }
   if(FPlatformTime::Seconds()>ExportDeadline)return Fail(TEXT("Master mix WAV export did not complete"));
   return false;
  }
  return true;
 }
};

float GetBoardCueSpriteScale(const AEGPresentationBurst& Burst)
{
 const auto* Niagara=Burst.FindComponentByClass<UNiagaraComponent>();
 const FNiagaraVariableBase Parameter(FNiagaraTypeDefinition::GetFloatDef(),TEXT("User.BoardScale"));
 return Niagara?Niagara->GetOverrideParameters().GetParameterValue<float>(Parameter):0.f;
}

class FCoreBoardCueCapture final : public IAutomationLatentCommand
{
 FAutomationTestBase* Test;
 FString Directory=FPaths::ProjectSavedDir()/TEXT("CoreBoardFeedback20261210")/FGuid::NewGuid().ToString(EGuidFormats::Digits);
 TWeakObjectPtr<UEGCardDefinition> Card;
 TWeakObjectPtr<AEGDeployedPiece> Piece;
 int32 Step=0;
 double Deadline=0.;
 double StepAt=0.;

 void Advance(const UWorld& World) { ++Step;StepAt=World.GetTimeSeconds(); }

 AEGPresentationBurst* FindCue(UWorld* World,FName Asset)
 {
  for(TActorIterator<AEGPresentationBurst> It(World);It;++It)
  {
   const auto* Effect=It->FindComponentByClass<UNiagaraComponent>();
   if(Effect&&Effect->GetAsset()&&Effect->GetAsset()->GetFName()==Asset&&Effect->IsActive())return *It;
  }
  return nullptr;
 }

 bool Capture(FViewport& Viewport,const TCHAR* Name)
 {
  return SaveCueViewport(*Test,Viewport,FPaths::ConvertRelativePathToFull(Directory/Name));
 }

public:
 explicit FCoreBoardCueCapture(FAutomationTestBase* InTest):Test(InTest){}

 bool Update() override
 {
  if(!Deadline)Deadline=FPlatformTime::Seconds()+120.;
  if(FPlatformTime::Seconds()>Deadline)
  {
   Test->AddError(FString::Printf(TEXT("Core board FX timed out at step %d"),Step));
   return true;
  }
  UWorld* World=GEditor?GEditor->PlayWorld.Get():nullptr;
  auto* Mode=World?World->GetAuthGameMode<AEGDemoGameMode>():nullptr;
  auto* View=World&&World->GetGameViewport()?World->GetGameViewport()->Viewport:nullptr;
  auto* Cards=Mode?Mode->GetCards():nullptr;
  if(!Mode||!Mode->BattleRules||!Mode->GetBoard()||!Cards||!View||View->GetSizeXY()!=FIntPoint(1280,720))return false;
  const FIntPoint Cell(3,1);
  const FVector Near=Mode->GetBoard()->CellToWorld(Cell);
  const double Elapsed=World->GetTimeSeconds()-StepAt;
  if(Step==0)
  {
   if(!Mode->CanPrepare()||!Mode->AreStageResourcesReady())return false;
   Card=LoadObject<UEGCardDefinition>(nullptr,TEXT("/Game/Blueprints/Characters/Pardofelis/Data/DA_Card_Pardo"));
   if(!Test->TestTrue(TEXT("Load the production Pardo card"),Card.IsValid()))return true;
   AEGPresentationBurst::SpawnPlacement(World,Near);
   AEGPresentationBurst::SpawnMerge(World,Near);
   AEGPresentationBurst::SpawnImpact(World,Near,1.f,FGuid());
   AEGPresentationBurst::SpawnArea(World,Near,200.f,FGuid());
   AEGPresentationBurst::SpawnContact(World,Near,FGuid());
   FAssetCompilingManager::Get().FinishAllCompilation();
   if(GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();
  }
  else if(Step==1)
  {
   if(Elapsed<.9)return false;
   if(!Test->TestTrue(TEXT("Deploy production Pardo card"),Cards->GrantCard(Card.Get())&&
      Cards->TryDeployHandCard(Cards->GetHand().Last().InstanceId,Cell)))return true;
   for(auto* Candidate:Cards->GetPieces())if(IsValid(Candidate)&&Candidate->Cell==Cell)Piece=Candidate;
   if(!Test->TestTrue(TEXT("Placement committed and plays its Niagara system"),
      Piece.IsValid()&&FindCue(World,TEXT("NS_PiecePlacement"))))return true;
  }
  else if(Step==2)
  {
   if(Elapsed<.04)return false;
   if(!Capture(*View,TEXT("Placement.png")))return true;
  }
  else if(Step==3)
  {
   if(!Piece.IsValid()||Elapsed<.8)return false;
   if(!Test->TestTrue(TEXT("Same-cell merge commits and plays its Niagara system"),Cards->GrantCard(Card.Get())&&
      Cards->TryDeployHandCard(Cards->GetHand().Last().InstanceId,Cell)&&FindCue(World,TEXT("NS_PieceMerge"))))return true;
  }
  else if(Step==4)
  {
   if(Elapsed<.07)return false;
   if(!Capture(*View,TEXT("Merge.png")))return true;
  }
  else if(Step==5)
  {
   if(Elapsed<.8)return false;
   if(!Piece.IsValid()||!Test->TestTrue(TEXT("Roster-targeted merge commits and plays its Niagara system"),
      Cards->GrantCard(Card.Get())&&Cards->TryMergeIntoHero(Cards->GetHand().Last().InstanceId,Piece->RosterId)&&
      FindCue(World,TEXT("NS_PieceMerge"))))return true;
  }
  else if(Step==6)
  {
   if(Elapsed<.85)return false;
   if(!Test->TestEqual(TEXT("Placement and merge cues expire"),CountEffects<AEGPresentationBurst>(World),0)||
      !Test->TestTrue(TEXT("Enter formal combat"),Mode->EnterCombat()))return true;
   Mode->BattleRules->CompleteOpeningForTests();
   for(auto* Unit:Mode->BattleRules->Units())if(IsValid(Unit))Unit->GetCombat()->SetComponentTickEnabled(false);
  }
  else if(Step==7)
  {
   if(!Mode->BattleRules->IsCombatRunning()||Elapsed<.35)return false;
   AEGChessUnit* Source=nullptr;
   for(auto* Unit:Mode->BattleRules->Units())
    if(IsValid(Unit)&&IEGCombatant::Execute_GetFaction(Unit)==EEGFaction::Player){Source=Unit;break;}
   if(!Test->TestNotNull(TEXT("Deployed battle unit"),Source))return true;
   const FGuid Round=Mode->BattleRules->GetRoundId();
   Mode->BattleRules->Visual(Source,Mode->GetBoard()->CellToWorld({2,3}),1.f);
   Mode->BattleRules->Visual(Source,Mode->GetBoard()->CellToWorld({3,3}),200.f,true);
   AEGPresentationBurst::SpawnContact(World,Mode->GetBoard()->CellToWorld({4,3})+FVector(0,0,42),Round);
   const auto* Impact=FindCue(World,TEXT("NS_CombatImpact"));
   const auto* Area=FindCue(World,TEXT("NS_CombatArea"));
   const auto* Contact=FindCue(World,TEXT("NS_ContactFlash"));
   if(!Test->TestTrue(TEXT("All three combat systems carry their round"),Impact&&Area&&Contact&&
      Impact->GetRoundId()==Round&&Area->GetRoundId()==Round&&Contact->GetRoundId()==Round))return true;
   Test->TestTrue(TEXT("200 cm radius doubles both emitter positions and sprite sizes"),
      Area->GetActorScale3D().Equals(FVector(2.f))&&FMath::IsNearlyEqual(GetBoardCueSpriteScale(*Area),2.f));
  }
  else if(Step==8)
  {
   if(Elapsed<.035)return false;
   if(!Capture(*View,TEXT("Combat.png")))return true;
   Mode->BattleRules->Stop();
   Test->TestEqual(TEXT("End of round removes active combat cues"),CountEffects<AEGPresentationBurst>(World),0);
   return true;
  }
  Advance(*World);
  return false;
 }
};

class FMonsterProjectileCueCapture final : public IAutomationLatentCommand
{
 FAutomationTestBase* Test;
 TWeakObjectPtr<AEGChessUnit> Hero,Eye,Flower;
 TWeakObjectPtr<AEGCorruptionSeed> Seed;
 FVector SeedTarget=FVector::ZeroVector;
 FString Directory;
 FGuid Hold=FGuid::NewGuid();
 double Deadline=0.,StepAt=0.,ResumeAt=0.,ImpactAt=0.;
 int32 Step=0;
 float HealthBefore=0.f,ProgressBefore=0.f;

 static AEGChessUnit* Spawn(AEGDemoGameMode& Mode,UEGHeroDefinition* Definition,FIntPoint Cell)
 {
  if(!Definition)return nullptr;
  auto* Unit=Mode.SpawnBattleSummon(Definition,1,Mode.GetBoard()->CellToWorld(Cell),EEGFaction::Enemy);
  if(Unit)
  {
   Unit->GetCombat()->SetComponentTickEnabled(false);
   Unit->GetHeroSkill()->Configure(Mode.BattleRules,1,false);
   Mode.BattleRules->EnterUnit(Unit);
  }
  return Unit;
 }
 static bool Release(AEGChessUnit& Unit,bool bUltimate)
 {
  auto* Skill=Unit.GetHeroSkill();
  Skill->CancelAction();
  Unit.GetCombat()->ResetCombat();
  Unit.GetCombat()->TickComponent(.001f,LEVELTICK_All,nullptr);
  if(bUltimate)
  {
   Skill->CancelAction();
   Unit.GetAbilitySystemComponent()->SetNumericAttributeBase(UEGAttributeSet::GetManaAttribute(),Unit.GetAttributes()->GetMaxMana());
   if(!Unit.RequestUltimate())return false;
  }
  else if(!Skill->IsBusy()&&!Unit.RequestBasicAttack())return false;
  if(!Skill->IsBusy())return false;
  Skill->AnimationEvent(bUltimate?TEXT("Release"):TEXT("Hit"));
  Skill->CancelAction();
  return true;
 }
 static bool HasBurst(UWorld& World,const UNiagaraSystem* System,double Scale)
 {
  for(TActorIterator<AEGPresentationBurst> It(&World);It;++It)
   if(const auto* Effect=It->FindComponentByClass<UNiagaraComponent>();Effect&&Effect->GetAsset()==System&&
      FMath::IsNearlyEqual(It->GetActorScale3D().X,Scale,.01))return true;
  return false;
 }
 void Next(const UWorld& World){++Step;StepAt=World.GetTimeSeconds();ImpactAt=0.;}

public:
 explicit FMonsterProjectileCueCapture(FAutomationTestBase* InTest):Test(InTest){}
 bool Update() override
 {
  if(!Deadline)
  {
   Deadline=FPlatformTime::Seconds()+150.;
   Directory=FPaths::ProjectSavedDir()/TEXT("VFXRework20261210/MonsterProjectilesPIE")/FGuid::NewGuid().ToString(EGuidFormats::Digits);
   IFileManager::Get().MakeDirectory(*Directory,true);
  }
  if(FPlatformTime::Seconds()>Deadline)
  {
   Test->AddError(FString::Printf(TEXT("Monster projectile PIE timed out at step %d"),Step));
   return true;
  }
  UWorld* World=GEditor?GEditor->PlayWorld.Get():nullptr;
  auto* Mode=World?World->GetAuthGameMode<AEGDemoGameMode>():nullptr;
  auto* View=World&&World->GetGameViewport()?World->GetGameViewport()->Viewport:nullptr;
  if(!Mode||!Mode->BattleRules||!Mode->RunDefinition||!View||View->GetSizeXY()!=FIntPoint(1280,720))return false;
  auto& Battle=*Mode->BattleRules;
  const double Age=World->GetTimeSeconds()-StepAt;
  const auto Capture=[this,View](const TCHAR* File){return SaveCueViewport(*Test,*View,Directory/File);};
  if(Step==0)
  {
   if(!Mode->CanPrepare()||!Mode->AreStageResourcesReady())return false;
   const auto Hand=Mode->GetCards()->GetHand();
   if(!Test->TestTrue(TEXT("Start combat on the formal board"),!Hand.IsEmpty()&&
     Mode->GetCards()->TryDeployHandCard(Hand[0].InstanceId,{3,1})&&Mode->EnterCombat()))return true;
   Battle.CompleteOpeningForTests();
  }
  else if(Step==1)
  {
   if(!Battle.IsCombatRunning())return false;
   for(auto* Unit:Battle.Units())if(IsValid(Unit))
   {
    Unit->GetCombat()->SetComponentTickEnabled(false);
    Unit->GetHeroSkill()->CancelAction();
    if(IEGCombatant::Execute_GetFaction(Unit)==EEGFaction::Player)Hero=Unit;
    else Unit->Destroy();
   }
   if(!Test->TestTrue(TEXT("Formal run exposes stage four definitions"),Mode->RunDefinition->Stages.IsValidIndex(3)))return true;
   UEGHeroDefinition *EyeDef=nullptr,*FlowerDef=nullptr;
   for(const auto& Def:Mode->RunDefinition->Stages[3].OrdinaryMonsterDefinitions)
    if(Def&&Def->MonsterAttack)
    {
     if(Def->MonsterAttack->Ultimate==EEGMonsterUltimate::EnhancedShot)EyeDef=Def;
     if(Def->MonsterAttack->Ultimate==EEGMonsterUltimate::CrystalSeed)FlowerDef=Def;
    }
   Eye=Spawn(*Mode,EyeDef,{3,4});
   Flower=Spawn(*Mode,FlowerDef,{4,2});
   if(!Test->TestTrue(TEXT("Spawn formal Eye, Flower and player"),Eye.IsValid()&&Flower.IsValid()&&Hero.IsValid()))return true;
   const auto* EyeProfile=EyeDef->MonsterAttack.Get();
   const auto* FlowerProfile=FlowerDef->MonsterAttack.Get();
   if(!Test->TestTrue(TEXT("Profiles resolve distinct flight systems, impact, and seed warning"),
    EyeProfile->ProjectileEffect&&EyeProfile->EnhancedProjectileEffect&&EyeProfile->ProjectileImpactEffect&&
    FlowerProfile->ProjectileEffect&&FlowerProfile->SeedCoreMesh&&FlowerProfile->SeedWarningMaterial&&FlowerProfile->SeedImpactEffect&&
    EyeProfile->ProjectileEffect!=EyeProfile->EnhancedProjectileEffect&&FlowerProfile->ProjectileEffect!=EyeProfile->ProjectileEffect))
    return true;
   if(!Capture(TEXT("Board.png")))return true;
  }
  else if(Step==2||Step==5||Step==8)
  {
   if(Age<.75)return false;
   HealthBefore=Hero->GetAttributes()->GetHealth();
   if(!Test->TestTrue(TEXT("Monster attack starts through its action entry point"),
    Release(Step==8?*Flower.Get():*Eye.Get(),Step==5)))return true;
   Test->TestEqual(TEXT("Launch leaves target health unchanged"),Hero->GetAttributes()->GetHealth(),HealthBefore);
  }
  else if(Step==3||Step==6||Step==9)
  {
   if(Age<(Step==9?.20:.27))return false;
   const auto* Shooter=Step==9?Flower.Get():Eye.Get();
   const auto* Profile=Shooter->GetDefinition()->MonsterAttack.Get();
   const auto* Asset=Step==6?Profile->EnhancedProjectileEffect.Get():Profile->ProjectileEffect.Get();
   AEGSkillProjectile* Projectile=nullptr;
   for(TActorIterator<AEGSkillProjectile> It(World);It;++It)if(It->Source.Get()==Shooter){Projectile=*It;break;}
   const auto* Effect=Projectile?Projectile->FindComponentByClass<UNiagaraComponent>():nullptr;
   if(!Test->TestTrue(TEXT("In-flight actor uses the expected Niagara asset in place of the sphere"),
    Effect&&Effect->GetAsset()==Asset&&Effect->IsActive()&&!Projectile->Visual->IsVisible()))return true;
   if(!Capture(Step==3?TEXT("EyeBasicFlight.png"):Step==6?TEXT("EyeEnhancedFlight.png"):TEXT("FlowerFlight.png")))return true;
  }
  else if(Step==4||Step==7||Step==10)
  {
   if(Hero->GetAttributes()->GetHealth()>=HealthBefore)return false;
   if(ImpactAt==0.)ImpactAt=World->GetTimeSeconds();
   if(World->GetTimeSeconds()-ImpactAt<.08)return false;
   Test->TestEqual(TEXT("Flight actor is destroyed at impact"),CountEffects<AEGSkillProjectile>(World),0);
   if(Step!=10)
   {
    const auto* Profile=Eye->GetDefinition()->MonsterAttack.Get();
    Test->TestTrue(TEXT("Eye impact uses authored system and enhanced scale only on ultimate"),
     HasBurst(*World,Profile->ProjectileImpactEffect,Step==7?Profile->EnhancedProjectileScale:1.f));
    if(!Capture(Step==4?TEXT("EyeBasicImpact.png"):TEXT("EyeEnhancedImpact.png")))return true;
   }
  }
  else if(Step==11)
  {
   if(Age<.5)return false;
   HealthBefore=Hero->GetAttributes()->GetHealth();
   SeedTarget=Hero->GetActorLocation();
   if(!Test->TestTrue(TEXT("Flower releases a crystal seed through its ultimate"),Release(*Flower.Get(),true)))return true;
   for(TActorIterator<AEGCorruptionSeed> It(World);It;++It){Seed=*It;break;}
   if(!Test->TestTrue(TEXT("Crystal seed was spawned"),Seed.IsValid()))return true;
   const auto* Board=Mode->GetBoard();
   Hero->SetActorLocation(SeedTarget+(Board->CellToWorld({1,0})-Board->CellToWorld({0,0}))*.46);
  }
  else if(Step==12||Step==13||Step==14)
  {
   if(Step==12&&Age<.16)return false;
   if(Step==13&&FPlatformTime::Seconds()<ResumeAt)return false;
   if(Step==14&&Age<.66)return false;
   if(!Test->TestTrue(TEXT("Seed survives during warning and pause"),Seed.IsValid()))return true;
   const auto* Profile=Flower->GetDefinition()->MonsterAttack.Get();
   const auto* Core=FindObject<UStaticMeshComponent>(Seed.Get(),TEXT("Core"));
   const auto* Warning=FindObject<UStaticMeshComponent>(Seed.Get(),TEXT("Warning"));
   const auto* MID=Warning?Cast<UMaterialInstanceDynamic>(Warning->GetMaterial(0)):nullptr;
   const double Spacing=FVector::Dist2D(Mode->GetBoard()->CellToWorld({0,0}),Mode->GetBoard()->CellToWorld({0,1}));
   float Progress=0.f;
   if(!Test->TestTrue(TEXT("Seed uses authored mesh and warning with the damage radius"),Core&&Core->GetStaticMesh()==Profile->SeedCoreMesh&&
    MID&&MID->Parent==Profile->SeedWarningMaterial&&MID->GetScalarParameterValue(FMaterialParameterInfo(TEXT("WarningProgress")),Progress)&&
    FMath::IsNearlyEqual(Warning->GetRelativeScale3D().X*50.,Spacing*Profile->SeedRadiusCells,.01)))return true;
   Test->TestEqual(TEXT("Warning does not deal premature damage"),Hero->GetAttributes()->GetHealth(),HealthBefore);
   if(Step==12)
   {
    Test->TestTrue(TEXT("Warning stays at the cast location after the target moves"),FVector::Dist2D(SeedTarget,Seed->GetActorLocation())<.1);
    if(!Capture(TEXT("FlowerSeedWarningEarly.png")))return true;
    ProgressBefore=Progress;
    Battle.SetPresentationHold(Hold,true);
    ResumeAt=FPlatformTime::Seconds()+.25;
   }
   else if(Step==13)
   {
    Test->TestEqual(TEXT("Warning progress holds while combat is paused"),Progress,ProgressBefore);
    Battle.SetPresentationHold(Hold,false);
   }
   else
   {
    Test->TestTrue(TEXT("Warning progresses after resuming combat"),Progress>ProgressBefore);
    if(!Capture(TEXT("FlowerSeedWarningLate.png")))return true;
   }
  }
  else if(Step==15)
  {
   if(Seed.IsValid())return false;
   if(ImpactAt==0.)ImpactAt=World->GetTimeSeconds();
   if(World->GetTimeSeconds()-ImpactAt<.1)return false;
   const auto* Profile=Flower->GetDefinition()->MonsterAttack.Get();
   const double Spacing=FVector::Dist2D(Mode->GetBoard()->CellToWorld({0,0}),Mode->GetBoard()->CellToWorld({0,1}));
   Test->TestTrue(TEXT("Seed damages its target and emits an impact at the matching radius"),
    Hero->GetAttributes()->GetHealth()<HealthBefore&&HasBurst(*World,Profile->SeedImpactEffect,Spacing*Profile->SeedRadiusCells/100.));
   if(!Capture(TEXT("FlowerSeedImpact.png")))return true;
  }
  else
  {
   if(Age<.75)return false;
   Test->TestEqual(TEXT("Short impacts clean up"),CountEffects<AEGPresentationBurst>(World),0);
   Test->AddInfo(FString::Printf(TEXT("Monster projectile cues: %s"),*Directory));
   return true;
  }
  Next(*World);
  return false;
 }
};

class FPardoLandingCueCapture final : public IAutomationLatentCommand
{
 enum class EStep { Deploy, StartCast, FindFlight, Early, Resume, Late, Land, Stamp, After };
 FAutomationTestBase* Test;
 TWeakObjectPtr<AEGChessUnit> Pardo,Enemy;
 TWeakObjectPtr<AEGSkillProjectile> Flight;
 TWeakObjectPtr<AEGDescentRing> Warning;
 TWeakObjectPtr<UNiagaraSystem> LandingSystem;
 FString Directory;
 FVector ImpactPoint=FVector::ZeroVector;
 FGuid Hold=FGuid::NewGuid();
 double Deadline=0.,ResumeAt=0.,CueAt=-1.;
 float HealthBefore=0.f,ExpectedRadius=0.f,PausedProgress=0.f;
 bool bRecast=false;
 EStep Step=EStep::Deploy;

 static float ReadProgress(const UMaterialInstanceDynamic& Material)
 {
  float Progress=-1.f;
  Material.GetScalarParameterValue(FMaterialParameterInfo(TEXT("WarningProgress")),Progress);
  return Progress;
 }

public:
 explicit FPardoLandingCueCapture(FAutomationTestBase* InTest):Test(InTest){}
 bool Update() override
 {
  if(!Deadline)
  {
   Deadline=FPlatformTime::Seconds()+150.;
   Directory=FPaths::ProjectSavedDir()/TEXT("VFXRework20261210/PardoLandingPIE")/FGuid::NewGuid().ToString(EGuidFormats::Digits);
   IFileManager::Get().MakeDirectory(*Directory,true);
  }
  if(FPlatformTime::Seconds()>Deadline)
  {
   Test->AddError(FString::Printf(TEXT("Pardo landing timed out at step %d, recast %d"),int32(Step),int32(bRecast)));
   return true;
  }
  UWorld* World=GEditor?GEditor->PlayWorld.Get():nullptr;
  auto* Mode=World?World->GetAuthGameMode<AEGDemoGameMode>():nullptr;
  auto* View=World&&World->GetGameViewport()?World->GetGameViewport()->Viewport:nullptr;
  if(!Mode||!Mode->BattleRules||!Mode->GetCards()||!Mode->GetBoard()||!View||View->GetSizeXY()!=FIntPoint(1280,720))return false;
  auto& Battle=*Mode->BattleRules;
  const auto Capture=[this,View](const TCHAR* File)
  {
   return SaveCueViewport(*Test,*View,Directory/((bRecast?TEXT("Recast_"):TEXT("First_"))+FString(File)));
  };
  if(Step==EStep::Deploy)
  {
   if(!Mode->CanPrepare()||!Mode->AreStageResourcesReady())return false;
   auto* Cards=Mode->GetCards();
   auto* Card=LoadObject<UEGCardDefinition>(nullptr,TEXT("/Game/Blueprints/Characters/Pardofelis/Data/DA_Card_Pardo"));
   if(!Test->TestTrue(TEXT("Deploy formal Pardo on the production board"),
     IsValid(Card)&&Cards->GrantCard(Card)&&Cards->TryDeployHandCard(Cards->GetHand().Last().InstanceId,{3,1})&&Mode->EnterCombat()))return true;
   Battle.CompleteOpeningForTests();
   Step=EStep::StartCast;
  }
  else if(Step==EStep::StartCast)
  {
   if(!Battle.IsCombatRunning())return false;
   if(!Pardo.IsValid())
   {
    for(auto* Unit:Battle.Units())if(IsValid(Unit))
    {
     Unit->GetCombat()->SetComponentTickEnabled(false);
     Unit->GetHeroSkill()->CancelAction();
     if(Unit->GetDefinition()->HeroKind==EEGHeroKind::Pardofelis)Pardo=Unit;
     if(IEGCombatant::Execute_GetFaction(Unit)==EEGFaction::Enemy)
     {
      if(!Enemy.IsValid())Enemy=Unit;
      else Unit->Destroy();
     }
    }
    if(!Test->TestTrue(TEXT("Production battle has the caster and target"),Pardo.IsValid()&&Enemy.IsValid()))return true;
    Enemy->SetActorLocation(Mode->GetBoard()->CellToWorld({3,3}));
    auto* Attributes=Enemy->GetAbilitySystemComponent();
    Attributes->SetNumericAttributeBase(UEGAttributeSet::GetMaxHealthAttribute(),10000.f);
    Attributes->SetNumericAttributeBase(UEGAttributeSet::GetHealthAttribute(),10000.f);
    Pardo->GetVisiblePresentationMesh()->VisibilityBasedAnimTickOption=EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    if(!Capture(TEXT("Board.png")))return true;
   }
   auto* Skill=Pardo->GetHeroSkill();
   if(Skill->IsBusy())return false;
   auto* C=Pardo->GetCombat();
   C->ResetCombat();C->TickComponent(.001f,LEVELTICK_All,nullptr);
   Skill->CancelAction();
   Pardo->GetAbilitySystemComponent()->SetNumericAttributeBase(UEGAttributeSet::GetManaAttribute(),Pardo->GetAttributes()->GetMaxMana());
   HealthBefore=Enemy->GetAttributes()->GetHealth();
   if(!Test->TestTrue(TEXT("Start Pardo's actual ultimate montage"),Pardo->RequestUltimate()&&Skill->IsBusy()))return true;
   Step=EStep::FindFlight;
  }
  else if(Step==EStep::FindFlight)
  {
   for(TActorIterator<AEGSkillProjectile> It(World);It;++It)
    if(It->Kind==EEGProjectileKind::ThrownSummon&&It->DescentRing.IsValid()){Flight=*It;break;}
   if(!Flight.IsValid())return false;
   if(!Test->TestTrue(TEXT("The release notify launched Can with the correct attack source"),
     Flight->SummonMotion&&Flight->SummonMotion->LandingWarningMaterial&&Flight->SummonMotion->LandingImpactEffect&&
     Flight->Cargo.IsValid()&&Flight->Source.Get()==(bRecast?Flight->Cargo.Get():Pardo.Get())))return true;
   Flight->Cargo->GetCombat()->SetComponentTickEnabled(false);
   Warning=Flight->DescentRing;
   LandingSystem=Flight->SummonMotion->LandingImpactEffect.Get();
   ExpectedRadius=Flight->Source->GetDefinition()->GetSkillRules().AreaRadius;
   Test->TestTrue(TEXT("Throw has a positive damage radius"),ExpectedRadius>1.f);
   Step=EStep::Early;
  }
  else if(Step==EStep::Early||Step==EStep::Resume||Step==EStep::Late)
  {
   if(Step==EStep::Resume&&FPlatformTime::Seconds()<ResumeAt)return false;
   if(!Test->TestTrue(TEXT("Warning survives until the flight resolves"),Flight.IsValid()&&Warning.IsValid()))return true;
   if(Step==EStep::Early&&Flight->Elapsed<.24f)return false;
   if(Step==EStep::Late&&Flight->Elapsed<.27f)return false;
   const auto* Outer=FindObject<UStaticMeshComponent>(Warning.Get(),TEXT("Outer"));
   const auto* MID=Outer?Cast<UMaterialInstanceDynamic>(Outer->GetMaterial(0)):nullptr;
   if(!Test->TestTrue(TEXT("Warning material and border match the authored asset and actual radius"),
     MID&&MID->Parent==Flight->SummonMotion->LandingWarningMaterial&&
     FMath::IsNearlyEqual(Outer->GetRelativeScale3D().X*50.,double(ExpectedRadius),.01)))return true;
   const float Progress=ReadProgress(*MID);
   Test->TestEqual(TEXT("Preview never damages the target"),Enemy->GetAttributes()->GetHealth(),HealthBefore);
   if(Step==EStep::Early)
   {
    if(!Capture(TEXT("Warning.png")))return true;
    ImpactPoint=Flight->Destination;
    if(bRecast){Step=EStep::Land;return false;}
    const auto Original=Flight->CaptureThrownSummonFlight();
    const FVector Offset=(Mode->GetBoard()->CellToWorld({1,0})-Mode->GetBoard()->CellToWorld({0,0}))*.45;
    const FVector NewPoint=Original.Destination+Offset;
    if(!Test->TestTrue(TEXT("Rebase can move the fixed impact location"),
      Flight->RebaseThrownSummon(Original.Location,NewPoint)&&FVector::Dist2D(Warning->GetActorLocation(),NewPoint)<.1))return true;
    Flight->RestoreThrownSummonFlight(Original);
    Test->TestTrue(TEXT("Rolled-back rebase restores position and warning progress"),
     Warning->GetActorLocation().Equals(Original.RingLocation,.1)&&FMath::IsNearlyEqual(ReadProgress(*MID),Progress));
    if(!Test->TestTrue(TEXT("Commit rebase for the landing sample"),Flight->RebaseThrownSummon(Original.Location,NewPoint)))return true;
    ImpactPoint=Flight->Destination;
    PausedProgress=Progress;
    Battle.SetPresentationHold(Hold,true);
    ResumeAt=FPlatformTime::Seconds()+.25;
    Step=EStep::Resume;
   }
   else if(Step==EStep::Resume)
   {
    Test->TestEqual(TEXT("Warning progress freezes while combat is paused"),Progress,PausedProgress);
    Battle.SetPresentationHold(Hold,false);
    Step=EStep::Late;
   }
   else
   {
    Test->TestTrue(TEXT("Countdown resumes at the rebased warning point"),
     Progress>PausedProgress&&FVector::Dist2D(Warning->GetActorLocation(),ImpactPoint)<.1);
    if(!Capture(TEXT("Rebased.png")))return true;
    Step=EStep::Land;
   }
  }
  else if(Step==EStep::Land)
  {
   if(Flight.IsValid())return false;
   if(CueAt<0.)CueAt=World->GetTimeSeconds();
   if(World->GetTimeSeconds()-CueAt<.1)return false;
   int32 Bursts=0;
   for(TActorIterator<AEGPresentationBurst> It(World);It;++It)
    if(const auto* Effect=It->FindComponentByClass<UNiagaraComponent>();Effect&&Effect->GetAsset()==LandingSystem.Get())
    {
     ++Bursts;
     Test->TestTrue(TEXT("Impact matches the last warning position and damage radius"),
      It->GetRoundId()==Battle.GetRoundId()&&FVector::Dist2D(It->GetActorLocation(),ImpactPoint)<.1&&
      FMath::IsNearlyEqual(It->GetActorScale3D().X,double(ExpectedRadius)/100.,.01));
    }
   Test->TestEqual(TEXT("Exactly one authored landing burst"),Bursts,1);
   Test->TestTrue(TEXT("Landing damages the target and removes its warning"),
    !Warning.IsValid()&&Enemy->GetAttributes()->GetHealth()<HealthBefore);
   Test->TestEqual(TEXT("Authored landing leaves no generic ground rings"),CountEffects<AEGDescentRing>(World),0);
   if(!Capture(TEXT("Impact.png")))return true;
   Step=EStep::Stamp;
  }
  else if(Step==EStep::Stamp)
  {
   if(World->GetTimeSeconds()-CueAt<.24)return false;
   if(!Capture(TEXT("Paw.png")))return true;
   Step=EStep::After;
  }
  else
  {
   if(World->GetTimeSeconds()-CueAt<.8)return false;
   for(TActorIterator<AEGPresentationBurst> It(World);It;++It)
    if(const auto* Effect=It->FindComponentByClass<UNiagaraComponent>();Effect&&Effect->GetAsset()==LandingSystem.Get())
     Test->AddError(TEXT("Landing burst outlived its presentation lifetime"));
   if(bRecast)
   {
    Test->AddInfo(FString::Printf(TEXT("Pardo landing cues: %s"),*Directory));
    return true;
   }
   bRecast=true;
   CueAt=-1.;
   Step=EStep::StartCast;
  }
  return false;
 }
};

class FEnemyStageArrivalCapture final : public IAutomationLatentCommand
{
 struct FExpectedPortal
 {
  TWeakObjectPtr<AEGChessUnit> Unit;
  FVector Foot=FVector::ZeroVector;
  FName System;
  float Radius=80.f;
  bool bWasHidden=false;
 };

 FAutomationTestBase* Test;
 TWeakObjectPtr<UEGOpeningPresentation> Opening;
 TArray<FExpectedPortal> Enemies;
 FString Directory;
 FGuid Token=FGuid::NewGuid();
 double Deadline=0.,StartedAt=0.;
 int32 Step=0;

 void CheckVisibility(bool bDuringEntrance) const
 {
  for(const auto& Enemy:Enemies)
   Test->TestTrue(TEXT("Entrance respects the original visibility of each living enemy"),
    Enemy.Unit.IsValid()&&Enemy.Unit->IsHidden()==(bDuringEntrance||Enemy.bWasHidden));
 }

public:
 explicit FEnemyStageArrivalCapture(FAutomationTestBase* InTest):Test(InTest){}
 bool Update() override
 {
  if(!Deadline)
  {
   Deadline=FPlatformTime::Seconds()+150.;
   Directory=FPaths::ProjectSavedDir()/TEXT("VFXRework20261210/EnemyStageArrivalPIE")/FGuid::NewGuid().ToString(EGuidFormats::Digits);
  }
  if(FPlatformTime::Seconds()>Deadline)
  {
   Test->AddError(FString::Printf(TEXT("Enemy stage arrival timed out at step %d"),Step));
   return true;
  }
  UWorld* World=GEditor?GEditor->PlayWorld.Get():nullptr;
  auto* Mode=World?World->GetAuthGameMode<AEGDemoGameMode>():nullptr;
  auto* View=World&&World->GetGameViewport()?World->GetGameViewport()->Viewport:nullptr;
  if(!Mode||!Mode->BattleRules||!Mode->GetBoard()||!Mode->GetCards()||!View||View->GetSizeXY()!=FIntPoint(1280,720))return false;
  auto* Board=Mode->GetBoard();
  auto& Battle=*Mode->BattleRules;
  if(Step==0)
  {
   if(!Mode->CanPrepare()||!Mode->AreStageResourcesReady())return false;
   const auto Hand=Mode->GetCards()->GetHand();
   if(!Test->TestTrue(TEXT("Deploy a unit and start the production board"),
    !Hand.IsEmpty()&&Mode->GetCards()->TryDeployHandCard(Hand[0].InstanceId,{3,1})&&Mode->EnterCombat()))return true;
   Battle.CompleteOpeningForTests();
   ++Step;
  }
  else if(Step==1)
  {
   if(!Battle.IsCombatRunning())return false;
   auto* Definition=LoadObject<UEGHeroDefinition>(nullptr,
    TEXT("/Game/Blueprints/Characters/ElysiaCorruption/Data/ThreeUnits20261101/DA_Corruption"));
   if(!Test->TestNotNull(TEXT("Formal Corruption definition"),Definition))return true;
   FIntPoint BossCell(5,4);
   if(Board->GetOccupant(BossCell))BossCell={6,5};
   auto* Boss=Mode->SpawnBattleSummon(Definition,1,Board->CellToWorld(BossCell),EEGFaction::Enemy);
   if(!Test->TestNotNull(TEXT("Spawn the formal Corruption body beside regular enemies"),Boss))return true;
   for(auto* Unit:Mode->GetCombatUnits())if(IsValid(Unit))
   {
    Unit->GetCombat()->SetComponentTickEnabled(false);
    Unit->GetHeroSkill()->CancelAction();
    if(IEGCombatant::Execute_GetFaction(Unit)!=EEGFaction::Enemy||!Unit->IsAlive_Implementation())continue;
    const auto* Source=Unit->GetDefinition();
    if(!Test->TestNotNull(TEXT("Enemy has production definition"),Source))return true;
    const auto* Profile=Source->MonsterAttack.Get();
    auto& Enemy=Enemies.AddDefaulted_GetRef();
    Enemy.Unit=Unit;Enemy.Foot=Unit->GetActorLocation();
    Enemy.Foot.Z=Board->CellToWorld({0,0}).Z-Board->UnitCenterHeight+5.f;
    Enemy.System=(Profile&&!Source->bEliteEnemy)?TEXT("NS_EnemyStageArrival"):TEXT("NS_CorruptionStageArrival");
    Enemy.Radius=FMath::Clamp(Profile?Profile->BodyRadius:FMath::Max(90.f,Source->GetPresentationPickRadius()),36.f,200.f);
    Enemy.bWasHidden=Unit->IsHidden();
   }
   if(!Test->TestTrue(TEXT("Fixture contains both formal entrance styles"),Enemies.Num()>=3&&
    Enemies.ContainsByPredicate([Boss](const FExpectedPortal& Enemy){return Enemy.Unit.Get()==Boss;})&&
    Enemies.ContainsByPredicate([](const FExpectedPortal& Enemy){return Enemy.System==TEXT("NS_EnemyStageArrival");})))return true;
   auto* AlreadyHidden=Enemies.FindByPredicate([](const FExpectedPortal& Enemy){return Enemy.System==TEXT("NS_EnemyStageArrival");});
   AlreadyHidden->Unit->SetActorHiddenInGame(true);
   AlreadyHidden->bWasHidden=true;
   for(const auto& Path:AEGTeleportVisual::GetPreloadPaths())if(!Test->TestNotNull(*Path.ToString(),Path.TryLoad()))return true;
   FAssetCompilingManager::Get().FinishAllCompilation();
   if(GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();
   Opening=UEGOpeningPresentation::Install(Mode);
   if(!Test->TestNotNull(TEXT("Stage entrance presentation"),Opening.Get()))return true;
   Opening->BeginStageEntrance(Token);
   StartedAt=World->GetTimeSeconds();
   CheckVisibility(true);
   ++Step;
  }
  else if(Step==2||Step==3)
  {
   float Age=-1.f;
   TArray<AEGTeleportVisual*> Portals;
   for(TActorIterator<AEGTeleportVisual> It(World);It;++It)
   {
    if(It->IsActorBeingDestroyed())continue;
    Portals.Add(*It);Age=FMath::Max(Age,It->GetGameTimeSinceCreation());
   }
   if(Age<(Step==2?.18f:.54f))return false;
   CheckVisibility(Step==2);
   Test->TestEqual(TEXT("Exactly one portal per living enemy"),Portals.Num(),Enemies.Num());
   for(const auto& Enemy:Enemies)
   {
    int32 AtFoot=0;
    for(const auto* Portal:Portals)if(Portal->GetActorLocation().Equals(Enemy.Foot,.1))
    {
     ++AtFoot;
     const auto* Effect=Cast<UNiagaraComponent>(Portal->GetRootComponent());
     bool bHasScale=false;
     const float Scale=Effect?Effect->GetVariableFloat(TEXT("User.BoardScale"),bHasScale):0.f;
     Test->TestTrue(TEXT("Portal at the original foot has the expected style and footprint"),
      Effect&&Effect->GetAsset()&&Effect->GetAsset()->GetFName()==Enemy.System&&bHasScale&&
      FMath::IsNearlyEqual(Scale*100.f,Enemy.Radius,.05f));
    }
    Test->TestEqual(TEXT("Every enemy uses its own arrival location"),AtFoot,1);
   }
   if(!SaveCueViewport(*Test,*View,Directory/(Step==2?TEXT("Portals.png"):TEXT("Revealed.png"))))return true;
   ++Step;
  }
  else if(Step==4)
  {
   if(World->GetTimeSeconds()-StartedAt<1.62)return false;
   Test->TestTrue(TEXT("The original stage entrance transaction completes"),Opening->HasCompletedStageEntrance(Token));
   Test->TestEqual(TEXT("Portals expire after the entrance"),CountEffects<AEGTeleportVisual>(World),0);
   Opening->BeginStageEntrance(FGuid::NewGuid());
   ++Step;
  }
  else
  {
   if(CountEffects<AEGTeleportVisual>(World)==0)return false;
   Opening->CancelTransition();
   CheckVisibility(false);
   Test->TestEqual(TEXT("Cancelling destroys all stage portals"),CountEffects<AEGTeleportVisual>(World),0);
   Test->AddInfo(FString::Printf(TEXT("Enemy stage arrival cues: %s"),*Directory));
   return true;
  }
  return false;
 }
};

class FMineCueCapture final : public IAutomationLatentCommand
{
 FAutomationTestBase* Test;
 FString Directory=FPaths::ProjectSavedDir()/TEXT("MineFeedback20261210")/FGuid::NewGuid().ToString(EGuidFormats::Digits);
 TWeakObjectPtr<UEGEnvironmentTrapDefinition> Data;
 TWeakObjectPtr<AEGCorruptionMine> Mine;
 TWeakObjectPtr<AEGChessUnit> Hero;
 TWeakObjectPtr<AEGPresentationBurst> Burst;
 FVector Center=FVector::ZeroVector;
 float CellSpacing=0.f;
 float HealthBefore=0.f;
 float HealthAfter=0.f;
 int32 Step=0;
 double StepAt=0.;
 double Deadline=0.;

 void Advance(const UWorld& World){++Step;StepAt=World.GetTimeSeconds();}
 bool Capture(FViewport& Viewport,const TCHAR* Name)
 {
  return SaveCueViewport(*Test,Viewport,FPaths::ConvertRelativePathToFull(Directory/Name));
 }

public:
 explicit FMineCueCapture(FAutomationTestBase* InTest):Test(InTest){}

 bool Update() override
 {
  if(!Deadline)Deadline=FPlatformTime::Seconds()+120.;
  if(FPlatformTime::Seconds()>Deadline)
  {
   Test->AddError(FString::Printf(TEXT("Mine cue PIE timed out at step %d"),Step));
   return true;
  }
  UWorld* World=GEditor?GEditor->PlayWorld.Get():nullptr;
  auto* Mode=World?World->GetAuthGameMode<AEGDemoGameMode>():nullptr;
  auto* View=World&&World->GetGameViewport()?World->GetGameViewport()->Viewport:nullptr;
  auto* Cards=Mode?Mode->GetCards():nullptr;
  auto* Board=Mode?Mode->GetBoard():nullptr;
  if(!Mode||!Mode->BattleRules||!Board||!Cards||!View||View->GetSizeXY()!=FIntPoint(1280,720))return false;
  const double Elapsed=World->GetTimeSeconds()-StepAt;
  if(Step==0)
  {
   if(!Mode->CanPrepare()||!Mode->AreStageResourcesReady())return false;
   Data=LoadObject<UEGEnvironmentTrapDefinition>(nullptr,TEXT("/Game/Blueprints/Game/Board7x7/DA_CorruptionMine"));
   if(!Test->TestTrue(TEXT("Formal mine has all five presentation bindings"),Data.IsValid()&&
      Data->CoreMesh&&Data->TriggerBorderMaterial&&Data->BlastBorderMaterial&&Data->WarningBorderMaterial&&Data->DetonationEffect))return true;
   Center=Board->CellToWorld({3,3})-FVector(0,0,88);
   CellSpacing=FVector::Dist2D(Board->CellToWorld({0,0}),Board->CellToWorld({0,1}));
   Mine=World->SpawnActor<AEGCorruptionMine>(Center,FRotator::ZeroRotator);
   if(!Test->TestTrue(TEXT("Place mine on formal board"),Mine.IsValid()))return true;
   Mine->Configure(Data.Get(),CellSpacing);
   AEGPresentationBurst::SpawnArea(World,Center,CellSpacing*Data->ExplosionRadiusCells,FGuid(),Data->DetonationEffect);
   FAssetCompilingManager::Get().FinishAllCompilation();
   if(GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();
  }
  else if(Step==1)
  {
   if(Elapsed<.85)return false;
   if(!Test->TestTrue(TEXT("Preparation mine remains dormant"),Mine.IsValid()&&!Mine->bTriggered))return true;
   const auto* Core=FindObject<UStaticMeshComponent>(Mine.Get(),TEXT("Core"));
   const auto* Trigger=FindObject<UStaticMeshComponent>(Mine.Get(),TEXT("TriggerRange"));
   const auto* Blast=FindObject<UStaticMeshComponent>(Mine.Get(),TEXT("ExplosionRange"));
   if(!Test->TestTrue(TEXT("Preparation mesh and borders match the formal data"),
      Core&&Core->GetStaticMesh()==Data->CoreMesh&&Trigger&&Trigger->GetMaterial(0)==Data->TriggerBorderMaterial&&
      Blast&&Blast->GetMaterial(0)==Data->BlastBorderMaterial))return true;
   Test->TestTrue(TEXT("Inner and outer borders use the two authoritative radii"),
    FMath::IsNearlyEqual(Trigger->GetRelativeScale3D().X*50.,double(Data->TriggerRadiusCells*CellSpacing),.01)&&
    FMath::IsNearlyEqual(Blast->GetRelativeScale3D().X*50.,double(Data->ExplosionRadiusCells*CellSpacing),.01));
   if(!Capture(*View,TEXT("Dormant.png")))return true;
   const auto Hand=Cards->GetHand();
   if(!Test->TestTrue(TEXT("Deploy opening card and enter combat"),!Hand.IsEmpty()&&
     Cards->TryDeployHandCard(Hand[0].InstanceId,{3,1})&&Mode->EnterCombat()))return true;
   Mode->BattleRules->CompleteOpeningForTests();
   for(auto* Unit:Mode->BattleRules->Units())if(IsValid(Unit))
   {
    Unit->GetCombat()->SetComponentTickEnabled(false);
    if(IEGCombatant::Execute_GetFaction(Unit)==EEGFaction::Player)Hero=Unit;
   }
   if(!Test->TestTrue(TEXT("Battle has a player unit"),Hero.IsValid()))return true;
  }
  else if(Step==2)
  {
   if(!Mode->BattleRules->IsCombatRunning()||Elapsed<.2)return false;
   Hero->SetActorLocation(Center+FVector(-CellSpacing*.61f,0,88));
   HealthBefore=Hero->GetAttributes()->GetHealth();
   Mine->Arm(Mode->BattleRules);
  }
  else if(Step==3)
  {
   if(Elapsed<.08)return false;
   if(!Test->TestFalse(TEXT("Unit outside trigger radius leaves mine dormant"),Mine->bTriggered))return true;
   // Both endpoints are outside the trigger circle. The segment crosses it and ends inside the blast.
   const float ImpactOffset=(Data->TriggerRadiusCells+Data->ExplosionRadiusCells)*.5f*CellSpacing;
   Hero->SetActorLocation(Center+FVector(ImpactOffset,0,88));
  }
  else if(Step==4)
  {
   if(!Mine.IsValid()||!Mine->bTriggered||Elapsed<.055)return false;
   const auto* Trigger=FindObject<UStaticMeshComponent>(Mine.Get(),TEXT("TriggerRange"));
   const auto* Blast=FindObject<UStaticMeshComponent>(Mine.Get(),TEXT("ExplosionRange"));
   if(!Test->TestTrue(TEXT("Trigger switches to the full-radius warning"),
      Trigger&&!Trigger->IsVisible()&&Blast&&Blast->GetMaterial(0)==Data->WarningBorderMaterial))return true;
   if(!Capture(*View,TEXT("Warning.png")))return true;
  }
  else if(Step==5)
  {
   if(Mine.IsValid())return false;
   const FGuid Round=Mode->BattleRules->GetRoundId();
   for(TActorIterator<AEGPresentationBurst> It(World);It;++It)
   {
    const auto* Effect=It->FindComponentByClass<UNiagaraComponent>();
    if(Effect&&Effect->GetAsset()==Data->DetonationEffect&&It->GetRoundId()==Round)Burst=*It;
   }
   const float BlastScale=Data->ExplosionRadiusCells*CellSpacing/100.f;
   if(!Test->TestTrue(TEXT("Detonation plays its bound system at the blast radius"),Burst.IsValid()&&
      Burst->GetActorLocation().Equals(Center,.1)&&Burst->GetActorScale3D().Equals(FVector(BlastScale),.01)&&
      FMath::IsNearlyEqual(GetBoardCueSpriteScale(*Burst),BlastScale)))return true;
   if(!Test->TestTrue(TEXT("The hit leaves a player recipient"),Hero.IsValid()))return true;
   HealthAfter=Hero->GetAttributes()->GetHealth();
   const FEGCombatResolution& Receipt=Hero->LastCombatResolution;
   Test->TestTrue(TEXT("Environment receipt uses authored damage before defense and matches health loss"),
     Receipt.bEnvironmentDamage&&FMath::IsNearlyEqual(Receipt.RawAmount,Data->Damage,.1f)&&
     HealthAfter<HealthBefore&&FMath::IsNearlyEqual(HealthAfter-HealthBefore,Receipt.HealthDelta,.1f));
  }
  else if(Step==6)
  {
   if(Elapsed<.08)return false;
   if(!Capture(*View,TEXT("Detonation.png")))return true;
  }
  else if(Step==7)
  {
   if(Elapsed<.72)return false;
   Test->TestFalse(TEXT("Detonation cue releases itself"),Burst.IsValid());
   Test->TestTrue(TEXT("A finished mine applies no further damage"),Hero.IsValid()&&
     FMath::IsNearlyEqual(Hero->GetAttributes()->GetHealth(),HealthAfter,.1f));
   return true;
  }
  Advance(*World);
  return false;
 }
};
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGEnemyEffectsGraphical,"ElyGambit.Monsters.Release.ControlledEffectsGraphical",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FEGEnemyEffectsGraphical::RunTest(const FString&)
{
 if(!GEditor||GEditor->PlayWorld){AddError(TEXT("Requires an idle editor"));return false;}
 if(!FApp::CanEverRender()){AddError(TEXT("Requires a rendering RHI"));return false;}
 ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/Assets/Maps/Gameplay/L_ElysianBoard_7x7")));
 ADD_LATENT_AUTOMATION_COMMAND(FEnemyEffectsStartPIE());
 ADD_LATENT_AUTOMATION_COMMAND(FEnemyEffectsCapture(this));
 ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGEncounterCopyManifestationPIE,"ElyGambit.Presentation.EncounterCopyManifestationPIE",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FEGEncounterCopyManifestationPIE::RunTest(const FString&)
{
 if(!GEditor||GEditor->PlayWorld||!FApp::CanEverRender()){AddError(TEXT("Requires an idle rendering editor"));return false;}
 ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/Assets/Maps/Gameplay/L_ElysianBoard_7x7")));
 ADD_LATENT_AUTOMATION_COMMAND(FEnemyEffectsStartPIE());
 ADD_LATENT_AUTOMATION_COMMAND(FEncounterCopyCapture(this));
 ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGPersonalShieldImpactPIE,"ElyGambit.Presentation.PersonalShieldImpactPIE",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FEGPersonalShieldImpactPIE::RunTest(const FString&)
{
 if(!GEditor||GEditor->PlayWorld||!FApp::CanEverRender()){AddError(TEXT("Requires an idle rendering editor"));return false;}
 ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/Assets/Maps/Gameplay/L_ElysianBoard_7x7")));
 ADD_LATENT_AUTOMATION_COMMAND(FEnemyEffectsStartPIE());
 ADD_LATENT_AUTOMATION_COMMAND(FPersonalShieldImpactCapture(this));
 ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGMonsterSupportCuePIE,"ElyGambit.Monsters.Release.SupportCueNiagaraPIE",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FEGMonsterSupportCuePIE::RunTest(const FString&)
{
 if(!GEditor||GEditor->PlayWorld){AddError(TEXT("Requires an idle editor"));return false;}
 if(!FApp::CanEverRender()){AddError(TEXT("Requires a rendering RHI"));return false;}
 ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/Assets/Maps/Gameplay/L_ElysianBoard_7x7")));
 ADD_LATENT_AUTOMATION_COMMAND(FEnemyEffectsStartPIE());
 ADD_LATENT_AUTOMATION_COMMAND(FEnemyEffectsCapture(this,true));
 ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGCoreBoardCuesPIE,"ElyGambit.Presentation.CoreBoardFeedbackPIE",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FEGCoreBoardCuesPIE::RunTest(const FString&)
{
 if(!GEditor||GEditor->PlayWorld){AddError(TEXT("Requires an idle editor"));return false;}
 if(!FApp::CanEverRender()){AddError(TEXT("Requires a rendering RHI"));return false;}
 ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/Assets/Maps/Gameplay/L_ElysianBoard_7x7")));
 ADD_LATENT_AUTOMATION_COMMAND(FEnemyEffectsStartPIE());
 ADD_LATENT_AUTOMATION_COMMAND(FCoreBoardCueCapture(this));
 ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGEnvironmentMineCuePIE,"ElyGambit.Presentation.EnvironmentMinePIE",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FEGEnvironmentMineCuePIE::RunTest(const FString&)
{
 if(!GEditor||GEditor->PlayWorld){AddError(TEXT("Requires an idle editor"));return false;}
 if(!FApp::CanEverRender()){AddError(TEXT("Requires a rendering RHI"));return false;}
 ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/Assets/Maps/Gameplay/L_ElysianBoard_7x7")));
 ADD_LATENT_AUTOMATION_COMMAND(FEnemyEffectsStartPIE());
 ADD_LATENT_AUTOMATION_COMMAND(FMineCueCapture(this));
 ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGMonsterProjectileCuePIE,"ElyGambit.Presentation.MonsterProjectilesPIE",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FEGMonsterProjectileCuePIE::RunTest(const FString&)
{
 if(!GEditor||GEditor->PlayWorld){AddError(TEXT("Requires an idle editor"));return false;}
 if(!FApp::CanEverRender()){AddError(TEXT("Requires a rendering RHI"));return false;}
 ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/Assets/Maps/Gameplay/L_ElysianBoard_7x7")));
 ADD_LATENT_AUTOMATION_COMMAND(FEnemyEffectsStartPIE());
 ADD_LATENT_AUTOMATION_COMMAND(FMonsterProjectileCueCapture(this));
 ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGPardoLandingCuePIE,"ElyGambit.Presentation.PardoLandingPIE",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FEGPardoLandingCuePIE::RunTest(const FString&)
{
 if(!GEditor||GEditor->PlayWorld){AddError(TEXT("Requires an idle editor"));return false;}
 if(!FApp::CanEverRender()){AddError(TEXT("Requires a rendering RHI"));return false;}
 ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/Assets/Maps/Gameplay/L_ElysianBoard_7x7")));
 ADD_LATENT_AUTOMATION_COMMAND(FEnemyEffectsStartPIE());
 ADD_LATENT_AUTOMATION_COMMAND(FPardoLandingCueCapture(this));
 ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGEnemyStageArrivalPIE,"ElyGambit.Presentation.EnemyStageArrivalPIE",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FEGEnemyStageArrivalPIE::RunTest(const FString&)
{
 if(!GEditor||GEditor->PlayWorld){AddError(TEXT("Requires an idle editor"));return false;}
 if(!FApp::CanEverRender()){AddError(TEXT("Requires a rendering RHI"));return false;}
 ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/Assets/Maps/Gameplay/L_ElysianBoard_7x7")));
 ADD_LATENT_AUTOMATION_COMMAND(FEnemyEffectsStartPIE());
 ADD_LATENT_AUTOMATION_COMMAND(FEnemyStageArrivalCapture(this));
 ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());return true;
}
#endif
