#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "EGBalance.h"
#include "EGGameConfigDataAsset.generated.h"

class USoundBase;
class UEGRunDataAsset;

/** Project defaults are ids, so a build may select a different catalog without recompiling. */
UCLASS(Config=Game, DefaultConfig)
class ELYGAMBITCORE_API UEGCatalogSettings : public UObject
{
    GENERATED_BODY()
public:
    UPROPERTY(Config, EditDefaultsOnly, Category="Catalog") FPrimaryAssetId GameConfig;
    UPROPERTY(Config, EditDefaultsOnly, Category="Catalog") FPrimaryAssetId MainCampaign;
};

USTRUCT(BlueprintType)
struct ELYGAMBITCORE_API FEGSoundBank
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<TSoftObjectPtr<USoundBase>> Variations;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float Volume = 1.f;
};

USTRUCT(BlueprintType)
struct ELYGAMBITCORE_API FEGScreenStyle
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FLinearColor Foreground = FLinearColor::White;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FLinearColor Highlight = FLinearColor(1,.8f,.4f);
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FLinearColor Backdrop = FLinearColor(.02f,.04f,.08f,.94f);
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FLinearColor Positive = FLinearColor(.18f,.85f,.74f);
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FLinearColor Danger = FLinearColor(1,.22f,.3f);
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TMap<FName, TSoftObjectPtr<UObject>> Fonts;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TMap<FName, TSoftObjectPtr<UObject>> Brushes;
};

UCLASS(BlueprintType)
class ELYGAMBITCORE_API UEGGameConfigDataAsset : public UPrimaryDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FEGBalance Balance;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FEGBossTuning Boss;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FEGScreenStyle Style;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) TMap<FName, FEGSoundBank> Audio;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) TMap<FName, TSoftObjectPtr<UObject>> SceneAssets;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) TMap<FName, TSoftClassPtr<UObject>> Screens;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) TSoftObjectPtr<UWorld> MenuMap;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) TSoftObjectPtr<UWorld> CombatMap;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) TSoftObjectPtr<UObject> OpeningSequence;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) TSoftObjectPtr<UObject> SettlementSequence;

    virtual FPrimaryAssetId GetPrimaryAssetId() const override;
    FSoftObjectPath Resolve(FName Key) const;
    bool Validate(FString& Error) const;
#if WITH_EDITOR
    virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif
};

namespace EGGameData
{
    /** Catalog roots are pinned by AssetManager. Never call while constructing a class default object. */
    ELYGAMBITCORE_API const UEGGameConfigDataAsset* Config();
    ELYGAMBITCORE_API const UEGRunDataAsset* Campaign();
    ELYGAMBITCORE_API const FEGBalance& Balance();
    ELYGAMBITCORE_API FSoftObjectPath Resolve(FName Key);
    ELYGAMBITCORE_API FString Path(FName Key);
    ELYGAMBITCORE_API FName BoardMapName();
    ELYGAMBITCORE_API FName MenuMapName();
    template<class T> T* Load(FName Key)
    {
        return Cast<T>(Resolve(Key).TryLoad());
    }
}
