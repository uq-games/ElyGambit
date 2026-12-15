#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Run/EGRunTypes.h"
#include "EGEconomySubsystem.generated.h"

class AEGChessUnit;
class UEGRunRosterSubsystem;
class UEGBoardNavigationSubsystem;

DECLARE_MULTICAST_DELEGATE_TwoParams(FEGInventoryChanged,int64,EEGOrder);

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
    int32 RefreshCost() const;
    int32 SaleValue(FGuid Id) const;
    bool Protected(FGuid Id) const;
    UEGCardDataAsset* ShopCard(int32 Index) const;
    AEGChessUnit* Unit(FGuid Id) const;
    TArray<AEGChessUnit*> BoardUnits() const;
    static FGuid DeviceId(FGuid Id, int32 Part);
    FEGOrder NewOrder(EEGOrder Action, FGuid Id = FGuid()) const;
    EEGOrderResult Preview(const FEGOrder& Order) const;
    EEGOrderResult Execute(const FEGOrder& Order);
    FEGInventoryChanged OnChanged;

    // Pure planning functions do not touch the live roster, actors or RNG.
    static bool PlanOpening(const UEGRunDataAsset& Campaign, int32 Seed, int32 Gold, FEGInventory& Out);
    static bool PlanStage(const UEGRunDataAsset& Campaign, int32 Number, FEGInventory& Candidate);
    static bool PlanGrant(const UEGRunDataAsset& Campaign, const UEGStigmataDataAsset& Reward, FEGInventory& Candidate);
    static bool PlanOverflow(const UEGRunDataAsset& Campaign, FEGInventory& Candidate);
    static bool Credit(FEGInventory& Candidate, int32 Amount);
    bool Validate(const UEGRunDataAsset& Campaign, const FEGInventory& Candidate) const;
    bool Install(TEGWriteKey<UEGRunDirectorSubsystem>, const UEGRunDataAsset& Campaign, FGuid RunId, const FEGInventory& Next);
    void ReleaseBoard(TEGWriteKey<UEGRunDirectorSubsystem>);
    virtual void Deinitialize() override;
private:
    static void Roll(const UEGRunDataAsset& Campaign, FEGInventory& Candidate, bool bFirst);
    static FEGUnitRecord& AddCard(FEGInventory& Inventory, UEGCardDataAsset* Base, int32 Paid);
    static bool CanSell(const UEGRunDataAsset& Campaign, const FEGUnitRecord& Record);
    EEGOrderResult Plan(const FEGOrder& Order, FEGInventory& Next) const;
    EEGOrderResult Deploy(FEGInventory& Next, FEGUnitRecord& Record, const FEGOrder& Order) const;
    EEGOrderResult Merge(FEGInventory& Next, FEGUnitRecord& Source, FEGUnitRecord& Target) const;
    bool Publish(const UEGRunDataAsset& Campaign, FGuid RunId, FEGInventory&& Next);
    UEGRunRosterSubsystem* Roster() const;
    void DestroyUnits();
    UPROPERTY(Transient) FEGEconomySnapshot State;
    UPROPERTY(Transient) TObjectPtr<const UEGRunDataAsset> Rules;
    UPROPERTY(Transient) TMap<FGuid,TObjectPtr<AEGChessUnit>> Avatars;
    int64 Serial = 0;
    bool bCommitting = false;
};
