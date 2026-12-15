#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Run/EGRunTypes.h"
#include "EGBattleSubsystem.generated.h"

class AEGChessUnit;
class UEGBoardNavigationSubsystem;
class UEGRunDirectorSubsystem;

DECLARE_MULTICAST_DELEGATE_OneParam(FEGBattleUnitEvent, AEGChessUnit&);
DECLARE_MULTICAST_DELEGATE_OneParam(FEGRoundEvent, const FEGRoundReceipt&);

/** Allocates the complete opposing roster before touching any deployed player pawn. */
UCLASS()
class ELYGAMBITGAMEPLAY_API UEGBattleSubsystem final : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    bool PlanEncounter(const UEGRunDataAsset& Run,int32 Stage,int32 Corruption,const FEGPartySnapshot& Party,
        FRandomStream& Random,TArray<FEGUnitSpec>& Out) const;
    bool Queue(TEGWriteKey<UEGRunDirectorSubsystem>,const TArray<FEGUnitSpec>& Enemies);
    void Start(TEGWriteKey<UEGRunDirectorSubsystem>,int32 Stage);
    void Clear(TEGWriteKey<UEGRunDirectorSubsystem>);
    void Forfeit(TEGWriteKey<UEGRunDirectorSubsystem>);
    FGuid RoundId() const { return CurrentRound; }
    bool Running() const { return CurrentRound.IsValid() && !bResolving; }
    int32 Stage() const { return Number; }
    float Elapsed() const { return Seconds; }
    AEGChessUnit* FindUnit(FGuid Id) const;
    const TArray<TObjectPtr<AEGChessUnit>>& Units() const { return Participants; }
    TArray<AEGChessUnit*> Team(EEGTeam Side, bool bOnlyLiving = true) const;
    AEGChessUnit* Nearest(const AEGChessUnit& Source, EEGTeam Side, bool bIncludeSource = false) const;
    AEGChessUnit* SpawnSummon(AEGChessUnit& Owner,UEGHeroDataAsset& Definition,FIntPoint Preferred,
        TOptional<FEGStatBlock> Overrides = {});
    bool Knockout(AEGChessUnit& Unit,FGuid ExpectedRound);
    void SetSuspended(bool bSuspended);
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;
    virtual void Deinitialize() override;

    FEGBattleUnitEvent OnEntered;
    FEGBattleUnitEvent OnEliminated;
    FEGRoundEvent OnResolved;
private:
    AEGChessUnit* SpawnTransient(const FEGUnitSpec& Spec);
    void Activate(AEGChessUnit& Unit, FEGUnitSpec Spec);
    void Resolve(bool bWon);
    void Cleanup();
    void HandleLeaving(AEGChessUnit& Unit);
    UPROPERTY(Transient) TArray<TObjectPtr<AEGChessUnit>> Participants;
    UPROPERTY(Transient) TArray<TObjectPtr<AEGChessUnit>> Temporary;
    UPROPERTY(Transient) TArray<FEGUnitSpec> Queued;
    FGuid CurrentRound;
    int32 Number = 0;
    float Seconds = 0.f;
    bool bResolving = false;
    bool bPaused = false;
    bool bCheckVictory = false;
};
