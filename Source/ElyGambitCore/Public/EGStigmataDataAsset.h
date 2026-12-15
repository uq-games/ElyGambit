#pragma once

#include "CoreMinimal.h"
#include "EGCardDataAsset.h"
#include "EGStigmataDataAsset.generated.h"

UENUM(BlueprintType)
enum class EEGRewardType : uint8 { Signet, Bond, Route };

UENUM(BlueprintType)
enum class EEGRunGrant : uint8 { None, Currency, Promote, AllCards, FuseDeployed };

UENUM(BlueprintType)
enum class EEGRewardScope : uint8 { Heroes, Army, Members, Selected, ClaimOnly };

UCLASS(BlueprintType)
class ELYGAMBITCORE_API UEGStigmataDataAsset : public UPrimaryDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, AssetRegistrySearchable) FGameplayTag StigmataTag;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) EEGRewardType RouteType = EEGRewardType::Signet;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FText DisplayName;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FText Category;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta=(MultiLine=true)) FText RichDescription;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta=(AssetBundles="Presentation")) TSoftObjectPtr<UTexture2D> Icon;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta=(AssetBundles="Presentation")) TSoftObjectPtr<UTexture2D> Artwork;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta=(AssetBundles="Combat")) TSoftObjectPtr<UEGAbilitySet> GrantedAbilitySet;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FGameplayTagContainer Prerequisites;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) EEGRewardScope Scope=EEGRewardScope::Heroes;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FGameplayTagContainer Recipients;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) bool bBeforeUnitAbilities=false;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta=(ClampMin=0)) int32 MinimumHeld = 0;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta=(ClampMin=1)) int32 LastOfferStage = 6;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) EEGRunGrant Grant = EEGRunGrant::None;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) TSoftObjectPtr<UEGCardDataAsset> GrantCard;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) int32 GrantAmount = 0;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) int32 ExtraRefreshes = 0;
    virtual FPrimaryAssetId GetPrimaryAssetId() const override;
    bool Validate(FString& Error) const;
#if WITH_EDITOR
    virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif
};

/** Catalog row names are stable reward ids. Order is explicit to keep seeded draws repeatable. */
USTRUCT(BlueprintType)
struct ELYGAMBITCORE_API FEGStigmataCatalogRow : public FTableRowBase
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UEGStigmataDataAsset> Reward;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 SortOrder = 0;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 Weight = 1;
};
