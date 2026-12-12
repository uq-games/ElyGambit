#pragma once

#include "CoreMinimal.h"

class AActor;
class UWorld;

/** Translates the current owner into presentation decisions without retaining gameplay state. */
namespace EGCombatVisualOwnerAdapter
{
 // Resolve at assembly rebuild, matching the lifetime of the source-effect track list.
 bool SuppressSourceEffectTracks(const AActor* Owner);

 // These are sampled during evaluation; death and unit configuration may change at runtime.
 float BodyHoverOffset(const AActor* Owner, const UWorld* World);
 bool HideDeathBody(const AActor* Owner, bool bDriveBodyPose, int32 BodyState, float SourceTime);
}
