#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "GameplayAbilitySpecHandle.h"
#include "ActiveGameplayEffectHandle.h"
#include "EGAbilitySet.generated.h"

class UGameplayAbility;
class UGameplayEffect;
class UAbilitySystemComponent;
class UEGAbilitySet;
class UEGHeroDataAsset;
class UEGStigmataDataAsset;

/** One lease per application. Removing a lease cannot remove another set's grant or loose tag. */
USTRUCT()
struct ELYGAMBITCORE_API FEGAbilitySetHandles
{
	GENERATED_BODY()
	UPROPERTY(Transient)
	TWeakObjectPtr<UAbilitySystemComponent> Owner;
	UPROPERTY(Transient)
	TWeakObjectPtr<const UEGAbilitySet> Set;
	UPROPERTY(Transient)
	TArray<FGameplayAbilitySpecHandle> Abilities;
	UPROPERTY(Transient)
	TArray<FGameplayAbilitySpecHandle> ActivateOnGrant;
	UPROPERTY(Transient)
	TArray<FActiveGameplayEffectHandle> Effects;
	UPROPERTY(Transient)
	FGameplayTagContainer Tags;

	bool ActivateGrantedAbilities();
	void TakeFromAbilitySystem(UAbilitySystemComponent& ASC);
	bool IsBound() const { return Owner.IsValid(); }
};

/** A grant is identified by its source set and semantic input, never by the order of the array. */
USTRUCT(BlueprintType)
struct ELYGAMBITCORE_API FEGAbilityGrant
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TSoftClassPtr<UGameplayAbility> Ability;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FGameplayTag InputTag;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = 1))
	int32 Level = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	bool bActivateOnGrant = false;
};

enum class EEGGrantDomain : uint8
{
	Combat,
	Claim
};

UCLASS(BlueprintType)
class ELYGAMBITCORE_API UEGAbilitySet : public UPrimaryDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	FGameplayTag SourceTag;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta = (AssetBundles = "Combat"))
	TArray<FEGAbilityGrant> Abilities;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta = (AssetBundles = "Combat"))
	TArray<TSoftClassPtr<UGameplayEffect>> Effects;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	FGameplayTagContainer OwnedTags;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	TMap<FName, FGameplayTag> Cues;
	/** Named parameters preserve the individual designers' tuning, including per-tier triples. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	TMap<FName, float> Parameters;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	TMap<FName, FVector> Tiers;

	// Validate the authored binding separately from class resolution. Editor
	// validation and already-streamed gameplay must enforce identical domains.
	bool Matches(const UEGHeroDataAsset& Hero) const;
	bool Matches(const UEGStigmataDataAsset& Reward) const;
	bool HasDomain(EEGGrantDomain Domain) const;
	bool CanGrant() const;
	bool GiveToAbilitySystem(UAbilitySystemComponent& ASC, FEGAbilitySetHandles& Handles, bool bDeferActivation = false,
							 EEGGrantDomain Domain = EEGGrantDomain::Combat) const;

	float Value(FName Key, float DefaultValue = 0.f) const;
	float TierValue(FName Key, int32 Tier, float DefaultValue = 0.f) const;
	virtual FPrimaryAssetId GetPrimaryAssetId() const override;
	bool Validate(FString& Error) const;
#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif
};
