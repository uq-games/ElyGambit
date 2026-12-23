#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Run/EGRunTypes.h"
#include "Combat/EGCombatDamageInterceptor.h"
#include "EGBattleSubsystem.generated.h"

class AEGChessUnit;
class AEGCombatObject;
class UEGAttributeSet;
struct FEGCombatEffects;
class UEGGameplayAbility;
class UEGPassiveAbility;
class UEGRewardPassive;

struct FEGSharedProc
{
	int32 Counter = 0;
	float NextReady = 0.f;
};

DECLARE_DELEGATE_RetVal_ThreeParams(bool, FEGBeginInterlude, FGuid, AEGChessUnit&, FGameplayTag);
DECLARE_MULTICAST_DELEGATE_OneParam(FEGEndInterlude, FGuid);
DECLARE_MULTICAST_DELEGATE_ThreeParams(FEGResolutionEvent, AEGChessUnit&, AEGChessUnit&, const FEGCombatResolution&);
DECLARE_MULTICAST_DELEGATE_OneParam(FEGSimulationStep, float);
DECLARE_MULTICAST_DELEGATE_TwoParams(FEGActionEvent, AEGChessUnit&, FGameplayTag);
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
	bool PlanEncounter(const UEGRunDataAsset& Run, int32 Stage, int32 Corruption, const FEGPartySnapshot& Party,
					   FRandomStream& Random, TArray<FEGUnitSpec>& Out) const;
	// The planning pieces are the next encounter's actual avatars. They have no combat grants or agents yet.
	bool Preview(TEGWriteKey<UEGRunDirectorSubsystem>, TArray<FEGUnitSpec> Plan);
	TConstArrayView<TObjectPtr<AEGChessUnit>> PreviewUnits() const;
	bool Queue(TEGWriteKey<UEGRunDirectorSubsystem>, const TArray<FEGUnitSpec>& Enemies);
	bool Start(TEGWriteKey<UEGRunDirectorSubsystem>, int32 Stage);
	void Clear(TEGWriteKey<UEGRunDirectorSubsystem>);
	FEGRoundReceipt EmptyDefeat(TEGWriteKey<UEGRunDirectorSubsystem>, int32 Stage);
	void Forfeit(TEGWriteKey<UEGRunDirectorSubsystem>);
	FGuid RoundId() const { return CurrentRound; }
	bool Running() const { return CurrentRound.IsValid() && !bResolving; }
	int32 Stage() const { return Number; }
	float Elapsed() const { return Seconds; }
	AEGChessUnit* FindUnit(FGuid Id) const;
	const TArray<TObjectPtr<AEGChessUnit>>& Units() const { return Participants; }
	TArray<AEGChessUnit*> Team(EEGTeam Side, bool bOnlyLiving = true) const;
	AEGChessUnit* Nearest(const AEGChessUnit& Source, EEGTeam Side, bool bIncludeSource = false) const;
	AEGChessUnit* SpawnSummon(AEGChessUnit& Owner, UEGHeroDataAsset& Definition, FIntPoint Preferred,
							  TOptional<FEGStatBlock> Overrides = {});
	AEGCombatObject* CreateObject(AEGChessUnit& Source, TSubclassOf<AEGCombatObject> Class, FVector Location);
	template <class T> T* SpawnObject(AEGChessUnit& Source, FVector Location)
	{
		return Cast<T>(CreateObject(Source, T::StaticClass(), Location));
	}
	const TArray<TObjectPtr<AEGCombatObject>>& Objects() const { return RoundObjects; }
	TArray<AEGChessUnit*> FindSummonsByTag(FGuid Owner, FGameplayTag UnitTag = {}) const;
	TArray<AEGChessUnit*> Within(EEGTeam Side, FVector Location, float Radius) const;
	void Record(TEGWriteKey<UEGAttributeSet>, AEGChessUnit& Source, AEGChessUnit& Target,
				const FEGCombatResolution& Receipt);
	void CommitAction(TEGWriteKey<UEGGameplayAbility>, AEGChessUnit& Actor, FGameplayTag Action, float Paid);
	FName RewardId(FGameplayTag Source) const { return ActiveIds.FindRef(Source); }
	const UEGStigmataDataAsset* Reward(FName Id) const;
	FEGSharedProc& Shared(TEGWriteKey<UEGRewardPassive>, FName Id) { return SharedProcs.FindOrAdd(Id); }
	FEGRewardTotals& Track(TEGWriteKey<UEGRewardPassive>, FName Id) { return RewardStats.FindOrAdd(Id); }
	const TMap<FName, FEGRewardTotals>& RewardResults() const { return RewardStats; }
	bool CollectFirstKill(TEGWriteKey<class UGA_Reward_DuskStreet>, FName Origin, int32 Amount);
	bool Earn(TEGWriteKey<UEGPassiveAbility>, const AEGChessUnit& Source, FName Origin, int32 Amount);
	const TMap<FName, int32>& PendingGold() const { return RoundGold; }
	int32& DamageDepth(TEGWriteKey<FEGCombatEffects>) { return ChainDepth; }
	FEGDamagePipeline& Interceptors() { return Pipeline; }
	bool AtOpening() const { return bOpening; }
	bool Suspended() const { return bPaused; }
	const TMap<FGuid, FEGCombatTotals>& Stats() const { return Totals; }
	const TMap<FName, float>& Contributions() const { return RewardContributions; }
	bool RandomChance(float Chance) { return CombatRandom.FRand() < FMath::Clamp(Chance, 0.f, 1.f); }
	/** Only the owner of a presentation hold may release it. Gameplay never owns menu pause. */
	FGuid RequestInterlude(AEGChessUnit& Actor, FGameplayTag Cue);
	bool ReleaseInterlude(FGuid Token);
	FEGBeginInterlude OnBeginInterlude;
	FEGEndInterlude OnEndInterlude;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual void Deinitialize() override;

	FEGSimulationStep OnSimulationStep;
	FEGResolutionEvent OnCombatResolved;
	FEGActionEvent OnAction;
	FEGBattleUnitEvent OnEntered;
	FEGBattleUnitEvent OnEliminated;
	FEGRoundEvent OnResolved;

private:
	bool PrepareEncounter(TArray<FEGUnitSpec>& Enemies);
	AEGChessUnit* SpawnTransient(const FEGUnitSpec& Spec);
	bool Activate(AEGChessUnit& Unit, FEGUnitSpec Spec);
	bool CollectRewards();
	bool GrantRewards(AEGChessUnit& Unit, bool bBefore);
	TMap<FGameplayTag, FName> ActiveIds;
	TMap<FName, FEGSharedProc> SharedProcs;
	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<const UEGStigmataDataAsset>> ActiveRewards;
	UPROPERTY(Transient)
	TArray<FName> RewardOrder;
	UPROPERTY(Transient)
	TMap<FName, FEGRewardTotals> RewardStats;
	void ClearObjects();
	void SetSuspended(bool bSuspended);
	FGuid Interlude;
	void Resolve(bool bWon, TOptional<FVector> LastDefeat = {});
	UPROPERTY(Transient)
	TArray<TObjectPtr<AEGCombatObject>> RoundObjects;
	void Cleanup();
	void HandleLeaving(AEGChessUnit& Unit);
	UPROPERTY(Transient)
	TArray<TObjectPtr<AEGChessUnit>> Participants;
	UPROPERTY(Transient)
	TArray<TObjectPtr<AEGChessUnit>> Temporary;
	UPROPERTY(Transient)
	TArray<FEGUnitSpec> Queued;
	UPROPERTY(Transient)
	TMap<FGuid, FEGCombatTotals> Totals;
	UPROPERTY(Transient)
	TMap<FName, float> RewardContributions;
	UPROPERTY(Transient)
	TMap<FName, int32> RoundGold;
	int32 PaidGold = 0;
	FRandomStream CombatRandom;
	FEGDamagePipeline Pipeline;
	int32 ChainDepth = 0;
	FGuid CurrentRound;
	int32 Number = 0;
	float Seconds = 0.f;
	bool bResolving = false;
	bool bPaused = false;
	bool bCheckVictory = false;
	// Captured within one victory-check batch. Summons and manual forfeits never set a final blow.
	TOptional<FVector> LastFallenAlly;
	TOptional<FVector> LastFallenEnemy;
	bool bOpening = false;
};
