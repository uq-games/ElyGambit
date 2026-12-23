#pragma once

#include "CoreMinimal.h"
#include "EGRunDataAsset.h"
#include "EGRunTypes.generated.h"

class UEGEconomySubsystem;
class UEGRunDirectorSubsystem;
class UEGBattleSubsystem;

/** The public contracts are readable by everyone. A commit requires the owning service. */
template <typename Owner> class TEGWriteKey final
{
	friend Owner;
	TEGWriteKey() {}

public:
	TEGWriteKey(const TEGWriteKey&) = default;
};

UENUM(BlueprintType)
enum class EEGRunPhase : uint8
{
	Inactive,
	Loading,
	Opening,
	Preparation,
	Combat,
	Settlement,
	Reward,
	Finished
};

UENUM(BlueprintType)
enum class EEGUnitMode : uint8
{
	Preparation,
	Combat,
	Settlement
};

UENUM(BlueprintType)
enum class EEGTeam : uint8
{
	Allies,
	Enemies
};

UENUM(BlueprintType)
enum class EEGLocation : uint8
{
	Hand,
	Reserve,
	Board
};

UENUM(BlueprintType, meta = (ScriptName = "EGOrderAction"))
enum class EEGOrder : uint8
{
	Buy,
	BuyAndDeploy,
	Deploy,
	Move,
	Withdraw,
	Merge,
	Sell,
	Reorder,
	Refresh,
	LockShop,
	Collect
};

UENUM(BlueprintType)
enum class EEGOrderResult : uint8
{
	Success,
	Busy,
	WrongPhase,
	Stale,
	NotFound,
	InsufficientGold,
	HandFull,
	PopulationFull,
	InvalidCell,
	Occupied,
	Mismatched,
	Protected,
	ArithmeticOverflow,
	InvalidCatalog,
	SpawnFailed,
	Contaminated
};

/** Optimistic revision is captured on pointer-down. Slots can be reused, identities cannot. */
USTRUCT(BlueprintType)
struct ELYGAMBITGAMEPLAY_API FEGOrder
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadWrite)
	EEGOrder Action = EEGOrder::Deploy;
	UPROPERTY(BlueprintReadWrite)
	int64 Revision = 0;
	UPROPERTY(BlueprintReadWrite)
	FGuid Unit;
	UPROPERTY(BlueprintReadWrite)
	FGuid Target;
	UPROPERTY(BlueprintReadWrite)
	int32 Slot = INDEX_NONE;
	UPROPERTY(BlueprintReadWrite)
	FIntPoint Cell = FIntPoint(INDEX_NONE, INDEX_NONE);
	UPROPERTY(BlueprintReadWrite)
	int32 Part = INDEX_NONE;

	bool operator==(const FEGOrder&) const = default;
};

USTRUCT(BlueprintType)
struct ELYGAMBITGAMEPLAY_API FEGUnitRecord
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly)
	FGuid Id;
	UPROPERTY(BlueprintReadOnly)
	TObjectPtr<UEGCardDataAsset> BaseCard;
	UPROPERTY(BlueprintReadOnly)
	TObjectPtr<UEGCardDataAsset> Card;
	UPROPERTY(BlueprintReadOnly)
	EEGLocation Location = EEGLocation::Hand;
	UPROPERTY(BlueprintReadOnly)
	FIntPoint Cell = FIntPoint(INDEX_NONE, INDEX_NONE);
	UPROPERTY(BlueprintReadOnly)
	TArray<FEGSubUnitPlacement> Devices;
	UPROPERTY(BlueprintReadOnly)
	int32 Level = 1;
	UPROPERTY(BlueprintReadOnly)
	int32 Copies = 1;
	UPROPERTY(BlueprintReadOnly)
	int64 PaidCost = 0;
	UPROPERTY(BlueprintReadOnly)
	float PermanentAttack = 0.f;
	UPROPERTY(BlueprintReadOnly)
	float PermanentHealth = 0.f;
	UPROPERTY(BlueprintReadOnly)
	bool bOverflowProtected = false;

	UEGHeroDataAsset* Hero() const { return Card ? Card->HeroAsset.Get() : nullptr; }
	bool IsDeployed() const { return Location == EEGLocation::Board; }
	bool IsAwakened() const;
	bool Contains(FIntPoint Address) const;
};

USTRUCT()
struct ELYGAMBITGAMEPLAY_API FEGPartySnapshot
{
	GENERATED_BODY()
	UPROPERTY()
	TArray<FEGUnitRecord> Records;
	UPROPERTY()
	TMap<FGameplayTag, TObjectPtr<UEGCardDataAsset>> Unlocked;
	UPROPERTY()
	int32 LevelFloor = 1;

	const FEGUnitRecord* Find(FGuid Id) const;
	FEGUnitRecord* Find(FGuid Id);
	FEGUnitRecord* FindAt(FIntPoint Cell);
	UEGCardDataAsset* Resolve(UEGCardDataAsset* Base) const;
	FGameplayTagContainer Tags(bool bDeployedOnly) const;
	int32 Count(EEGLocation Location) const;
	int32 HandCount() const { return Records.Num() - Count(EEGLocation::Board); }
};

USTRUCT()
struct ELYGAMBITGAMEPLAY_API FEGEconomySnapshot
{
	GENERATED_BODY()
	UPROPERTY()
	int32 Gold = 0;
	UPROPERTY()
	int32 Population = 0;
	UPROPERTY()
	int32 PopulationFloor = 0;
	UPROPERTY()
	int32 FreeRefreshes = 0;
	UPROPERTY()
	int32 BonusRefreshes = 0;
	UPROPERTY()
	bool bShopLocked = false;
	UPROPERTY()
	int32 PreparationStage = 0;
	UPROPERTY()
	TArray<TObjectPtr<UEGCardDataAsset>> Shop;
	/** Changes only when the entire stock is dealt, independently of transaction revisions. */
	UPROPERTY()
	uint32 StockGeneration = 0;
	/** Sampled once with new stock. Never reevaluate a lock, hover or purchase. */
	UPROPERTY()
	int32 ContaminatedSlot = INDEX_NONE;
	UPROPERTY()
	FRandomStream PollutionRandom;
	UPROPERTY()
	FRandomStream Random;
};

USTRUCT()
struct ELYGAMBITGAMEPLAY_API FEGInventory
{
	GENERATED_BODY()
	UPROPERTY()
	FEGPartySnapshot Party;
	UPROPERTY()
	FEGEconomySnapshot Wallet;
};

USTRUCT()
struct ELYGAMBITGAMEPLAY_API FEGStigmataSnapshot
{
	GENERATED_BODY()
	UPROPERTY()
	TArray<FName> Acquired;
	UPROPERTY()
	FName Route;
	UPROPERTY()
	FRandomStream Random;
	UPROPERTY()
	TMap<FName, int32> GoldEarned;
	UPROPERTY()
	TMap<FName, int32> RefreshSavings;

	bool Owns(FName Id) const { return !Id.IsNone() && (Acquired.Contains(Id) || Route == Id); }
};

/** Statistics key summons and devices to their controlling card, not the last visual target. */
USTRUCT(BlueprintType)
struct ELYGAMBITGAMEPLAY_API FEGCombatTotals
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly)
	FGuid RosterId;
	UPROPERTY(BlueprintReadOnly)
	FGameplayTag UnitTag;
	UPROPERTY(BlueprintReadOnly)
	FText DisplayName;
	UPROPERTY(BlueprintReadOnly)
	EEGTeam Team = EEGTeam::Allies;
	UPROPERTY(BlueprintReadOnly)
	float DamageDealt = 0.f;
	UPROPERTY(BlueprintReadOnly)
	float DamageTaken = 0.f;
	UPROPERTY(BlueprintReadOnly)
	float ShieldAbsorbed = 0.f;
	UPROPERTY(BlueprintReadOnly)
	float Healing = 0.f;
	UPROPERTY(BlueprintReadOnly)
	int32 Kills = 0;
	UPROPERTY(BlueprintReadOnly)
	int32 BasicHits = 0;
	UPROPERTY(BlueprintReadOnly)
	int32 Ultimates = 0;
};

USTRUCT(BlueprintType)
struct ELYGAMBITGAMEPLAY_API FEGRewardTotals
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly)
	int32 Triggers = 0;
	UPROPERTY(BlueprintReadOnly)
	float BonusDamage = 0.f;
	UPROPERTY(BlueprintReadOnly)
	float Healing = 0.f;
	UPROPERTY(BlueprintReadOnly)
	float Prevention = 0.f;
	UPROPERTY(BlueprintReadOnly)
	float ManaRestored = 0.f;
};

USTRUCT(BlueprintType)
struct ELYGAMBITGAMEPLAY_API FEGRoundReceipt
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly)
	FGuid RoundId;
	UPROPERTY(BlueprintReadOnly)
	int32 Stage = 0;
	UPROPERTY(BlueprintReadOnly)
	bool bWon = false;
	UPROPERTY(BlueprintReadOnly)
	bool bEmptyBoard = false;
	// Copied at resolution. No retained victim, actor reference or gameplay effect.
	UPROPERTY(BlueprintReadOnly)
	bool bFinalElimination = false;
	UPROPERTY(BlueprintReadOnly)
	FVector LastDefeatPoint = FVector::ZeroVector;
	UPROPERTY(BlueprintReadOnly)
	float Time = 0.f;
	UPROPERTY(BlueprintReadOnly)
	TMap<FName, FEGRewardTotals> RewardStats;
	UPROPERTY(BlueprintReadOnly)
	int32 Gold = 0;
	UPROPERTY(BlueprintReadOnly)
	int32 CorruptionChange = 0;
	UPROPERTY(BlueprintReadOnly)
	int32 Survivors = 0;
	UPROPERTY(BlueprintReadOnly)
	int32 Fallen = 0;
	UPROPERTY(BlueprintReadOnly)
	TMap<FGuid, FEGCombatTotals> Totals;
	UPROPERTY(BlueprintReadOnly)
	TMap<FName, float> RewardContributions;
	UPROPERTY(BlueprintReadOnly)
	TMap<FName, int32> BonusGold;
	UPROPERTY()
	int32 PaidGold = 0;
	int32 TotalBonusGold() const;
};

USTRUCT()
struct ELYGAMBITGAMEPLAY_API FEGRunCheckpoint
{
	GENERATED_BODY()
	UPROPERTY()
	FGuid RunId;
	UPROPERTY()
	int32 Stage = 0;
	UPROPERTY()
	int32 Corruption = 0;
	UPROPERTY()
	TObjectPtr<const UEGRunDataAsset> Campaign;
	UPROPERTY()
	FEGInventory Inventory;
	UPROPERTY()
	FEGStigmataSnapshot Stigmata;
	UPROPERTY()
	TArray<FEGRoundReceipt> History;
	UPROPERTY()
	FRandomStream Encounters;
};

USTRUCT(BlueprintType)
struct ELYGAMBITGAMEPLAY_API FEGUnitSpec
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly)
	FGuid Id;
	UPROPERTY(BlueprintReadOnly)
	FGuid OwnerId;
	UPROPERTY(BlueprintReadOnly)
	FGuid RoundId;
	UPROPERTY(BlueprintReadOnly)
	TObjectPtr<UEGHeroDataAsset> Definition;
	UPROPERTY(BlueprintReadOnly)
	FIntPoint Cell = FIntPoint::ZeroValue;
	UPROPERTY(BlueprintReadOnly)
	EEGTeam Team = EEGTeam::Allies;
	UPROPERTY(BlueprintReadOnly)
	int32 Level = 1;
	UPROPERTY(BlueprintReadOnly)
	bool bAwakened = false;
	UPROPERTY(BlueprintReadOnly)
	bool bEliteCopy = false;
	UPROPERTY(BlueprintReadOnly)
	bool bInheritsVitals = false;
	UPROPERTY(BlueprintReadOnly)
	bool bInheritsAttack = false;
	UPROPERTY(BlueprintReadOnly)
	FEGStatBlock Stats;
	UPROPERTY(BlueprintReadOnly)
	int32 Part = INDEX_NONE;
	UPROPERTY(BlueprintReadOnly)
	FGuid CreditId;
	bool IsValid() const;
};

USTRUCT(BlueprintType)
struct ELYGAMBITGAMEPLAY_API FEGPhaseClockView
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly)
	float Remaining = 0.f;
	UPROPERTY(BlueprintReadOnly)
	float Normalized = 0.f;
	UPROPERTY(BlueprintReadOnly)
	bool bOvertime = false;
	UPROPERTY(BlueprintReadOnly)
	float Speed = 1.f;
	UPROPERTY(BlueprintReadOnly)
	bool bHasCountdown = false;
};

namespace EGOrders
{
	ELYGAMBITGAMEPLAY_API FText Describe(EEGOrderResult Reason);
}
