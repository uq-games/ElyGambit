#include "Presentation/EGCorruptionManifestation.h"

#include "Actor/EGBoard.h"
#include "Character/EGChessUnit.h"
#include "Components/StaticMeshComponent.h"
#include "Data/EGHeroDefinition.h"
#include "Data/EGMonsterAttackDefinition.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Game/EGChessGameMode.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraSystem.h"
#include "Presentation/EGPresentationBurst.h"

namespace
{
const FSoftObjectPath RevealPath(TEXT("/Game/Assets/FXs/Shared/BoardPolish20261109/CorruptionManifestation20261210/NS_CorruptionManifest.NS_CorruptionManifest"));
const FSoftObjectPath DissolvePath(TEXT("/Game/Assets/FXs/Shared/BoardPolish20261109/CorruptionManifestation20261210/NS_CorruptionDissolve.NS_CorruptionDissolve"));
const FSoftObjectPath MarkerMesh(TEXT("/Engine/BasicShapes/Plane.Plane"));
const FSoftObjectPath MarkerMaterial(TEXT("/Game/Assets/Environments/Board/Materials/MI_ChessPlacementRing.MI_ChessPlacementRing"));
const FName MarkerTag(TEXT("EGCorruptionCopyMarker"));
}

TArray<FSoftObjectPath> FEGCorruptionManifestation::GetPreloadPaths()
{
 return {RevealPath, DissolvePath, MarkerMesh, MarkerMaterial};
}

UNiagaraSystem* FEGCorruptionManifestation::LoadRevealSystem()
{
 return TSoftObjectPtr<UNiagaraSystem>(RevealPath).LoadSynchronous();
}

UNiagaraSystem* FEGCorruptionManifestation::LoadDissolveSystem()
{
 return TSoftObjectPtr<UNiagaraSystem>(DissolvePath).LoadSynchronous();
}

FVector FEGCorruptionManifestation::GroundPoint(const UWorld& World, FVector UnitCenter)
{
 const auto* Mode = World.GetAuthGameMode<AEGChessGameMode>();
 const auto* Board = Mode ? Mode->GetBoard() : nullptr;
 UnitCenter.Z = Board ? Board->CellToWorld(FIntPoint::ZeroValue).Z - Board->UnitCenterHeight + 5.f : UnitCenter.Z - 83.f;
 return UnitCenter;
}

float FEGCorruptionManifestation::Radius(const UEGHeroDefinition& Definition)
{
 const float BodyRadius = Definition.MonsterAttack ? Definition.MonsterAttack->BodyRadius : Definition.GetPresentationPickRadius();
 return FMath::Clamp(BodyRadius, Definition.MonsterAttack ? 62.f : 90.f, 140.f);
}

void FEGCorruptionManifestation::PresentEncounterCopy(AEGChessUnit& Unit, FGuid Round)
{
 UWorld* World = Unit.GetWorld();
 const auto* Definition = Unit.GetDefinition();
 if (!World || World->GetNetMode() == NM_DedicatedServer || !Round.IsValid() ||
     !Definition || !Unit.IsAlive_Implementation() || !Unit.GetRootComponent()) return;

 const FVector Point = GroundPoint(*World, Unit.GetActorLocation());
 if (auto* System = LoadRevealSystem())
  AEGPresentationBurst::SpawnArea(World, Point, Radius(*Definition), Round, System);

 // Preserve the persistent team-readable indicator on converted hero copies.
 if (Definition->MonsterAttack || !Unit.GetComponentsByTag(UStaticMeshComponent::StaticClass(), MarkerTag).IsEmpty()) return;
 auto* Plane = TSoftObjectPtr<UStaticMesh>(MarkerMesh).LoadSynchronous();
 auto* Ring = TSoftObjectPtr<UMaterialInterface>(MarkerMaterial).LoadSynchronous();
 if (!Plane || !Ring) return;

 auto* Marker = NewObject<UStaticMeshComponent>(&Unit, NAME_None, RF_Transient);
 Unit.AddInstanceComponent(Marker);
 Marker->ComponentTags.Add(MarkerTag);
 Marker->SetStaticMesh(Plane);
 Marker->SetMaterial(0, Ring);
 Marker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
 Marker->SetCanEverAffectNavigation(false);
 Marker->SetCastShadow(false);
 Marker->SetupAttachment(Unit.GetRootComponent());
 Marker->SetRelativeScale3D(FVector(1.1f));
 Marker->RegisterComponent();
 Marker->SetWorldLocation(Point);
 if (auto* Material = Marker->CreateDynamicMaterialInstance(0))
  Material->SetVectorParameterValue(TEXT("Tint"), FLinearColor(.55f, .08f, .85f, .8f));
}
