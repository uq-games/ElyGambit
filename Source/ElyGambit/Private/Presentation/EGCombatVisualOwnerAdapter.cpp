#include "Presentation/EGCombatVisualOwnerAdapter.h"

#include "Actor/EGArtPiece.h"
#include "Character/EGChessUnit.h"
#include "Character/EGVillVEmplacement.h"
#include "Data/EGHeroDefinition.h"
#include "Engine/World.h"
#include "Placement/EGPlacementVisuals.h"

namespace EGCombatVisualOwnerAdapter
{
 bool SuppressSourceEffectTracks(const AActor* Owner)
 {
  const auto* Unit = Cast<AEGChessUnit>(Owner);
  const auto* Piece = Cast<AEGArtPiece>(Owner);
  const auto* Deployment = Cast<AEGDeployedPiece>(Piece);
  const auto* PieceDefinition = Piece ? Piece->HeroVisualDefinition.Get() : nullptr;
  return Cast<AEGVillVEmplacement>(Owner)
   || (Unit && Unit->GetDefinition() && Unit->GetDefinition()->HeroKind == EEGHeroKind::VillV)
   || (PieceDefinition && (PieceDefinition->HeroKind == EEGHeroKind::VillV
    || PieceDefinition->HeroId == TEXT("VillV_Gatling") || PieceDefinition->HeroId == TEXT("VillV_Cannon")))
   || (Deployment && Deployment->PartRole != EEGDeploymentPart::Hero);
 }

 float BodyHoverOffset(const AActor* Owner, const UWorld* World)
 {
  const auto* Unit = Cast<AEGChessUnit>(Owner);
  if (Unit && IEGCombatant::Execute_IsAlive(Unit))
   if (const auto* P = Unit->GetDefinition() ? Unit->GetDefinition()->PresentationDefinition.Get() : nullptr;
    P && (P->HoverHeight > 0 || P->HoverAmplitude > 0))
    return P->HoverHeight + P->HoverAmplitude * FMath::Sin(World->GetTimeSeconds() * 2.f * PI * P->HoverFrequency);
  return 0.f;
 }

 bool HideDeathBody(const AActor* Owner, bool bDriveBodyPose, int32 BodyState, float SourceTime)
 {
  if (bDriveBodyPose && BodyState == 3)
   if (const auto* Unit = Cast<AEGChessUnit>(Owner))
    if (const auto* P = Unit->GetDefinition() ? Unit->GetDefinition()->PresentationDefinition.Get() : nullptr;
     P && P->DeathVisualHideDelay >= 0.f && SourceTime >= P->DeathVisualHideDelay)
     return true;
  return false;
 }
}
