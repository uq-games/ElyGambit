#include "Presentation/EGCorruptionMarkVisual.h"

#include "Camera/PlayerCameraManager.h"
#include "Character/EGChessUnit.h"
#include "Components/CapsuleComponent.h"
#include "Components/EGBattleContextComponent.h"
#include "Components/MaterialBillboardComponent.h"
#include "Engine/World.h"
#include "Interaction/EGCombatant.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraSystem.h"
#include "Presentation/EGCorruptionManifestation.h"

namespace
{
const FSoftObjectPath CounterPath(TEXT("/Game/Assets/FXs/Characters/ElysiaCorruption/EliteBoss20261107/MarkFeedback20261210/M_CorruptionMarkCounter.M_CorruptionMarkCounter"));
const FSoftObjectPath DetonationPath(TEXT("/Game/Assets/FXs/Characters/ElysiaCorruption/EliteBoss20261107/MarkFeedback20261210/NS_CorruptionMarkDetonation.NS_CorruptionMarkDetonation"));
}

AEGCorruptionMarkVisual::AEGCorruptionMarkVisual()
{
 PrimaryActorTick.bCanEverTick=true;
 PrimaryActorTick.TickGroup=TG_PostUpdateWork;
 SetReplicates(false);
 SetActorEnableCollision(false);

 Counter=CreateDefaultSubobject<UMaterialBillboardComponent>(TEXT("MarkCounter"));
 SetRootComponent(Counter);
 Counter->SetCollisionEnabled(ECollisionEnabled::NoCollision);
 Counter->SetCanEverAffectNavigation(false);
 Counter->SetCastShadow(false);
}

TArray<FSoftObjectPath> AEGCorruptionMarkVisual::GetPreloadPaths()
{
 return {CounterPath,DetonationPath};
}

UNiagaraSystem* AEGCorruptionMarkVisual::LoadDetonationSystem()
{
 return TSoftObjectPtr<UNiagaraSystem>(DetonationPath).LoadSynchronous();
}

AEGCorruptionMarkVisual* AEGCorruptionMarkVisual::Spawn(AEGChessUnit& Source,AEGChessUnit& Target,
 UEGBattleContextComponent& Battle,FGuid Round)
{
 UWorld* World=Source.GetWorld();
 if(!World||World!=Target.GetWorld()||World->GetNetMode()==NM_DedicatedServer||
    !Round.IsValid()||Battle.GetRoundId()!=Round||!Battle.IsCombatRunning()||
    !IEGCombatant::Execute_IsAlive(&Source)||!IEGCombatant::Execute_IsAlive(&Target))return nullptr;
 auto* Material=TSoftObjectPtr<UMaterialInterface>(CounterPath).LoadSynchronous();
 if(!Material)return nullptr;

 FActorSpawnParameters Params;
 Params.Owner=&Source;
 Params.ObjectFlags|=RF_Transient;
 auto* Visual=World->SpawnActor<AEGCorruptionMarkVisual>(Target.GetActorLocation(),FRotator::ZeroRotator,Params);
 if(!Visual)return nullptr;
 Visual->TrackedTarget=&Target;
 Visual->BattleContext=&Battle;
 Visual->RoundId=Round;
 Visual->CounterMaterial=UMaterialInstanceDynamic::Create(Material,Visual);
 if(!Visual->CounterMaterial){Visual->Destroy();return nullptr;}
 // Material billboards map BaseSizeX to camera up and BaseSizeY to camera right.
 constexpr float ScreenHalfHeight=.014f;
 constexpr float ScreenHalfWidth=.052f;
 Visual->Counter->AddElement(Visual->CounterMaterial,nullptr,true,ScreenHalfHeight,ScreenHalfWidth,nullptr);
 Visual->UpdateAnchor();
 return Visual;
}

void AEGCorruptionMarkVisual::SetStacks(int32 Stacks,int32 Threshold)
{
 if(!IsValid(CounterMaterial))return;
 const int32 Limit=FMath::Max(1,Threshold);
 CounterMaterial->SetScalarParameterValue(TEXT("Stacks"),float(FMath::Clamp(Stacks,0,Limit)));
 CounterMaterial->SetScalarParameterValue(TEXT("Limit"),float(Limit));
}

void AEGCorruptionMarkVisual::Tick(float DeltaSeconds)
{
 Super::Tick(DeltaSeconds);
 const auto* Target=TrackedTarget.Get();
 const auto* MarkOwner=Cast<AEGChessUnit>(GetOwner());
 if(!Target||!MarkOwner||!BattleContext.IsValid()||!BattleContext->IsBattleActive()||BattleContext->GetRoundId()!=RoundId||
    !IEGCombatant::Execute_IsAlive(Target)||!IEGCombatant::Execute_IsAlive(MarkOwner))
 {
  Destroy();
  return;
 }
 UpdateAnchor();
}

void AEGCorruptionMarkVisual::UpdateAnchor()
{
 auto* Target=TrackedTarget.Get();
 const auto* Capsule=Target->GetCapsuleComponent();
 const float Radius=Capsule?Capsule->GetScaledCapsuleRadius():55.f;
 const FVector Center=Target->GetActorLocation();
 const auto* Camera=UGameplayStatics::GetPlayerCameraManager(this,0);
 const FVector TowardCamera=Camera?(Camera->GetCameraLocation()-Center).GetSafeNormal2D():FVector::ZeroVector;
 const FVector Floor=FEGCorruptionManifestation::GroundPoint(*GetWorld(),Center);
 SetActorLocation(Floor+TowardCamera*FMath::Max(136.f,Radius+70.f)+FVector(0,0,76.f));
 Counter->SetVisibility(!Target->IsHidden());
}
