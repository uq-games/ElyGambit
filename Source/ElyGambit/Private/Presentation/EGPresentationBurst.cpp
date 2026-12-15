#include "Presentation/EGPresentationBurst.h"
#include "EGGameConfigDataAsset.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"

namespace
{
constexpr float AreaReferenceRadius = 100.f;
constexpr float ImpactLifetime = .65f;
}

AEGPresentationBurst::AEGPresentationBurst()
{
 SetReplicates(false);
 SetActorEnableCollision(false);

 Effect = CreateDefaultSubobject<UNiagaraComponent>(TEXT("Effect"));
 SetRootComponent(Effect);
 Effect->SetAutoActivate(false);

 auto* Impact = IsTemplate() ? nullptr : EGGameData::Load<UNiagaraSystem>(TEXT("NS_CombatImpact"));
 auto* Area = IsTemplate() ? nullptr : EGGameData::Load<UNiagaraSystem>(TEXT("NS_CombatArea"));
 auto* Contact = IsTemplate() ? nullptr : EGGameData::Load<UNiagaraSystem>(TEXT("NS_ContactFlash"));
 auto* Placement = IsTemplate() ? nullptr : EGGameData::Load<UNiagaraSystem>(TEXT("NS_PiecePlacement"));
 auto* Merge = IsTemplate() ? nullptr : EGGameData::Load<UNiagaraSystem>(TEXT("NS_PieceMerge"));
 ImpactSystem = Impact;
 AreaSystem = Area;
 ContactSystem = Contact;
 PlacementSystem = Placement;
 MergeSystem = Merge;
}

AEGPresentationBurst* AEGPresentationBurst::SpawnImpact(UWorld* World, FVector Position, float Scale, FGuid Round,
 UNiagaraSystem* OverrideSystem)
{
 auto* System=OverrideSystem ? OverrideSystem : EGGameData::Load<UNiagaraSystem>(TEXT("NS_CombatImpact"));
 return SpawnSystem(World, Position, System, Scale, ImpactLifetime, Round);
}

AEGPresentationBurst* AEGPresentationBurst::SpawnArea(UWorld* World, FVector Position, float Radius, FGuid Round,
 UNiagaraSystem* OverrideSystem)
{
 auto* System=OverrideSystem ? OverrideSystem : EGGameData::Load<UNiagaraSystem>(TEXT("NS_CombatArea"));
 return SpawnSystem(World, Position, System, Radius / AreaReferenceRadius, ImpactLifetime, Round);
}

AEGPresentationBurst* AEGPresentationBurst::SpawnContact(UWorld* World, FVector Position, FGuid Round)
{
 return SpawnSystem(World, Position, EGGameData::Load<UNiagaraSystem>(TEXT("NS_ContactFlash")), 1.f, .18f, Round);
}

AEGPresentationBurst* AEGPresentationBurst::SpawnPlacement(UWorld* World, FVector Position, float Scale)
{
 return SpawnSystem(World, Position, EGGameData::Load<UNiagaraSystem>(TEXT("NS_PiecePlacement")), Scale, ImpactLifetime, FGuid());
}

AEGPresentationBurst* AEGPresentationBurst::SpawnMerge(UWorld* World, FVector Position)
{
 return SpawnSystem(World, Position, EGGameData::Load<UNiagaraSystem>(TEXT("NS_PieceMerge")), 1.f, ImpactLifetime, FGuid());
}

AEGPresentationBurst* AEGPresentationBurst::SpawnSystem(UWorld* World, FVector Position, UNiagaraSystem* System,
 float Scale, float Lifetime, FGuid Round)
{
 if (!IsValid(World) || World->GetNetMode() == NM_DedicatedServer || !IsValid(System) ||
     Position.ContainsNaN() || !FMath::IsFinite(Scale) || Scale <= 0.f)
 {
  return nullptr;
 }

 FActorSpawnParameters Params;
 Params.ObjectFlags |= RF_Transient;
 auto* Burst = World->SpawnActor<AEGPresentationBurst>(Position, FRotator::ZeroRotator, Params);
 if (!Burst)
 {
  return nullptr;
 }

 Burst->RoundId = Round;
 Burst->SetActorScale3D(FVector(Scale));
 Burst->SetLifeSpan(Lifetime);
 Burst->Effect->SetAsset(System);
 if(!FMath::IsNearlyEqual(Scale,1.f))Burst->Effect->SetVariableFloat(TEXT("User.BoardScale"),Scale);
 Burst->Effect->Activate();
 return Burst;
}

namespace
{
void ApplyRingMaterial(UStaticMeshComponent* Component,UMaterialInterface* Material,const FLinearColor& Tint)
{
 if(!Component)return;
 if(Material)Component->SetMaterial(0,Material);
 if(auto* MID=Component->CreateDynamicMaterialInstance(0))
 {
  // Placement/skill materials expose the tint under a few common names; setting
  // all of them is harmless for materials that ignore the parameter.
  MID->SetVectorParameterValue(TEXT("Color"),Tint);
  MID->SetVectorParameterValue(TEXT("Tint"),Tint);
  MID->SetVectorParameterValue(TEXT("BaseColor"),Tint);
 }
}
}

AEGDescentRing::AEGDescentRing()
{
 PrimaryActorTick.bCanEverTick=true;
 SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
 auto* Plane = IsTemplate() ? nullptr : EGGameData::Load<UStaticMesh>(TEXT("Plane"));
 auto* DefaultRing = IsTemplate() ? nullptr : EGGameData::Load<UMaterialInterface>(TEXT("MI_ChessPlacementRing"));
 auto Make=[this,Plane,DefaultRing](const TCHAR* Name)
 {
  auto* Component=CreateDefaultSubobject<UStaticMeshComponent>(Name);
  Component->SetupAttachment(GetRootComponent());
  Component->SetStaticMesh(Plane);
  if(DefaultRing)Component->SetMaterial(0,DefaultRing);
  Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  Component->SetCastShadow(false);
  Component->SetRelativeLocation(FVector(0,0,2));
  return Component;
 };
 Outer=Make(TEXT("Outer"));
 Inner=Make(TEXT("Inner"));
 SetActorEnableCollision(false);
}
AEGDescentRing* AEGDescentRing::SpawnTelegraph(UWorld* World,FVector Position,UMaterialInterface* Material,float InRadius,float InDuration)
{
 if(!World||World->GetNetMode()==NM_DedicatedServer||InRadius<=1.f||InDuration<=0.f)return nullptr;
 auto* Ring=World->SpawnActor<AEGDescentRing>(Position,FRotator::ZeroRotator);
 if(!Ring)return nullptr;
 Ring->bShockwave=false;Ring->Radius=InRadius;Ring->Duration=InDuration;
 Ring->SetLifeSpan(InDuration+.25f);
 ApplyRingMaterial(Ring->Outer,Material,FLinearColor(1.f,.78f,.34f,1.f));
 ApplyRingMaterial(Ring->Inner,Material,FLinearColor(1.f,.92f,.66f,1.f));
 Ring->Outer->SetRelativeScale3D(FVector(InRadius/50.f,InRadius/50.f,1));
 Ring->Inner->SetRelativeScale3D(FVector(InRadius/50.f*.05f,InRadius/50.f*.05f,1));
 return Ring;
}
AEGDescentRing* AEGDescentRing::SpawnTrackedTelegraph(UWorld* World,FVector Position,UMaterialInterface* Material,float InRadius)
{
 if(!World||World->GetNetMode()==NM_DedicatedServer||!Material||!FMath::IsFinite(InRadius)||InRadius<=1.f)return nullptr;
 auto* Ring=World->SpawnActor<AEGDescentRing>(Position,FRotator::ZeroRotator);
 if(!Ring)return nullptr;
 Ring->ProgressMaterial=Ring->Outer->CreateDynamicMaterialInstance(0,Material);
 if(!Ring->ProgressMaterial){Ring->Destroy();return nullptr;}
 Ring->Inner->SetVisibility(false);
 Ring->Outer->SetRelativeScale3D(FVector(InRadius/50.f,InRadius/50.f,1));
 Ring->SetActorTickEnabled(false);
 Ring->SetWarningProgress(0.f);
 return Ring;
}
void AEGDescentRing::SetWarningProgress(float Progress)
{
 if(ProgressMaterial)ProgressMaterial->SetScalarParameterValue(TEXT("WarningProgress"),FMath::Clamp(Progress,0.f,1.f));
}
AEGDescentRing* AEGDescentRing::SpawnShockwave(UWorld* World,FVector Position,UMaterialInterface* Material,float InRadius,float InDuration)
{
 if(!World||World->GetNetMode()==NM_DedicatedServer||InRadius<=1.f||InDuration<=0.f)return nullptr;
 auto* Ring=World->SpawnActor<AEGDescentRing>(Position,FRotator::ZeroRotator);
 if(!Ring)return nullptr;
 Ring->bShockwave=true;Ring->Radius=InRadius;Ring->Duration=InDuration;
 Ring->SetLifeSpan(InDuration+.1f);
 ApplyRingMaterial(Ring->Outer,Material,FLinearColor(1.f,.86f,.55f,1.f));
 Ring->Inner->SetVisibility(false);
 Ring->Outer->SetRelativeScale3D(FVector(InRadius/50.f*.2f,InRadius/50.f*.2f,1));
 return Ring;
}
void AEGDescentRing::Tick(float DeltaSeconds)
{
 Super::Tick(DeltaSeconds);
 Age+=DeltaSeconds;
 const float T=FMath::Clamp(Age/FMath::Max(.01f,Duration),0.f,1.f);
 if(bShockwave)
 {
  // Fast ease-out expansion, then a brief hold before the lifespan ends.
  const float Ease=1.f-FMath::Pow(1.f-T,2.2f);
  const float Width=Radius/50.f*FMath::Lerp(.2f,1.12f,Ease);
  Outer->SetRelativeScale3D(FVector(Width,Width,1));
  Outer->SetVisibility(T<.96f);
  return;
 }
 const float Base=Radius/50.f;
 const float Pulse=1.f+.035f*FMath::Sin(Age*20.f);
 Outer->SetRelativeScale3D(FVector(Base*Pulse,Base*Pulse,1));
 const float Grow=FMath::Clamp(T*1.04f,0.f,1.f);
 Inner->SetRelativeScale3D(FVector(FMath::Max(.03f,Base*Grow),FMath::Max(.03f,Base*Grow),1));
 Inner->SetVisibility(Grow<.985f);
 Outer->SetVisibility(true);
}

void AEGDescentRing::SetTint(const FLinearColor& Color)
{
 for(auto* Component:{Outer.Get(),Inner.Get()})
  if(auto* MID=Cast<UMaterialInstanceDynamic>(Component->GetMaterial(0)))
  {MID->SetVectorParameterValue(TEXT("Tint"),Color);MID->SetVectorParameterValue(TEXT("Color"),Color);}
}
