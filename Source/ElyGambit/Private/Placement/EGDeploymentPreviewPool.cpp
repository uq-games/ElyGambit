#include "Placement/EGDeploymentPreviewPool.h"

#include "Data/EGHeroDefinition.h"
#include "Engine/World.h"
#include "Placement/EGBoardScene.h"
#include "Placement/EGPlacementVisuals.h"

AEGPlacementPreview* UEGDeploymentPreviewPool::Find(const UEGHeroDefinition* Hero) const
{
 const auto* Found=Previews.Find(const_cast<UEGHeroDefinition*>(Hero));
 return Found&&IsValid(*Found)?Found->Get():nullptr;
}

AEGPlacementPreview* UEGDeploymentPreviewPool::Acquire(UWorld* World,AActor* Owner,UEGHeroDefinition* Hero)
{
 if(!IsValid(Hero)||!World||World->bIsTearingDown)return nullptr;
 if(auto* Existing=Find(Hero))return Existing;
 if(Hero->GetMesh().IsNull())return nullptr;
 // Resolve on creation, not during initialization: the controller or its class
 // can become available after the run resource component has been created.
 auto* PC=Cast<AEGBoardPlayerController>(World->GetFirstPlayerController());
 const auto Class=PC&&PC->PreviewClass?PC->PreviewClass.Get():AEGPlacementPreview::StaticClass();
 auto* Preview=World->SpawnActorDeferred<AEGPlacementPreview>(Class,FTransform::Identity,Owner,nullptr,
  ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
 if(!Preview)return nullptr;
 Preview->HeroVisualDefinition=Hero;Preview->SetReplicates(false);
 Preview->FinishSpawning(FTransform::Identity);Preview->HidePreview();
 Previews.Add(Hero,Preview);
 return Preview;
}

void UEGDeploymentPreviewPool::Reset()
{
 for(const auto& Entry:Previews)if(IsValid(Entry.Value))Entry.Value->Destroy();
 Previews.Reset();
}
