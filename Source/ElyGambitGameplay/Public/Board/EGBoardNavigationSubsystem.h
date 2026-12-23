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
	/** A temporary divider spans the board in its local X axis. Positive local Y is the enemy side. */
	bool RegisterDivider(AActor& Object, AEGChessUnit& Protected, float HalfDepth);
	void RemoveDivider(const AActor& Object);
	int32 DividerCount() const { return Dividers.Num(); }
	FVector Contact(const AEGChessUnit& From, const AEGChessUnit& Target) const;
	bool Allows(EEGTeam Team, FVector Position, float Padding) const;
	bool RegisterBoard(AEGChessBoard& InBoard);
	void UnregisterBoard(AEGChessBoard& Owner);
	AEGChessBoard* Board() const { return Grid.Get(); }
	FGuid Occupant(FIntPoint Cell) const;
	bool MakeOccupancy(const FEGPartySnapshot& Party, TMap<FIntPoint, FGuid>& Out) const;
	void CommitOccupancy(TEGWriteKey<UEGEconomySubsystem>, TMap<FIntPoint, FGuid>&& Next);
	bool FindPath(FIntPoint Start, FIntPoint Goal, const TSet<FIntPoint>& Blocked, TArray<FIntPoint>& Path) const;
	bool Reserve(AEGChessUnit& Unit, FIntPoint Cell);
	bool Ride(AEGChessUnit& Rider, AEGChessUnit& Carrier, FVector Start, float Alpha);
	bool Relocate(AEGChessUnit& Unit, FVector Location);
	bool LandingCell(AEGChessUnit& Unit, FVector Destination, FIntPoint& Result) const;
	void Release(AEGChessUnit& Unit);
	bool IsOpen(FIntPoint Cell, const AEGChessUnit* Ignore = nullptr) const;
	void RegisterAgent(AEGChessUnit& Unit);
	void UnregisterAgent(AEGChessUnit& Unit);
	bool InAttackRange(const AEGChessUnit& Unit, const AEGChessUnit& Target) const;
	bool InTransit(const AEGChessUnit& Unit) const;
	/** Select a reachable attack cell, or wait outside a full ring. Only the next edge is committed. */
	AEGChessUnit* Pursue(AEGChessUnit& Unit, AEGChessUnit& Target, bool bFixedTarget);
	void MoveTo(AEGChessUnit& Unit, FVector Position, float StopDistance = 4.f);
	void Stop(AEGChessUnit& Unit);
	void Halt(bool bValue) { bHalted = bValue; }
	int32 AgentCount() const { return Agents.Num(); }
	int32 Reservations() const;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual void Deinitialize() override;

private:
	struct FDivider
	{
		TWeakObjectPtr<AActor> Owner;
		TWeakObjectPtr<AEGChessUnit> Protected;
		double Y = 0.;
		double Depth = 0.;
	};
	TArray<FDivider> Dividers;
	FVector Constrain(EEGTeam Team, FVector Position, float Padding) const;
	bool SameRegion(FIntPoint Start, FIntPoint Next) const;
	struct FAgent
	{
		TWeakObjectPtr<AEGChessUnit> Unit;
		TWeakObjectPtr<AEGChessUnit> Target;
		FVector Goal = FVector::ZeroVector;
		FIntPoint From = FIntPoint::NoneValue;
		FIntPoint Next = FIntPoint::NoneValue;
		FIntPoint Destination = FIntPoint::NoneValue;
		float Range = 0.f;
		bool bActive = false;
		void ClearRoute()
		{
			Target.Reset();
			From = Next = Destination = FIntPoint::NoneValue;
			bActive = false;
		}
	};
	FAgent* Find(AEGChessUnit& Unit);
	void Step(float DeltaTime);
	FVector Preferred(const FAgent& Agent, const AEGChessUnit& Unit, float Dt) const;
	TWeakObjectPtr<AEGChessBoard> Grid;
	TMap<FIntPoint, FGuid> Occupied;
	TMap<FIntPoint, TWeakObjectPtr<AEGChessUnit>> Claims;
	TArray<FAgent> Agents;
	bool bHalted = false;
};
