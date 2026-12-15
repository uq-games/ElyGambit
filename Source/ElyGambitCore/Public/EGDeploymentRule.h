#pragma once

#include "CoreMinimal.h"
#include "EGDeploymentRule.generated.h"

/** Index selects the corresponding child asset. The layout is owned by a single roster entry. */
USTRUCT(BlueprintType)
struct ELYGAMBITCORE_API FEGSubUnitPlacement
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly) int32 Slot = INDEX_NONE;
    UPROPERTY(BlueprintReadOnly) FIntPoint Cell = FIntPoint(INDEX_NONE,INDEX_NONE);
    bool operator==(FIntPoint Test) const { return Cell==Test; }
};

/** A stateless rule runs against a copy. Neither planning a purchase nor previewing a copy spawns actors. */
UCLASS(Abstract)
class ELYGAMBITCORE_API UEGDeploymentRule : public UObject
{
    GENERATED_BODY()
public:
    virtual bool Plan(FIntPoint Anchor, int32 Facing, TConstArrayView<FIntPoint> Offsets,
        TConstArrayView<FIntPoint> FreeCells, TArray<FEGSubUnitPlacement>& Out) const
        PURE_VIRTUAL(UEGDeploymentRule::Plan,return false;);
};
