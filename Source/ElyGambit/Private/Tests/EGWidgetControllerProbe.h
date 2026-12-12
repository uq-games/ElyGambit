#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "EGWidgetControllerProbe.generated.h"

/** Observes UI events without owning either the controller or its gameplay sources. */
UCLASS(Transient, NotBlueprintable)
class UEGWidgetControllerProbe : public UObject
{
    GENERATED_BODY()
public:
    int32 StatisticsChanges=0;
    UFUNCTION() void StatisticsChanged() { ++StatisticsChanges; }
};
