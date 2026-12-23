#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "EGAbilitySet.h"
#include "EGDeploymentRule.h"
#include "EGUnitPresentation.h"
#include "EGUnitStats.h"
#include "EGHeroDataAsset.generated.h"

UENUM(BlueprintType)
enum class EEGUnitRole : uint8
{
	Hero,
	Monster,
	Boss,
	Summon,
	Device
};

UENUM(BlueprintType)
enum class EEGTargetPolicy : uint8
{
	NearestEnemy,
	InjuredAlly,
	Stationary
};

UENUM(BlueprintType)
enum class EEGEchoTarget : uint8
{
	Disabled,
	Area,
	AllEnemies,
	Self
};

/** What a copied action does. The actor's identity is never used as a dispatch key. */
USTRUCT(BlueprintType)
struct ELYGAMBITCORE_API FEGEchoPattern
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	EEGEchoTarget Target = EEGEchoTarget::Disabled;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float DamageScale = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float RadiusCells = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float ShieldFraction = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float Mana = 0.f;
};

USTRUCT(BlueprintType)
struct ELYGAMBITCORE_API FEGSkillDescription
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FText Title;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (MultiLine = true))
	FText Description;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TSoftObjectPtr<UTexture2D> Icon;
};

USTRUCT(BlueprintType)
struct ELYGAMBITCORE_API FEGUnitInfo
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FText Roles;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	TArray<FText> RoleLabels;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (MultiLine = true))
	FText Summary;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FEGSkillDescription Attack;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FEGSkillDescription Passive;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FEGSkillDescription Ultimate;
};

/** Immutable form shared by every board incarnation, including copies and reinforcements. */
UCLASS(BlueprintType)
class ELYGAMBITCORE_API UEGHeroDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, AssetRegistrySearchable)
	FGameplayTag HeroTag;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	FText DisplayName;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	EEGUnitRole Role = EEGUnitRole::Hero;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	EEGTargetPolicy TargetPolicy = EEGTargetPolicy::NearestEnemy;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	FIntPoint PlacementFootprint = FIntPoint(1, 1);
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta = (RowType = "/Script/ElyGambitCore.EGUnitStatsRow"))
	FDataTableRowHandle StatRowHandle;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	FEGUnitGrowthCurves GrowthCurveHandle;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta = (AssetBundles = "Combat"))
	TSoftObjectPtr<UEGAbilitySet> AbilitySet;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta = (AssetBundles = "Presentation"))
	FEGUnitPresentationProfile PresentationProfile;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	FEGUnitInfo Info;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	FEGEchoPattern Echo;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta = (AssetBundles = "Combat"))
	TArray<TSoftObjectPtr<UEGHeroDataAsset>> SummonUnits;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	TSoftObjectPtr<UEGHeroDataAsset> EnhancedHeroAsset;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta = (AssetBundles = "Combat"))
	TSoftClassPtr<UEGDeploymentRule> DeploymentRule;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta = (AssetBundles = "Combat"))
	TSoftClassPtr<AActor> AvatarClass;
	/** Additional deployment parts relative to the facing direction. One entry per device. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	TArray<FIntPoint> DeviceOffsets;
	virtual FPrimaryAssetId GetPrimaryAssetId() const override;
	const FEGUnitStatsRow* FindStats() const;
	FEGStatBlock EvaluateStats(int32 Level, float HealthScale = 1.f, float AttackScale = 1.f) const;
	bool Validate(FString& Error) const;
#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif
};
