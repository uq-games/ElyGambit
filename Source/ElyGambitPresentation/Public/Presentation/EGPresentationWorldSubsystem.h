#pragma once

#include "CoreMinimal.h"
#include "EGSceneServices.h"
#include "GameplayTagContainer.h"
#include "EGLivePatchProvider.h"
#include "Run/EGRunTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "EGPresentationWorldSubsystem.generated.h"

class UEGScenePreload;
class ACameraActor;
class AEGChessBoard;
class AEGChessPlayerController;
class FEGAvatarRig;
struct FEGDragPreview;
class UEGHeroDataAsset;
class AEGChessUnit;
class AEGSettlementDirector;
class UEGAudioSubsystem;
class UEGBattleSubsystem;
class UEGOpeningDirector;
class UEGRunDirectorSubsystem;
class UMediaPlayer;
class UMediaTexture;
class UTexture;
struct FEGCombatResolution;

/** Presentation binds only to the integrated title/board world. Isolated gameplay worlds remain independent. */
UCLASS()
class ELYGAMBITPRESENTATION_API UEGPresentationWorldSubsystem final : public UTickableWorldSubsystem,
																	  public IEGTitleBoundary,
																	  public IEGSceneProvider
{
	GENERATED_BODY()
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void OnWorldBeginPlay(UWorld& World) override;
	virtual void OnWorldEndPlay(UWorld& World) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

	virtual bool IsAtTitle() const override;
	UFUNCTION(BlueprintPure)
	virtual EEGSceneState State() const override { return Current; }
	UFUNCTION(BlueprintCallable)
	virtual bool StartGame() override;
	UFUNCTION(BlueprintCallable)
	virtual bool Skip() override;
	UFUNCTION(BlueprintPure)
	virtual UTexture* MovieFrame() const override;
	UFUNCTION(BlueprintPure)
	virtual bool IsBlocking() const override;
	UFUNCTION(BlueprintPure)
	virtual FText Speaker() const override;
	UFUNCTION(BlueprintPure)
	virtual FText Subtitle() const override;
	int32 MoviesOpened() const { return OpenedCount; }
	int32 MoviesStarted() const { return StartedCount; }
	int32 MoviesCompleted() const { return CompletedCount; }
	int32 ImpactCount() const;
	virtual float SettlementImpactAge() const override;
	virtual bool CanSkipSettlement() const override;
	bool OrbitArrived() const { return bOrbitArrived; }
	AEGChessUnit* ActiveMerge() const;
	AActor* ActivePreview() const { return PreviewActor.Get(); }
	bool Streamed() const { return bRunAssetsReady; }
	int32 WarmSystemCount() const;
	int32 WarmSignetCount() const;
	bool HasPendingEffects() const;
	virtual bool ReturnToTitle() override;
	virtual FSimpleMulticastDelegate& SceneChanged() override { return OnSceneChanged; }
	FSimpleMulticastDelegate OnSceneChanged;

private:
	void Publish(EEGSceneState Next);
	void Shutdown();
	void SetPreviewController(AEGChessPlayerController* Player);
	void TickPreview(float DeltaSeconds);
	void PreviewDrop(const FEGDragPreview* Preview);
	void ShowGhost(const UEGHeroDataAsset& Hero, FVector Ground);
	void ReleaseGhost();
	void ClearPreview();
	void HighlightMerge(AEGChessUnit* Target, bool bNear);
	TWeakObjectPtr<AEGChessUnit> MergeFocus;
	TWeakObjectPtr<class UPointLightComponent> MergeLight;
	TWeakObjectPtr<class UStaticMeshComponent> MergeRing;
	float MergeSize = 1.f;
	TWeakObjectPtr<AEGChessPlayerController> PreviewController;
	TWeakObjectPtr<AActor> PreviewActor;
	TWeakObjectPtr<const UEGHeroDataAsset> PreviewHero;
	TWeakObjectPtr<class USkeletalMeshComponent> PreviewBody;
	TSharedPtr<FEGAvatarRig> PreviewRig;
	void Disconnect();
	void BeginMenu();
	void LoadTitleActors();
	void HandleSpawn(AActor* Actor);
	void PhaseChanged(EEGRunPhase Previous, EEGRunPhase Next);
	void RequestScene(FGuid Run);
	void FinishStreaming();
	UPROPERTY(Transient)
	TObjectPtr<UEGScenePreload> Preload;
	TSharedPtr<struct FEGFrameRecorder> Recorder;
	FDelegateHandle EndFrameHandle;
	void EndFrame();
	void ResetStage();
	void FitCamera();
	void UpdateRewards(EEGRunPhase Previous, EEGRunPhase Next);
	void RewardCue(FName Id, float Strength, bool bImpression = false);
	FName PendingImpression;
	uint64 ImpressionFrame = 0;
	void ShopEvent(int64 Revision, EEGOrder Order);
	TMap<FName, int32> LastSavings;
	void HandleHit(AEGChessUnit& Source, AEGChessUnit& Target, const FEGCombatResolution& Result);

	bool BeginMovie(UObject* Source);
	bool BeginInterlude(FGuid Token, AEGChessUnit& Actor, FGameplayTag Cue);
	void EndInterlude(FGuid Token);
	void FinishMovie();
	void AttachMovie();
	void DetachMovie();
	void ResetMovie();
	UFUNCTION()
	void MovieStarted();
	UFUNCTION()
	void MovieOpened(FString Address);
	UFUNCTION()
	void MovieFailed(FString Address);
	UFUNCTION()
	void MovieFinished();

	UPROPERTY(Transient)
	TObjectPtr<UEGRunDirectorSubsystem> Director;
	UPROPERTY(Transient)
	TObjectPtr<UEGBattleSubsystem> Battle;
	UPROPERTY(Transient)
	TObjectPtr<UEGAudioSubsystem> Audio;
	UPROPERTY(Transient)
	TObjectPtr<UEGOpeningDirector> Opening;
	UPROPERTY(Transient)
	TObjectPtr<AEGSettlementDirector> Masters;
	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> Tactical;
	// Between completed interludes a run can retain one stopped decoder. The
	// texture and callback bindings belong only to the active pause token.
	UPROPERTY(Transient)
	TObjectPtr<UMediaPlayer> Media;
	UPROPERTY(Transient)
	TObjectPtr<UMediaTexture> Picture;
	TWeakObjectPtr<AEGChessBoard> Grid;
	FDelegateHandle SpawnHandle;
	FGuid PauseOwner;
	FIntPoint OutputSize = FIntPoint::ZeroValue;
	bool bFinalFraming = false;
	double FrameBlendBirth = -1.;
	FVector FrameFrom = FVector::ZeroVector;
	FVector FrameTo = FVector::ZeroVector;
	int32 OpenedCount = 0;
	int32 StartedCount = 0;
	int32 CompletedCount = 0;
	double BeatDeadline = 0.;
	bool bOwnWorldPause = false;
	enum class EMovieResult : uint8
	{
		Pending,
		Completed,
		Failed
	};
	EMovieResult MovieResult = EMovieResult::Pending;
	void StartOrbit(FGuid Run);
	FGuid OpeningRun;
	bool bOrbitArrived = false;
	bool bRunAssetsReady = false;
	bool bClosed = false;
	EEGSceneState Current = EEGSceneState::Dormant;
};
