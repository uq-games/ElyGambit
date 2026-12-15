#include "Components/EGRunResourceComponent.h"
#include "Algo/AnyOf.h"
#include "Data/EGHeroDefinition.h"
#include "Placement/EGDeploymentPreviewPool.h"
#include "Placement/EGPlacementVisuals.h"
#include "Engine/World.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"

void UEGRunResourceComponent::ReportResourceFailure(const FString& Message)
{
 Error=Message;
 // A formal opening stays gated until the GameMode completes its handoff,
 // even if initial resource discovery finished before the camera transition.
 // Once a run has entered play (or uses immediate sandbox startup), later
 // background failures remain diagnostic and must not revoke scene readiness.
 const bool bRunningBackground=bRunConfigured&&bStartupComplete&&!bFormalOpeningPreload;
 if(!bRunningBackground)
 {
  StartupPhase=EEGRunStartupPhase::Failed;bReady=false;bStartupComplete=false;
 }
 UE_LOG(LogTemp,Error,TEXT("EGResidency %s"),*Error);
 // Shipping omits normal logs; retain the exact failing resource for support.
 const FString DiagnosticDirectory=FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("Diagnostics"));
 IFileManager::Get().MakeDirectory(*DiagnosticDirectory,true);
 FFileHelper::SaveStringToFile(FDateTime::UtcNow().ToIso8601()+TEXT("\n")+Error+TEXT("\n"),
  *FPaths::Combine(DiagnosticDirectory,TEXT("LastResourceFailure.txt")));
}
int32 UEGRunResourceComponent::GetCompletedWork() const
{
 return CompletedResourceCount+DeferredPresentationIndex;
}
int32 UEGRunResourceComponent::GetTotalWork() const { return Handles.Num()+OpeningRequests.Num()+RunDefinitions.Num(); }
FString UEGRunResourceComponent::GetStartupDetail() const
{
 if(!Error.IsEmpty())return StartupPhase==EEGRunStartupPhase::Failed?TEXT("部分资源无法读取，请重试加载"):TEXT("部分资源未加载，游戏继续");
 if(bBackgroundPending)return FString::Printf(TEXT("正在加载角色、动作与特效 · 已完成 %d 项"),GetCompletedWork());
 if(bDeferredPresentations)return FString::Printf(TEXT("正在准备角色显示 · %d / %d"),DeferredPresentationIndex,RunDefinitions.Num());
 return bStartupComplete?TEXT("资源已就绪"):TEXT("正在整理本局资源");
}

AEGPlacementPreview* UEGRunResourceComponent::GetPooledPreview(const UEGHeroDefinition* Hero) const
{
 return PreviewPool?PreviewPool->Find(Hero):nullptr;
}
int32 UEGRunResourceComponent::GetPreviewCount() const {return PreviewPool?PreviewPool->Num():0;}
AEGPlacementPreview* UEGRunResourceComponent::AcquirePreview(UEGHeroDefinition* Hero)
{
 if(!IsValid(Hero)||!GetWorld()||GetWorld()->bIsTearingDown)return nullptr;
 if(auto* Existing=GetPooledPreview(Hero))return Existing;
 if(!PreviewPool)PreviewPool=NewObject<UEGDeploymentPreviewPool>(this);
 auto* Preview=PreviewPool->Acquire(GetWorld(),GetOwner(),Hero);
 if(Preview)RunDefinitions.AddUnique(Hero);
 return Preview;
}
void UEGRunResourceComponent::InitializePresentations()
{
 RunDefinitions=ModelPreloadHeroes;
 // Forms/summons are definitions, not whole skill/FX graphs. Do not walk every soft reference here.
 for(int32 I=0;I<RunDefinitions.Num();++I)
 {
  auto* Hero=RunDefinitions[I].Get();
  if(Hero->EnhancedDefinition)RunDefinitions.AddUnique(Hero->EnhancedDefinition);
  if(Hero->SummonDefinition)RunDefinitions.AddUnique(Hero->SummonDefinition);
 }
 if(IsRunningCommandlet()||!GetWorld()->GetGameViewport())return;
 // The scene prepares its usable models once. No visible rendering cycle or PSO wait is added.
 const auto Definitions=RunDefinitions;
 for(const auto& Hero:Definitions)AcquirePreview(Hero);
 UE_LOG(LogTemp,Display,TEXT("EGPresentationCache scene previews=%d; no startup resource gate"),GetPreviewCount());
}
void UEGRunResourceComponent::PollDeferredPresentations()
{
 if(!bDeferredPresentations||bBackgroundPending||!Error.IsEmpty())return;
 StartupPhase=EEGRunStartupPhase::PreparingPreviews;
 if(IsRunningCommandlet()||!GetWorld()->GetGameViewport())DeferredPresentationIndex=RunDefinitions.Num();
 else if(RunDefinitions.IsValidIndex(DeferredPresentationIndex))
 {
  // A single preview can synchronously instantiate its mesh; never create the
  // entire roster in one frame while the opening animation is visible.
  auto* Hero=RunDefinitions[DeferredPresentationIndex].Get();
  if(IsValid(Hero)&&!Hero->GetMesh().IsNull())
  {
   if(!Hero->GetMesh().Get()||!AcquirePreview(Hero))
   {ReportResourceFailure(TEXT("Opening preview unavailable: ")+Hero->GetPathName());return;}
  }
  ++DeferredPresentationIndex;
 }
 if(DeferredPresentationIndex>=RunDefinitions.Num())
 {
  bDeferredPresentations=false;bReady=true;bStartupComplete=true;
  StartupPhase=EEGRunStartupPhase::Ready;
 }
}
void UEGRunResourceComponent::RequestHeroResources(UEGHeroDefinition* Hero)
{
 if(!bRunConfigured||!IsValid(Hero)||RequiredHeroes.Contains(Hero))return;
 RequiredHeroes.Add(Hero);PendingBackgroundRoots.Add(Hero);bDirty=true;bBackgroundPending=true;
 // Poll waits for the entire previous batch. A new purchase shouldn't have
 // to wait for unrelated FX before it can queue even its first animation.
 // Submit known edges once and keep the root pending for normal discovery
 // and validation (including the distinction between optional and required).
 if(!bFormalOpeningPreload&&Algo::AnyOf(Handles,[](const auto& H){return H.Value&&!H.Value->HasLoadCompleted();}))
 {
  TSet<FSoftObjectPath> Paths;
  ++BackgroundGraphTraversalCount;
  GatherLoadedGraph(Hero,Paths);
  for(const auto& Path:Paths)
   if(!Handles.Contains(Path))
    Handles.Add(Path,UAssetManager::GetStreamableManager().RequestAsyncLoad(Path));
 }
}
void UEGRunResourceComponent::RequestRuntimeAsset(const FSoftObjectPath& Path)
{
 if(!bRunConfigured||!Path.IsValid())return;
 if(const auto* Existing=Handles.Find(Path))
 {
  // An existing handle may have been created by an optional legacy audio
  // edge. A missing or still-loading asset must be checked again as required.
  if(*Existing&&(*Existing)->HasLoadCompleted()&&Path.ResolveObject())return;
 }
 else Handles.Add(Path,UAssetManager::GetStreamableManager().RequestAsyncLoad(Path));
 PendingRuntimeAssets.Add(Path);bDirty=true;bBackgroundPending=true;
}
void UEGRunResourceComponent::PollBackgroundResources()
{
 TRACE_CPUPROFILER_EVENT_SCOPE(EG_BackgroundResourceGraph);
 // Never flush async loading here. Completion/failure is consumed by the GameMode's formal opening gate.
 if(!bDirty&&!bBackgroundPending)return;
 if(bFormalOpeningPreload&&!OpeningRequests.IsEmpty()){SubmitOpeningBatch();return;}
 // During play a single slow handle can span many frames. Avoid resolving
 // every resident path on each poll. Only the opening displays progress.
 if(!bFormalOpeningPreload)
  for(const auto& H:Handles)
   if(H.Value&&!H.Value->HasLoadCompleted())return;
 CompletedResourceCount=0;bool bWaiting=false;
 for(const auto& H:Handles)
 {
  if(H.Value&&!H.Value->HasLoadCompleted())bWaiting=true;
  else ++CompletedResourceCount;
 }
 if(bWaiting)
 {
  // Newly resident definitions expose more soft dependencies. Start those
  // requests before the slowest package in the previous wave completes.
  // A stalled handle cannot trigger repeated walks. Final validation below
  // still requires all requests, including runtime assets, to finish.
  constexpr int32 DiscoveryStride=128;
  if(bFormalOpeningPreload&&!PendingBackgroundRoots.IsEmpty()&&
     (bDirty||CompletedResourceCount-LastOpeningDiscoveryCount>=DiscoveryStride))
   DiscoverOpeningDependencies(true);
  return;
 }
 for(const auto& H:Handles)if(!H.Key.ResolveObject())--CompletedResourceCount;
 for(const auto& Path:PendingRuntimeAssets)
 {
  UObject* Object=Path.ResolveObject();
  if(!Object){if(Error.IsEmpty())ReportResourceFailure(TEXT("Resource unavailable: ")+Path.ToString());}
  else if(auto* Asset=Cast<UDataAsset>(Object))PendingBackgroundRoots.Add(Asset);
 }
 PendingRuntimeAssets.Reset();
 if(bFormalOpeningPreload){DiscoverOpeningDependencies(false);return;}
 bool bAdded=false;
 for(auto Root=PendingBackgroundRoots.CreateIterator();Root;++Root)
 {
  if(!Root->IsValid()){Root.RemoveCurrent();continue;}
  TSet<FSoftObjectPath> Paths,Optional;
  ++BackgroundGraphTraversalCount;
  GatherLoadedGraph(Root->Get(),Paths,nullptr,&Optional);
  bool bRootPending=false;
  for(const auto& Path:Paths)
  {
   auto* Existing=Handles.Find(Path);
   if(!Existing)
   {
    Handles.Add(Path,UAssetManager::GetStreamableManager().RequestAsyncLoad(Path));
    bAdded=true;bRootPending=true;
   }
   else if(*Existing&&!(*Existing)->HasLoadCompleted())bRootPending=true;
  }
  // A newly loaded data asset may reveal more edges on the next traversal.
  if(bRootPending)continue;
  for(const auto& Path:Paths)if(!Path.ResolveObject()&&!Optional.Contains(Path))
  {
   // A configured mesh/animation/effect is required even if it is not a title-screen model.
   // Do not silently enter a run whose skill graphs failed to load.
   if(Error.IsEmpty())ReportResourceFailure(TEXT("Resource unavailable: ")+Path.ToString());
  }
  Root.RemoveCurrent();
 }
 bDirty=false;bBackgroundPending=!PendingBackgroundRoots.IsEmpty();
 if(bAdded)
 {UE_LOG(LogTemp,Display,TEXT("EGBackground roots=%d held=%d formalGate=%d"),RequiredHeroes.Num(),Handles.Num(),bFormalOpeningPreload);return;}
 // Strong handles keep loaded resources for reuse until the world ends; switching cards cannot evict them.
}
