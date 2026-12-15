#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "EGBalance.h"
#include "EGGameConfigDataAsset.generated.h"

class USoundBase;
class UEGRunDataAsset;
class UEGHeroDataAsset;
class UAnimSequence;
class UStaticMesh;

/** The authored landing in the board world. Poses are relative to the original stair, not global actors. */
USTRUCT(BlueprintType)
struct ELYGAMBITCORE_API FEGTitleScene
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere,BlueprintReadOnly) TSoftObjectPtr<UStaticMesh> Landing;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) TSoftObjectPtr<UAnimSequence> PlayerIdle;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) TSoftObjectPtr<UAnimSequence> RivalIdle;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) TSoftObjectPtr<UAnimSequence> Approach;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) TSoftObjectPtr<UAnimSequence> ApproachStop;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) FVector PlayerSpot=FVector::ZeroVector;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) FVector RivalSpot=FVector::ZeroVector;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) FVector CameraEye=FVector::ZeroVector;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) FVector CameraTarget=FVector::ZeroVector;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) float ReferenceScale=1.f;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) float FieldOfView=50.f;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) float IdleRate=.4f;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) float RivalYaw=90.f;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) float MasterScale=4.2f;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) float LandingOffset=1550.f;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) float ApproachOffset=600.f;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) float StepSpeed=95.4f;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) float BrakeDistance=516.f;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) float BrakeSeconds=1.8f;

    bool IsValid() const;
};


/** A non-interactive cut or a voiced line at the player's station. Movies are MediaSource assets. */
USTRUCT(BlueprintType)
struct ELYGAMBITCORE_API FEGClosingBeat
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere,BlueprintReadOnly) TSoftObjectPtr<UObject> Movie;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) TSoftObjectPtr<USoundBase> Voice;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) TSoftObjectPtr<UAnimSequence> Animation;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) FText Speaker;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) FText Subtitle;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) FVector CloseUp=FVector(60,480,160);
    UPROPERTY(EditAnywhere,BlueprintReadOnly) float FieldOfView=45.f;
};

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
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FEGTitleScene Title;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) TSoftObjectPtr<UWorld> CombatMap;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) TSoftObjectPtr<UObject> OpeningSequence;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) TSoftObjectPtr<UObject> SettlementSequence;

    UPROPERTY(EditDefaultsOnly,BlueprintReadOnly) TSoftObjectPtr<UEGHeroDataAsset> PlayerMaster;
    UPROPERTY(EditDefaultsOnly,BlueprintReadOnly) TSoftObjectPtr<UEGHeroDataAsset> EnemyMaster;
    UPROPERTY(EditDefaultsOnly,BlueprintReadOnly) TSoftObjectPtr<UObject> TransformationMovie;
    UPROPERTY(EditDefaultsOnly,BlueprintReadOnly) TArray<FEGClosingBeat> Finale;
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
    template<class T> T* Load(FName Key)
    {
        return Cast<T>(Resolve(Key).TryLoad());
    }
}
