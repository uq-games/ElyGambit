#include "Components/EGRunPerformanceProbe.h"
#include "Game/EGDemoGameMode.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/Button.h"
#include "Components/EGRunResourceComponent.h"
#include "Presentation/EGOpeningPresentation.h"
#include "UI/Widget/EGOpeningWidget.h"
#include "Game/EGCardManager.h"
#include "Game/EGMatchManager.h"
#include "Character/EGChessUnit.h"
#include "Data/EGCardDefinition.h"
#include "AbilitySystem/EGAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "HAL/PlatformMemory.h"
#include "HAL/IConsoleManager.h"
#include "HAL/FileManager.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/CoreDelegates.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/UObjectGlobals.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include "UnrealClient.h"
#include "Diagnostics/EGResourceAuditLibrary.h"
#include "Placement/EGDeploymentBoard.h"

#if !UE_BUILD_SHIPPING
namespace
{
// Opt-in stress case only. Use the normal placement transaction so footprints,
// duplicate heroes and the shop revision are checked by the game itself.
bool FillPerformanceTeam(AEGCardManager& Cards)
{
 const int32 Target=AEGCardManager::PopulationForStage(5);
 if(!Cards.UsesRoundShopRules()||!IsValid(Cards.Board))return false;
 Cards.SetPopulationFloor(Target);
 Cards.AwardGold(100);
 for(int32 Attempt=0;Attempt<12;++Attempt)
 {
  if(Cards.GetPieces().Num()>=Target)return true;
  const auto Offers=Cards.GetShop();
  bool bBought=false;
  for(int32 Slot=0;Slot<Offers.Num()&&!bBought;++Slot)
  {
   const int32 Revision=Cards.GetShopSlotRevision(Slot);
   for(int32 Y=Cards.Board->PlayerRows-1;Y>=0&&!bBought;--Y)
    for(int32 X=0;X<Cards.Board->Columns;++X)
    {
     const FIntPoint Cell(X,Y);
     if(Cards.EvaluateShopPlacement(Slot,Revision,Cell).Action!=EEGPlacementAction::Deploy)continue;
     const FName Offer=GetFNameSafe(Offers[Slot]);
     if(!Cards.TryBuyShopAndDeploy(Slot,Revision,Cell))return false;
     UE_LOG(LogTemp,Display,TEXT("EGProfileTeam bought %s at (%d,%d)"),*Offer.ToString(),X,Y);
     bBought=true;
     break;
    }
  }
  if(!bBought&&!Cards.RefreshShop())return false;
 }
 return Cards.GetPieces().Num()>=Target;
}
}
#endif

UEGRunPerformanceProbe::UEGRunPerformanceProbe(){PrimaryComponentTick.bCanEverTick=true;}
void UEGRunPerformanceProbe::TickComponent(float Delta,ELevelTick Type,FActorComponentTickFunction* Function)
{
 Super::TickComponent(Delta,Type,Function);
#if !UE_BUILD_SHIPPING
 auto* Mode=Cast<AEGDemoGameMode>(GetOwner());if(!Mode)return;const double Now=FPlatformTime::Seconds();
 if(!bOpeningDone&&FParse::Param(FCommandLine::Get(),TEXT("EGProfileOpening")))
 {
  if(!TickOpening(Mode,Now))return;
  bOpeningDone=true;
 }
 if(!bPrepared)
 {
  if(!bScenarioSetup && !Mode->CanPrepare())return;
  if(!bScenarioSetup)
  {
  FParse::Value(FCommandLine::Get(),TEXT("EGProfileOutput="),Folder);
  if(Folder.IsEmpty())Folder=FPaths::ProjectSavedDir()/TEXT("Optimization/StandaloneProfile");
  IFileManager::Get().MakeDirectory(*Folder,true);
  FParse::Value(FCommandLine::Get(),TEXT("EGProfileScenario="),Scenario);
  FParse::Value(FCommandLine::Get(),TEXT("EGProfileQuality="),Quality);
  FParse::Value(FCommandLine::Get(),TEXT("EGProfileSeconds="),Seconds);Seconds=FMath::Clamp(Seconds,5.f,600.f);
  bCleanTiming=FParse::Param(FCommandLine::Get(),TEXT("EGProfileCleanTiming"));
  bNormalHealth=Scenario==TEXT("combat")&&FParse::Param(FCommandLine::Get(),TEXT("EGProfileNormalHealth"));
  float PreparationSeconds=0.f;
  FParse::Value(FCommandLine::Get(),TEXT("EGProfilePrepareSeconds="),PreparationSeconds);
  PrepareUntil=Now+FMath::Clamp(PreparationSeconds,0.f,10.f);
  auto* PC=GetWorld()->GetFirstPlayerController();
  if(PC&&!FParse::Param(FCommandLine::Get(),TEXT("EGProfileKeepFrameLimit")))
  {PC->ConsoleCommand(TEXT("r.VSync 0"));PC->ConsoleCommand(TEXT("t.MaxFPS 0"));}
  if(const auto* Cap=IConsoleManager::Get().FindConsoleVariable(TEXT("t.MaxFPS")))
   UE_LOG(LogTemp,Display,TEXT("EGProfile active t.MaxFPS=%.2f"),Cap->GetFloat());
  if(PC&&Quality==TEXT("performance"))
   for(const TCHAR* Command:{TEXT("sg.ShadowQuality 2"),TEXT("sg.GlobalIlluminationQuality 2"),TEXT("sg.ReflectionQuality 2"),TEXT("sg.PostProcessQuality 2"),TEXT("sg.EffectsQuality 2")})PC->ConsoleCommand(Command);
   bScenarioSetup=true;
  }
  if(Scenario==TEXT("reward") && Mode->GetMatch())
  {
   // The formal empty-board defeat plays settlement and opens the first skip page.
   if(Mode->CanPrepare())Mode->EnterCombat();
   if(Mode->GetMatch()->GetPhase()!=EEGMatchPhase::Reward)return;
  }
  if(Scenario==TEXT("combat"))
  {
   // Profile the opening hand through ordinary deployment. Async loading may span multiple ticks.
   auto* Cards=Mode->GetCards();const auto Hand=Cards->GetHand();
   if(!Hand.IsEmpty())
   {
    const auto Card=Hand[0];
    if(!Card.Definition||!Mode->EnsureHeroResources(Card.Definition->HeroDefinition))return;
    FIntPoint Cell(0,0);bool bFound=false;
    for(int32 Y=0;Y<Cards->Board->PlayerRows&&!bFound;++Y)for(int32 X=0;X<Cards->Board->Columns&&!bFound;++X)
     if(Cards->Board->IsCellAvailable({X,Y})){Cell={X,Y};bFound=true;}
    if(!Cards->TryDeployHandCard(Card.InstanceId,Cell))
    {UE_LOG(LogTemp,Error,TEXT("Performance scenario deployment failed"));SetComponentTickEnabled(false);if(FParse::Param(FCommandLine::Get(),TEXT("EGProfileExit")))FPlatformMisc::RequestExitWithStatus(false,1);}
    return;
   }
   if(FParse::Param(FCommandLine::Get(),TEXT("EGProfileFullTeam"))&&Cards->GetPieces().Num()<AEGCardManager::PopulationForStage(5))
   {
    if(!FillPerformanceTeam(*Cards))
    {
     UE_LOG(LogTemp,Error,TEXT("EGProfileFullTeam could not fill the deployment limit"));
     SetComponentTickEnabled(false);
     if(FParse::Param(FCommandLine::Get(),TEXT("EGProfileExit")))FPlatformMisc::RequestExitWithStatus(false,1);
    }
    return;
   }
   if(Now<PrepareUntil&&Mode->CanPrepare())return;
   if(!Mode->EnterCombat()){UE_LOG(LogTemp,Error,TEXT("Performance scenario combat failed"));SetComponentTickEnabled(false);if(FParse::Param(FCommandLine::Get(),TEXT("EGProfileExit")))FPlatformMisc::RequestExitWithStatus(false,1);return;}
  }
  StartTime=Now;bPrepared=true;return;
 }
 // Controlled long fight. Changes are transient and do not define natural combat performance.
 if(Scenario==TEXT("combat")&&!bNormalHealth&&!bCompleted)
  for(auto* U:Mode->GetCombatUnits())if(U->GetAttributes()->GetMaxHealth()<1000000.f)
  {auto* ASC=U->GetAbilitySystemComponent();ASC->SetNumericAttributeBase(UEGAttributeSet::GetMaxHealthAttribute(),1000000.f);ASC->SetNumericAttributeBase(UEGAttributeSet::GetHealthAttribute(),1000000.f);}
 // Include the opening frames for normal health: a short fight can finish
 // before the long-fight probe's eight-second warm-up would have elapsed.
 if(!bCapturing&&!bCompleted&&(bNormalHealth||Now-StartTime>=8))
 {
  CaptureStart=Now;bCapturing=true;Rows=TEXT("frame,frame_ms,used_physical_bytes,combat_units\n");
  // This global delegate reports game-thread requests, not their duration.
  // Keep logging out of the normal timing runs.
  if(FParse::Param(FCommandLine::Get(),TEXT("EGProfileLogSyncLoads")))
   SyncLoadTrace=FCoreDelegates::OnSyncLoadPackage.AddWeakLambda(this,[this](const FString& Package)
   {
    UE_LOG(LogTemp,Display,TEXT("EGProfileSyncLoad t=%.4f package=%s"),FPlatformTime::Seconds()-CaptureStart,*Package);
   });
  // Screenshot readback and the full texture inventory can stall the first
  // captured frame. Keep both for ordinary audits, opt out for timing runs.
  if(!bCleanTiming)FScreenshotRequest::RequestScreenshot(Folder/TEXT("scene.png"),true,false);
#if CSV_PROFILER
  FCsvProfiler::SetMetadata(TEXT("EGScenario"),*Scenario);FCsvProfiler::SetMetadata(TEXT("EGQuality"),*Quality);
  FCsvProfiler::Get()->BeginCapture(-1,Folder,TEXT("engine.csv"));
#endif
 }
 if(bCapturing)
 {
  if(bNormalHealth&&Mode->GetMatch())
  {
   const auto Phase=Mode->GetMatch()->GetPhase();
   if(LastPhase!=static_cast<int32>(Phase))
   {
    LastPhase=static_cast<int32>(Phase);
    UE_LOG(LogTemp,Display,TEXT("EGProfileNormalHealth frame=%d stage=%d phase=%s"),Frame,Mode->GetMatch()->GetStageNumber(),*UEnum::GetValueAsString(Phase));
   }
  }
  if(Frame==0||Now-LastMemorySample>=1.0){LastMemorySample=Now;Memory=FPlatformMemory::GetStats().UsedPhysical;if(!bCleanTiming)UEGResourceAuditLibrary::CaptureMemorySample(Scenario,Frame==0);}
  Rows+=FString::Printf(TEXT("%d,%.6f,%llu,%d\n"),Frame++,FApp::GetDeltaTime()*1000,Memory,Mode->GetCombatUnits().Num());
  if(Now-CaptureStart>=Seconds)
  {
   StopSyncLoadTrace();
   FFileHelper::SaveStringToFile(Rows,*(Folder/TEXT("frames.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
#if CSV_PROFILER
   FCsvProfiler::Get()->EndCapture();
#endif
   bCapturing=false;bCompleted=true;CompletedTime=Now;
  }
 }
 if(bCompleted&&Now-CompletedTime>5)
 {
  const bool bExit=FParse::Param(FCommandLine::Get(),TEXT("EGProfileExit"));
  // Keep ticking the loader after measurement. An engine shutdown flush
  // during animation postload can race outstanding derived-data requests.
  if(bExit&&GetNumAsyncPackages()>0)
  {
   if(Now-CompletedTime<120.)return;
   UE_LOG(LogTemp,Error,TEXT("Timed out waiting for profile shutdown: %d async packages"),GetNumAsyncPackages());
   SetComponentTickEnabled(false);
   FPlatformMisc::RequestExitWithStatus(false,1);
   return;
  }
  SetComponentTickEnabled(false);
  if(bExit)FPlatformMisc::RequestExit(false);
 }
#endif
}
void UEGRunPerformanceProbe::StopSyncLoadTrace()
{
 if(SyncLoadTrace.IsValid())
 {
  FCoreDelegates::OnSyncLoadPackage.Remove(SyncLoadTrace);
  SyncLoadTrace.Reset();
 }
}
void UEGRunPerformanceProbe::EndPlay(const EEndPlayReason::Type Reason)
{
 StopSyncLoadTrace();
#if CSV_PROFILER
 if(bCapturing)FCsvProfiler::Get()->EndCapture();
#endif
 Super::EndPlay(Reason);
}


#if !UE_BUILD_SHIPPING
// Exercise the actual title button, then let the existing combat probe take over.
bool UEGRunPerformanceProbe::TickOpening(AEGDemoGameMode* Mode,double Now)
{
 if(OpeningStart<0.)
 {
  OpeningStart=Now;
  Folder=FPaths::ProjectSavedDir()/TEXT("Optimization/StandaloneProfile");
  FParse::Value(FCommandLine::Get(),TEXT("EGProfileOutput="),Folder);
  IFileManager::Get().MakeDirectory(*Folder,true);
  OpeningRows=TEXT("time,click_s,frame_ms,phase,packages,completed,total,previews,ready,x,y,z,pitch,yaw,roll,fov\n");
 }
 auto* Presentation=Mode->FindComponentByClass<UEGOpeningPresentation>();
 auto* Resources=Mode->FindComponentByClass<UEGRunResourceComponent>();
 auto* PC=GetWorld()->GetFirstPlayerController();
 auto* View=PC?PC->PlayerCameraManager.Get():nullptr;
 const bool bError=!Presentation||!Resources||!Presentation->GetLoadingError().IsEmpty()||Mode->IsStageEntranceRetryNeeded()||Now-OpeningStart>120.;
 if(!bError&&ClickedAt<0.&&Presentation->IsAwaitingStart())
 {
  TArray<UUserWidget*> Widgets;
  UWidgetBlueprintLibrary::GetAllWidgetsOfClass(this,Widgets,UEGOpeningWidget::StaticClass(),true);
  for(auto* Widget:Widgets)
  {
   auto* Start=Cast<UButton>(Widget->GetWidgetFromName(TEXT("OpeningStart")));
   if(!Start||!Start->IsVisible()||!Start->GetIsEnabled())continue;
   if(ButtonVisibleAt<0.)ButtonVisibleAt=Now;
   if(Now-ButtonVisibleAt>=1.)
   {
    ClickedAt=Now;
    Start->OnClicked.Broadcast();
    UE_LOG(LogTemp,Display,TEXT("EGOpeningProbe start t=%.3f"),Now-OpeningStart);
   }
   break;
  }
 }
 const bool bReady=Mode->CanPrepare();
 const TCHAR* Phase=bError?TEXT("error"):bReady?TEXT("ready"):ClickedAt<0.?(ButtonVisibleAt<0.?TEXT("scene"):TEXT("title")):
  Presentation->IsWaitingForRunResources()?TEXT("wait"):Presentation->IsDeparturePlaying()?TEXT("camera"):
  Presentation->HasCompletedDeparture()?TEXT("entrance"):TEXT("click");
 const FVector P=View?View->GetCameraLocation():FVector::ZeroVector;
 const FRotator R=View?View->GetCameraRotation():FRotator::ZeroRotator;
 const double SinceClick=ClickedAt<0.?-1.:Now-ClickedAt;
 OpeningRows+=FString::Printf(TEXT("%.6f,%.6f,%.4f,%s,%d,%d,%d,%d,%d,%.3f,%.3f,%.3f,%.4f,%.4f,%.4f,%.3f\n"),
  Now-OpeningStart,SinceClick,FApp::GetDeltaTime()*1000.,Phase,GetNumAsyncPackages(),
  Resources?Resources->GetCompletedWork():0,Resources?Resources->GetTotalWork():0,Resources?Resources->GetPreviewCount():0,
  int32(Mode->IsOpeningPreloadReady()),P.X,P.Y,P.Z,R.Pitch,R.Yaw,R.Roll,View?View->GetFOVAngle():0.f);
 if(ButtonVisibleAt>=0.&&FParse::Param(FCommandLine::Get(),TEXT("EGProfileOpeningShots"))&&!FScreenshotRequest::IsScreenshotRequested())
 {
  const double Times[]={-.5,1.,2.,4.,6.,8.,10.,12.,14.,16.};
  if(bReady||(NextOpeningShot<UE_ARRAY_COUNT(Times)&&Now-ButtonVisibleAt-1.>=Times[NextOpeningShot]))
  {
   FScreenshotRequest::RequestScreenshot(Folder/FString::Printf(TEXT("opening_%02d.png"),NextOpeningShot++),true,false);
  }
 }
 if(!bError&&!bReady)return false;
 if(!FFileHelper::SaveStringToFile(OpeningRows,*(Folder/TEXT("opening.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)||bError||ClickedAt<0.)
 {
  UE_LOG(LogTemp,Error,TEXT("EGOpeningProbe failed t=%.3f phase=%s"),Now-OpeningStart,Phase);
  SetComponentTickEnabled(false);
  if(FParse::Param(FCommandLine::Get(),TEXT("EGProfileExit")))FPlatformMisc::RequestExitWithStatus(false,1);
  return false;
 }
 OpeningRows.Reset();
 UE_LOG(LogTemp,Display,TEXT("EGOpeningProbe ready after click=%.3f"),SinceClick);
 return true;
}
#endif
