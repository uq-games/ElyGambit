#include "Presentation/EGTeleportVisual.h"
#include "EGGameConfigDataAsset.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"

namespace
{
FSoftObjectPath ArrivalPath(EEGTeleportStyle Style)
{
 switch(Style)
 {
 case EEGTeleportStyle::Enemy:
  return EGGameData::Resolve(TEXT("NS_EnemyStageArrival"));
 case EEGTeleportStyle::Corruption:
  return EGGameData::Resolve(TEXT("NS_CorruptionStageArrival"));
 default:
  return EGGameData::Resolve(TEXT("NS_StageArrivalV3"));
 }
}
}

TArray<FSoftObjectPath> AEGTeleportVisual::GetPreloadPaths()
{
 return {FSoftObjectPath(ArrivalPath(EEGTeleportStyle::OpeningHero)),EGGameData::Resolve(TEXT("NS_ArrivalFloorV3")),
  FSoftObjectPath(ArrivalPath(EEGTeleportStyle::Enemy)),FSoftObjectPath(ArrivalPath(EEGTeleportStyle::Corruption))};
}

AEGTeleportVisual::AEGTeleportVisual()
{
 PrimaryActorTick.bCanEverTick=false;
 bReplicates=false;
 SetActorEnableCollision(false);
 Arrival=CreateDefaultSubobject<UNiagaraComponent>(TEXT("Arrival"));
 SetRootComponent(Arrival);
 Arrival->SetAutoActivate(false);
 Arrival->SetAutoDestroy(false);
 Floor=CreateDefaultSubobject<UNiagaraComponent>(TEXT("PortalFloor"));
 Floor->SetupAttachment(Arrival);
 Floor->SetAutoActivate(false);
 Floor->SetAutoDestroy(false);
}

void AEGTeleportVisual::Initialize(EEGTeleportStyle Style,float Radius,float Duration)
{
 if(GetNetMode()==NM_DedicatedServer){Destroy();return;}
 auto* System=Cast<UNiagaraSystem>(FSoftObjectPath(ArrivalPath(Style)).TryLoad());
 if(!System){Destroy();return;}
 const float VisualRadius=FMath::Clamp(FMath::IsFinite(Radius)?Radius:80.f,36.f,200.f);
 Arrival->SetAsset(System);
 if(Style==EEGTeleportStyle::OpeningHero)
 {
  Arrival->SetRelativeScale3D(FVector(VisualRadius/80.f));
  if(auto* Aperture=Cast<UNiagaraSystem>(EGGameData::Resolve(TEXT("NS_ArrivalFloorV3")).TryLoad()))
  {
   Floor->SetAsset(Aperture);
   Floor->SetRelativeLocation(FVector(0,0,15));
   Floor->SetVariableLinearColor(TEXT("User.Color"),FLinearColor(.25f,2.f,6.f,1.f));
   Floor->Activate(true);
  }
 }
 else Arrival->SetVariableFloat(TEXT("User.BoardScale"),VisualRadius/100.f);
 Arrival->Activate(true);
 SetLifeSpan(FMath::Max(.2f,Duration));
}
