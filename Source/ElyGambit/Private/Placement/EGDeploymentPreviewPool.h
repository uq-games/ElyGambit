#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "EGDeploymentPreviewPool.generated.h"

class AActor;
class AEGPlacementPreview;
class UEGHeroDefinition;
class UWorld;

/** World-bound, cosmetic actor ownership. This object never starts loads or ticks. */
UCLASS(Transient)
class UEGDeploymentPreviewPool : public UObject
{
 GENERATED_BODY()
public:
 AEGPlacementPreview* Find(const UEGHeroDefinition* Hero) const;
 AEGPlacementPreview* Acquire(UWorld* World,AActor* Owner,UEGHeroDefinition* Hero);
 int32 Num() const { return Previews.Num(); }
 void Reset();

private:
 // The component owns this pool; it in turn keeps the definitions and their previews
 // visible to GC until the world/explicit reset destroys the actors.
 UPROPERTY(Transient) TMap<TObjectPtr<UEGHeroDefinition>,TObjectPtr<AEGPlacementPreview>> Previews;
};
