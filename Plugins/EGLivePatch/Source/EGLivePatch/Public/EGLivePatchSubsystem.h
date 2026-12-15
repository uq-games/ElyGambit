#pragma once

#include "Containers/Ticker.h"
#include "EGLivePatchProvider.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "EGLivePatchSubsystem.generated.h"

class IHttpRequest;
namespace EGManifest {class FChannel;}

/** Polling is optional. A blank endpoint still permits local, signed files in Saved/LivePatch. */
UCLASS(Config=Game,DefaultConfig)
class EGLIVEPATCH_API UEGLivePatchSettings final : public UObject
{
    GENERATED_BODY()
public:
    UPROPERTY(Config,EditDefaultsOnly,Category="Live Patch") FString ManifestURL;
    UPROPERTY(Config,EditDefaultsOnly,Category="Live Patch",meta=(ClampMin="10",ClampMax="3600")) int32 PollSeconds=60;
};

/** One channel per local game instance. No request or mutable file is handed to Gameplay. */
UCLASS()
class EGLIVEPATCH_API UEGLivePatchSubsystem final : public UGameInstanceSubsystem, public IEGLivePatchProvider
{
    GENERATED_BODY()
public:
    virtual FEGRunConfigSnapshot CaptureRunConfig() const override;
    virtual FEGLivePatchStatus ReadPatchStatus() const override;
    virtual bool RequestManifest() override;
    virtual bool ConfirmManifest(int32 ExpectedRevision) override;
    virtual FSimpleMulticastDelegate& PatchChanged() override {return Changed;}
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;

private:
    bool AtTitle() const;
    bool Poll(float DeltaSeconds);
    void Publish(EEGManifestState Next);
    FString Location(const TCHAR* Name) const;
    TSharedPtr<EGManifest::FChannel> Channel;
    TSharedPtr<IHttpRequest,ESPMode::ThreadSafe> InFlight;
    FTSTicker::FDelegateHandle TickHandle;
    FSimpleMulticastDelegate Changed;
    EEGManifestState State=EEGManifestState::Unavailable;
    bool bDispatching=false;
};
