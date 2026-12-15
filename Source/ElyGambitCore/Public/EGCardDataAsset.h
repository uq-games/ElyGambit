#pragma once

#include "CoreMinimal.h"
#include "EGHeroDataAsset.h"
#include "EGCardDataAsset.generated.h"

UCLASS(BlueprintType)
class ELYGAMBITCORE_API UEGCardDataAsset : public UPrimaryDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, AssetRegistrySearchable) FGameplayTag CardTag;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FText DisplayName;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta=(AssetBundles="Combat")) TObjectPtr<UEGHeroDataAsset> HeroAsset;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta=(ClampMin=0)) int32 Cost = 3;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta=(AssetBundles="Presentation")) TSoftObjectPtr<UTexture2D> CardArtwork;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FGameplayTag FrameStyleTag;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) TSoftObjectPtr<UEGCardDataAsset> UpgradedCardAsset;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FGameplayTag UpgradeRequirement;
    virtual FPrimaryAssetId GetPrimaryAssetId() const override;
    bool Validate(FString& Error) const;
#if WITH_EDITOR
    virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif
};
