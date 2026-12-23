#pragma once

#include "CoreMinimal.h"
#include "GameplayCueManager.h"
#include "Presentation/EGEncounterAssets.h"
#include "EGScenePreload.generated.h"

class UNiagaraSystem;
class UMaterialInterface;
class UEGRunDirectorSubsystem;
class UEGRunResourceSubsystem;
enum class EEGRunPhase : uint8;

struct FEGLoadFrame
{
	uint64 Frame = MAX_uint64;
	double Milliseconds = 0.;
	int32 Requests = 0;
	int32 Paths = 0;
	int32 Prepared = 0;
};

// Keep GAS tag discovery and dispatch. The world owns the async handles for the relevant notify classes.
UCLASS()
class UEGStreamingCueManager final : public UGameplayCueManager
{
	GENERATED_BODY()
public:
	virtual bool ShouldAsyncLoadRuntimeObjectLibraries() const override { return false; }
};

/** One instance per run. Only presentation knows which assets and render workloads are needed. */
UCLASS()
class UEGScenePreload final : public UObject
{
	GENERATED_BODY()
public:
	void PrimeMenu(UEGRunDirectorSubsystem& InDirector, UEGRunResourceSubsystem& InStream);
	static double BudgetMs(EEGRunPhase Phase, bool bDragging);
	FEGLoadFrame ThisFrame() const { return Stats.Frame == GFrameCounter ? Stats : FEGLoadFrame(); }
	void Start(UEGRunDirectorSubsystem& InDirector, UEGRunResourceSubsystem& InStream);
	void Tick(bool bLoadingCover);
	void SetLoadingScreen(bool bVisible);
	bool ReadyForCombat();
	bool Pending() const;
	bool BoardReady() const { return bBoardReady; }
	bool Failed() const { return bFailed; }
	int32 SystemCount() const { return Systems.Num(); }
	int32 SignetCount() const { return Signets; }

private:
	void AdvanceTitle();
	void Refresh(bool bAllowOffers = false);
	bool IsDragging() const;
	void Issue(TArray<FSoftObjectPath> Batch);
	void Request(TSet<FSoftObjectPath> Paths);
	void Loaded(TArray<FSoftObjectPath> Paths);
	void ResolveBatch(double Deadline);
	void Prepare(double Deadline);
	void CompleteBatch();
	void AddSystem(UNiagaraSystem* System);

	UPROPERTY(Transient)
	TObjectPtr<UEGRunDirectorSubsystem> Director;
	UPROPERTY(Transient)
	TObjectPtr<UEGRunResourceSubsystem> Stream;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UNiagaraSystem>> Systems;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInterface>> Materials;
	FEGLoadFrame Stats;
	TArray<FSoftObjectPath> TitleQueue;
#if WITH_EDITOR
	TSet<FSoftObjectPath> EditorNotifies;
#endif
	TArray<FSoftObjectPath> Queued;
	TArray<FSoftObjectPath> Resident;
	FEGPreloadHistory History;
	FSoftObjectPath MenuRun;
	bool bMenu = false;
	bool bCatalogLoaded = false;
	bool bTitleScheduled = false;
	int32 TitleBatch = 0;
	TWeakObjectPtr<class AWorldSettings> BoostedWorld;
	FGuid Run;
	int64 Revision = INDEX_NONE;
	int32 Stage = 0;
	int32 Signets = 0;
	int32 Submitted = 0;
	int32 SystemIndex = 0;
	int32 MaterialIndex = 0;
	bool bBoardReady = false;
	bool bCheckedOffers = false;
	int32 InFlight = 0;
	bool bPreparing = false;
	bool bFailed = false;
	double Started = 0.;
};
