#pragma once

#if WITH_DEV_AUTOMATION_TESTS
#include "EGUIPlay.h"
#include "GameplayTagContainer.h"

class UEGEconomySubsystem;
class UEGBattleSubsystem;
class UEGCueWorldSubsystem;
class UNiagaraComponent;
class UStaticMeshComponent;
class AEGChessUnit;

// Subscribes to the live visual bus. Samples are aligned with the actual spawn, including the
// second and third rounds of a burst. Camera, effects, meshes, hit results and labels remain live.
class FEGEffectReview
{
public:
	explicit FEGEffectReview(FAutomationTestBase& InTest) : Test(InTest) {}
	~FEGEffectReview();
	bool Configure(const FString& Name, TArray<FName>& Roster);
	void Begin(UWorld& W);
	bool IsBossSet() const { return Set == TEXT("Abyss") || Set == TEXT("Enrage") || Set == TEXT("Mirror"); }
	bool Tick(UWorld& W, UEGEconomySubsystem& Economy, UEGBattleSubsystem& Battle, const TArray<FGuid>& Ids);

private:
	struct FExposure
	{
		FString Name;
		TWeakObjectPtr<UNiagaraComponent> Component;
		double Since, Span;
		int32 Frame = 0;
		double LastCapture = -1.;
		uint64 LastFrame = 0;
	};
	struct FBeat
	{
		int32 Slot;
		FName Method;
		double Wait;
	};
	void Observe(FGameplayTag Tag, UNiagaraComponent* Component, const USceneComponent* LaunchMesh, FName Socket);
	void Strike(FGameplayTag Tag, UNiagaraComponent* Component, float Hold, UNiagaraComponent* Stamp);
	void ProbeCatalog(UWorld& W);
	void Capture(UWorld& W);
	bool SampleShared(FName Step, AEGChessUnit& Unit, AEGChessUnit& Enemy, UEGBattleSubsystem& Battle, float Cell);
	bool Fail(const FString& Reason);

	FAutomationTestBase& Test;
	EGPlay::FImageBatch Images;
	TWeakObjectPtr<UEGCueWorldSubsystem> View;
	TArray<FExposure> Pending;
	TArray<TWeakObjectPtr<UNiagaraComponent>> ConfirmedEffects;
	TArray<TWeakObjectPtr<UStaticMeshComponent>> ConfirmedMeshes;
	TArray<FBeat> Beats;
	TSet<FString> Seen;
	TWeakObjectPtr<AEGChessUnit> TransformingUnit;
	TWeakObjectPtr<UNiagaraComponent> Bubble;
	TWeakObjectPtr<UNiagaraComponent> BrokenFilm;
	uint64 GuardFrame = 0;
	TArray<TWeakObjectPtr<UNiagaraComponent>> EchoWarnings;
	TOptional<FVector> LastMuzzle;
	FName ExpectedShot;
	int32 PairedShots = 0;
	FString Set;
	double Next = 0., Last = 0.;
	int32 Index = 0, Captures = 0;
};
#endif

