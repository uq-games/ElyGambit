#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "EGRunResourceSubsystem.generated.h"

struct FStreamableHandle;
class UEGRunDataAsset;

DECLARE_DELEGATE_OneParam(FEGResourcesReady,bool);

/** World-scoped references. A retiring PIE world never unloads another world's primary objects. */
UCLASS()
class ELYGAMBITGAMEPLAY_API UEGRunResourceSubsystem final : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    bool Request(const UEGRunDataAsset& Run, FEGResourcesReady Ready, bool bBlocking = false);
    bool IsReady() const {return bReady;}
    bool IsLoading() const {return Completion.IsBound() && !bReady;}
    void Release();
    bool Pin(const TArray<FSoftObjectPath>& Paths, FSimpleDelegate Loaded);
    virtual void Deinitialize() override;
private:
    void Complete(uint64 RequestId);
    TSharedPtr<FStreamableHandle> Catalog;
    TArray<TSharedPtr<FStreamableHandle>> Pinned;
    TArray<FSoftObjectPath> Required;
    FEGResourcesReady Completion;
    uint64 Generation = 0;
    bool bReady = false;
};
