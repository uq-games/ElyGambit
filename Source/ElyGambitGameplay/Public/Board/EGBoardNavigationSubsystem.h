#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Run/EGRunTypes.h"
#include "EGBoardNavigationSubsystem.generated.h"

class AEGChessBoard;
class AEGChessUnit;

/** Preparation occupancy, combat reservations and moving obstacles share one board transform. */
UCLASS()
class ELYGAMBITGAMEPLAY_API UEGBoardNavigationSubsystem final : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    bool RegisterBoard(AEGChessBoard& InBoard);
    void UnregisterBoard(AEGChessBoard& Owner);
    AEGChessBoard* Board() const { return Grid.Get(); }
    FGuid Occupant(FIntPoint Cell) const;
    bool MakeOccupancy(const FEGPartySnapshot& Party, TMap<FIntPoint,FGuid>& Out) const;
    void CommitOccupancy(TEGWriteKey<UEGEconomySubsystem>, TMap<FIntPoint,FGuid>&& Next);
    bool FindPath(FIntPoint Start, FIntPoint Goal, const TSet<FIntPoint>& Blocked, TArray<FIntPoint>& Path) const;
    bool Reserve(AEGChessUnit& Unit, FIntPoint Cell);
    void Release(AEGChessUnit& Unit);
    bool IsOpen(FIntPoint Cell, const AEGChessUnit* Ignore = nullptr) const;
    void RegisterAgent(AEGChessUnit& Unit);
    void UnregisterAgent(AEGChessUnit& Unit);
    void Pursue(AEGChessUnit& Unit, AEGChessUnit& Target, float StopDistance);
    void MoveTo(AEGChessUnit& Unit, FVector Position, float StopDistance = 4.f);
    void Stop(AEGChessUnit& Unit);
    void Halt(bool bValue) { bHalted = bValue; }
    int32 AgentCount() const { return Agents.Num(); }
    int32 Reservations() const { return Claims.Num(); }
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;
    virtual void Deinitialize() override;
private:
    struct FAgent
    {
        TWeakObjectPtr<AEGChessUnit> Unit;
        TWeakObjectPtr<AEGChessUnit> Target;
        FVector Goal = FVector::ZeroVector;
        FVector LastProgress = FVector::ZeroVector;
        float Stalled = 0.f;
        float Range = 0.f;
        bool bActive = false;
        bool bTracking = false;
    };
    FAgent* Find(AEGChessUnit& Unit);
    void Step(float DeltaTime);
    FVector Preferred(FAgent& Agent, AEGChessUnit& Unit, float Dt) const;
    TWeakObjectPtr<AEGChessBoard> Grid;
    TMap<FIntPoint,FGuid> Occupied;
    TMap<FIntPoint,TWeakObjectPtr<AEGChessUnit>> Claims;
    TArray<FAgent> Agents;
    bool bHalted = false;
};
