#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "EGHotUpdateSubsystem.generated.h"

class IHttpRequest;
class SWidget;

UCLASS()
class ELYGAMBIT_API UEGHotUpdateSubsystem final : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
    void SnapshotForRun(int32& StartingGold);
    void RecordOpening(int64 ActualGold);
private:
    void Poll();
    bool Accept(const FString& Body);
    void ShowStatus();
    void Trace(const FString& Event) const;
    FTimerHandle PollTimer;
    TSharedPtr<IHttpRequest, ESPMode::ThreadSafe> Pending;
    TSharedPtr<SWidget> Banner;
    FString Version, Cache;
    int32 Revision = 0;
    int32 Gold = 0;
    int32 RunRevision = -1;
    int32 RunGold = 0;
    bool bEnabled = false;
};
