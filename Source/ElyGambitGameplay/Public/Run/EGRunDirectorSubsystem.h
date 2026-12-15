#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Run/EGRunPhaseClock.h"
#include "Run/EGStigmataSubsystem.h"
#include "EGRunDirectorSubsystem.generated.h"

class UEGEconomySubsystem;
class UEGBattleSubsystem;
class UEGRunResourceSubsystem;

DECLARE_MULTICAST_DELEGATE_TwoParams(FEGPhaseChanged,EEGRunPhase,EEGRunPhase);
DECLARE_MULTICAST_DELEGATE_OneParam(FEGOpeningRequested,FGuid);
DECLARE_MULTICAST_DELEGATE_OneParam(FEGClockChanged,const FEGPhaseClockView&);

/** The only writer of the campaign phase and checkpoint. The view only sends revisioned commands. */
UCLASS()
class ELYGAMBITGAMEPLAY_API UEGRunDirectorSubsystem final : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual TStatId GetStatId() const override;

    bool StartCampaign();
    bool BeginRun(const UEGRunDataAsset& Campaign, int32 RandomSeed, bool bBlocking = false);
    bool FinishOpening(FGuid ExpectedRun);
    bool BeginCombat();
    bool Concede();
    bool FinishSettlement(FGuid RoundId);
    bool Choose(FName Id, int64 OfferRevision);
    bool RetryFinal();
    bool Restart(int32 NewSeed);
    void StopRun();

    EEGRunPhase Phase() const { return CurrentPhase; }
    bool CanTrade() const;
    int32 Stage() const { return StageNumber; }
    FGuid RunId() const { return RunIdentity; }
    bool Won() const { return CurrentPhase==EEGRunPhase::Finished && bVictory; }
    int32 Corruption() const { return CorruptionValue; }
    int32 Seed() const { return InitialSeed; }
    const UEGRunDataAsset* Run() const { return Rules; }
    const FEGRunCheckpoint& Checkpoint() const { return FinalCheckpoint; }
    bool ValidateCheckpoint(const FEGRunCheckpoint& Candidate) const;
    bool CanRetryFinal() const;
    FEGPhaseClockView Time() const { return Clock.View(); }
    const TArray<FEGRoundReceipt>& Results() const { return History; }
    const FEGRoundReceipt& Settlement() const { return Pending; }
    FEGPhaseChanged OnPhaseChanged;
    FEGOpeningRequested OnOpeningRequested;
    FEGClockChanged OnClockChanged;
    FSimpleMulticastDelegate OnFailure;

private:
    using FKey=TEGWriteKey<UEGRunDirectorSubsystem>;
    void Loaded(bool bReady);
    void ChangePhase(EEGRunPhase Next);
    void ReceiveResult(const FEGRoundReceipt& Result);
    void RestoreSpeed();
    void Fail(const TCHAR* Reason);
    bool Advance(FEGInventory Next, FEGStigmataSnapshot Rewards);
    FEGRunCheckpoint Capture() const;
    UPROPERTY(Transient) TObjectPtr<UEGEconomySubsystem> Economy;
    UPROPERTY(Transient) TObjectPtr<UEGStigmataSubsystem> RewardsService;
    UPROPERTY(Transient) TObjectPtr<UEGBattleSubsystem> Battle;
    UPROPERTY(Transient) TObjectPtr<UEGRunResourceSubsystem> Resources;
    UPROPERTY(Transient) TObjectPtr<const UEGRunDataAsset> Rules;
    UPROPERTY(Transient) FEGRunCheckpoint FinalCheckpoint;
    UPROPERTY(Transient) TArray<FEGRoundReceipt> History;
    UPROPERTY(Transient) FEGRoundReceipt Pending;
    FRandomStream EncounterRandom;
    FEGRunPhaseClock Clock;
    EEGRunPhase CurrentPhase = EEGRunPhase::Inactive;
    FGuid RunIdentity;
    int32 StageNumber = 0;
    int32 InitialSeed = 0;
    int32 CorruptionValue = 0;
    int32 OpeningGold = 0;
    int32 DisplayedSecond = INDEX_NONE;
    bool bChanging = false;
    bool bVictory = false;
    TOptional<float> PreviousDilation;
};
