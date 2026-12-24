#pragma once

#include "Containers/Ticker.h"
#include "Async/Future.h"
#include "EGLivePatchProvider.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "EGLivePatchSubsystem.generated.h"

class IHttpRequest;
namespace EGManifest
{
	class FChannel;
	struct FTitleJob;
}

/** Polling is optional. A blank endpoint still permits local, signed files in Saved/LivePatch. */
UCLASS(Config = Game, DefaultConfig)
class EGLIVEPATCH_API UEGLivePatchSettings final : public UObject
{
	GENERATED_BODY()
public:
	UPROPERTY(Config, EditDefaultsOnly, Category = "Live Patch")
	FString ManifestURL;
	UPROPERTY(Config, EditDefaultsOnly, Category = "Live Patch", meta = (ClampMin = "10", ClampMax = "3600"))
	int32 PollSeconds = 60;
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
	virtual FSimpleMulticastDelegate& PatchChanged() override { return Changed; }
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

private:
	bool AtTitle() const;
	bool Poll(float DeltaSeconds);
	void Publish(EEGManifestState Next);
	bool InspectManifest(TArray<uint8> Body, const FString& URL);
	bool Download(const FString& URL, TSharedPtr<EGManifest::FTitleJob> Picture = {});
	void Prepare(TSharedPtr<EGManifest::FTitleJob> Picture, TArray<uint8> Data = {});
	void OfferPicture(const EGManifest::FTitleJob& Picture);
	void PublishReady();
	FString Location(const TCHAR* Name) const;
	bool bPreview = false;
	TFuture<void> PictureTask;
	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> ActiveTitle;
	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> PendingTitle;
	TSharedPtr<EGManifest::FChannel> Channel;
	TSharedPtr<IHttpRequest, ESPMode::ThreadSafe> InFlight;
	FTSTicker::FDelegateHandle TickHandle;
	FSimpleMulticastDelegate Changed;
	EEGManifestState State = EEGManifestState::Unavailable;
	bool bDispatching = false;
};
