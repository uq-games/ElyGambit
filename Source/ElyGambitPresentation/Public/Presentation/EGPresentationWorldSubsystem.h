#pragma once

#include "CoreMinimal.h"
#include "EGSceneServices.h"
#include "GameplayTagContainer.h"
#include "EGLivePatchProvider.h"
#include "Run/EGRunTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "EGPresentationWorldSubsystem.generated.h"

class ACameraActor;
class AEGChessBoard;
class AEGChessUnit;
class AEGSettlementDirector;
class UEGAudioSubsystem;
class UEGBattleSubsystem;
class UEGOpeningDirector;
class UEGRunDirectorSubsystem;
class UMediaPlayer;
class UMediaTexture;
class UTexture;
class UAudioComponent;
struct FEGCombatResolution;
struct FEGClosingBeat;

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
	int32 MoviesCompleted() const { return CompletedCount; }
	int32 Beat() const { return ClosingIndex; }
	int32 ImpactCount() const;
	bool Streamed() const { return bReady; }
	virtual bool ReturnToTitle() override;
	virtual FSimpleMulticastDelegate& SceneChanged() override { return OnSceneChanged; }
	FSimpleMulticastDelegate OnSceneChanged;

private:
	void Publish(EEGSceneState Next);
	void Shutdown();
	void Disconnect();
	void BeginMenu();
	void LoadTitleActors();
	void HandleSpawn(AActor* Actor);
	void PhaseChanged(EEGRunPhase Previous, EEGRunPhase Next);
	void RequestScene(FGuid Run);
	void AssetsReady(FGuid Run);
	void ResetStage();
	void FitCamera();
	void HandleHit(AEGChessUnit& Source, AEGChessUnit& Target, const FEGCombatResolution& Result);

	bool BeginMovie(UObject* Source);
	bool BeginInterlude(FGuid Token, AEGChessUnit& Actor, FGameplayTag Cue);
	void EndInterlude(FGuid Token);
	void FinishMovie();
	void ResetMovie();
	void BeginFinale();
	void NextBeat();
	void EndFinale();
	void Dialogue(const FEGClosingBeat& Line);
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
	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> Closeup;
	UPROPERTY(Transient)
	TObjectPtr<UMediaPlayer> Media;
	UPROPERTY(Transient)
	TObjectPtr<UMediaTexture> Picture;
	TWeakObjectPtr<UAudioComponent> Voice;
	TWeakObjectPtr<AEGChessBoard> Grid;
	FDelegateHandle SpawnHandle;
	FGuid PauseOwner;
	FIntPoint OutputSize = FIntPoint::ZeroValue;
	int32 OpenedCount = 0;
	int32 CompletedCount = 0;
	int32 ClosingIndex = INDEX_NONE;
	double BeatDeadline = 0.;
	bool bOwnWorldPause = false;
	bool bMovieEnded = false;
	bool bReady = false;
	bool bClosed = false;
	EEGSceneState Current = EEGSceneState::Dormant;
};
