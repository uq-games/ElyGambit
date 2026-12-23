#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Run/EGRunTypes.h"
#include "EGEconomySubsystem.generated.h"

class AEGChessUnit;
class UEGRunRosterSubsystem;
class UEGBoardNavigationSubsystem;

DECLARE_MULTICAST_DELEGATE_TwoParams(FEGInventoryChanged, int64, EEGOrder);

/** Shop and board commands always execute against a private copy and publish once. */
UCLASS()
class ELYGAMBITGAMEPLAY_API UEGEconomySubsystem final : public UWorldSubsystem
{
	GENERATED_BODY()
public:
	int64 Revision() const { return Serial; }
	const FEGEconomySnapshot& Wallet() const { return State; }
	const FEGPartySnapshot& Party() const;
	FEGInventory Snapshot() const;
	const FEGUnitRecord* MergeTarget(const FEGOrder& Order, int32* Gain = nullptr) const;
	bool Collect(TEGWriteKey<class UEGBattleSubsystem>, int32 Amount);
	int32 RefreshCost() const;
	int32 SaleValue(FGuid Id) const;
	bool Protected(FGuid Id) const;
	/** Frozen result for the current stock. A lock preserves the original offers and both streams. */
	int32 PollutedSlot() const;
	UEGCardDataAsset* ShopCard(int32 Index) const;
	AEGChessUnit* Unit(FGuid Id) const;
	TArray<AEGChessUnit*> BoardUnits() const;
	static FGuid DeviceId(FGuid Id, int32 Part);
	FEGOrder NewOrder(EEGOrder Action, FGuid Id = FGuid()) const;
	EEGOrderResult Preview(const FEGOrder& Order) const;
	EEGOrderResult Execute(const FEGOrder& Order);
	FEGInventoryChanged OnChanged;
	/** Successful player orders that can change the formation. Run transitions refresh it directly. */
	FSimpleMulticastDelegate OnDeploymentChanged;

	// Pure planning functions do not touch the live roster, actors or RNG.
	static bool PlanOpening(const UEGRunDataAsset& Campaign, int32 Seed, int32 Gold, FEGInventory& Out);
	static bool PlanStage(const UEGRunDataAsset& Campaign, int32 Number, int32 Corruption, FEGInventory& Candidate);
	static FEGUnitRecord& AddCard(FEGInventory& Inventory, UEGCardDataAsset* Base, int32 Paid);
	static bool PlanOverflow(const UEGRunDataAsset& Campaign, FEGInventory& Candidate);
	static bool Credit(FEGInventory& Candidate, int32 Amount);
	bool Validate(const UEGRunDataAsset& Campaign, const FEGInventory& Candidate) const;
#if WITH_DEV_AUTOMATION_TESTS
	bool PlanReviewPIE(FEGInventory& Stock) const;
#endif
	bool Install(TEGWriteKey<UEGRunDirectorSubsystem>, const UEGRunDataAsset& Campaign, FGuid RunId, FEGInventory Next);
	void ReleaseBoard(TEGWriteKey<UEGRunDirectorSubsystem>);
	virtual void Deinitialize() override;

private:
	static void Roll(const UEGRunDataAsset& Campaign, FEGInventory& Candidate, int32 Corruption, bool bFirst);
	static bool CanSell(const UEGRunDataAsset& Campaign, const FEGUnitRecord& Record);
	struct FTransaction;
	EEGOrderResult Plan(const FEGOrder& Order, FTransaction& Out) const;
	EEGOrderResult ApplyOrder(const FEGOrder& Order, FEGInventory& Next, int32 Corruption) const;
	EEGOrderResult Buy(const FEGOrder& Order, FEGInventory& Next) const;
	bool ValidateLayout(const UEGRunDataAsset& Campaign, const FEGInventory& Candidate,
						TMap<FIntPoint, FGuid>& Layout) const;
	UEGCardDataAsset* BaseOffer(int32 Index) const;
	EEGOrderResult Deploy(FEGInventory& Next, FEGUnitRecord& Record, const FEGOrder& Order) const;
	EEGOrderResult Merge(FEGInventory& Next, FEGUnitRecord& Source, FEGUnitRecord& Target) const;
	bool Publish(UEGRunRosterSubsystem& Service, const UEGRunDataAsset& Campaign, FGuid RunId,
				 FTransaction&& Transaction);
	void PublishInventory(UEGRunRosterSubsystem& Service, FGuid RunId, FEGInventory&& Next);
	UEGRunRosterSubsystem* Roster() const;
	void NotifyOrder(EEGOrder Action, bool bDeploymentChanged);
	void DestroyUnits();
	UPROPERTY(Transient)
	FEGEconomySnapshot State;
	UPROPERTY(Transient)
	TObjectPtr<const UEGRunDataAsset> Rules;
	UPROPERTY(Transient)
	TMap<FGuid, TObjectPtr<AEGChessUnit>> Avatars;
	int64 Serial = 0;
	bool bCommitting = false;
};
