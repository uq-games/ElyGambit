#pragma once

#include "CoreMinimal.h"
#include "EGStigmataDataAsset.h"
#include "EGRunDataAsset.generated.h"

UENUM(BlueprintType)
enum class EEGEncounterPawn : uint8 { Chest, Eye, Spore, Flower, Copy, Boss };

UENUM(BlueprintType)
enum class EEGEncounterType : uint8 { Standard, Corruption, Boss };

USTRUCT(BlueprintType)
struct ELYGAMBITCORE_API FEGEncounterPosition
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) EEGEncounterPawn Pawn = EEGEncounterPawn::Chest;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FIntPoint Cell = FIntPoint::ZeroValue;
};

USTRUCT(BlueprintType)
struct ELYGAMBITCORE_API FEGEnemyFormationRow : public FTableRowBase
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FEGEncounterPosition> Enemies;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 RemoveIndex = INDEX_NONE;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FEGEncounterPosition Extra;
};

USTRUCT(BlueprintType)
struct ELYGAMBITCORE_API FEGEncounterTrap
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FIntPoint Cell = FIntPoint::ZeroValue;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TSoftObjectPtr<UEGAbilitySet> AbilitySet;
};

USTRUCT(BlueprintType)
struct ELYGAMBITCORE_API FEGCampaignStageRow : public FTableRowBase
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FText DisplayName;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) EEGEncounterType Encounter = EEGEncounterType::Standard;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName Formation;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 Level = 1;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 Population = 3;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 Seconds = 25;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 Income = 0;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 CorruptionDelta = 5;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float HealthScale = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float AttackScale = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 CopyMinimumLevel = 1;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 CopyExtraLevel = 0;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float CopyHealthScale = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float CopyAttackScale = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bOfferSignet = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bOfferRoute = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FEGEncounterTrap> Traps;
};

UCLASS(BlueprintType)
class ELYGAMBITCORE_API UEGRunDataAsset : public UPrimaryDataAsset
{
    GENERATED_BODY()
public:
    static constexpr int32 StageCount = 7;
    static FName StageId(int32 Number);
    virtual FPrimaryAssetId GetPrimaryAssetId() const override;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FText DisplayName;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) TObjectPtr<UDataTable> CampaignStages;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) TObjectPtr<UEGAbilitySet> CopyAbilitySet;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) TObjectPtr<UDataTable> EnemyFormations;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) TObjectPtr<UDataTable> StigmataCatalog;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) int32 StartingGold = 6;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) int32 StartingCorruption = 50;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) int32 HandLimit = 8;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) int32 RandomOpeningCards = 1;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) TArray<TObjectPtr<UEGCardDataAsset>> StartingCards;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) TArray<TObjectPtr<UEGCardDataAsset>> CardPool;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) TMap<EEGEncounterPawn, TObjectPtr<UEGHeroDataAsset>> Enemies;

    const FEGCampaignStageRow* Stage(int32 Number) const;
    const FEGEnemyFormationRow* Formation(int32 Number) const;
    const UEGStigmataDataAsset* Reward(FName Id) const;
    TArray<FName> RewardIds(bool bRoutes) const;
    bool CheckCampaign(FString& Error) const;
#if WITH_EDITOR
    virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif
};
