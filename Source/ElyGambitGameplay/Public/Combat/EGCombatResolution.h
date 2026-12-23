#pragma once

#include "CoreMinimal.h"
#include "GameplayEffectTypes.h"
#include "EGCombatResolution.generated.h"

class AEGChessUnit;

/** What actually happened. Losses, effective healing and overkill are distinct quantities. */
USTRUCT(BlueprintType)
struct ELYGAMBITGAMEPLAY_API FEGCombatResolution
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly)
	FGuid RoundId;
	UPROPERTY(BlueprintReadOnly)
	FGuid SourceId;
	UPROPERTY(BlueprintReadOnly)
	FGuid TargetId;
	UPROPERTY(BlueprintReadOnly)
	FGuid CreditId;
	UPROPERTY(BlueprintReadOnly)
	FGameplayTag Cause;
	UPROPERTY(BlueprintReadOnly)
	FName Origin;
	UPROPERTY(BlueprintReadOnly)
	float Raw = 0.f;
	UPROPERTY(BlueprintReadOnly)
	float AfterDefense = 0.f;
	UPROPERTY(BlueprintReadOnly)
	float HealthLoss = 0.f;
	UPROPERTY(BlueprintReadOnly)
	float Absorbed = 0.f;
	UPROPERTY(BlueprintReadOnly)
	float Overkill = 0.f;
	UPROPERTY(BlueprintReadOnly)
	float Healing = 0.f;
	UPROPERTY(BlueprintReadOnly)
	float ManaGained = 0.f;
	UPROPERTY(BlueprintReadOnly)
	float BarrierLoss = 0.f;
	UPROPERTY(BlueprintReadOnly)
	bool bEvaded = false;
	UPROPERTY(BlueprintReadOnly)
	bool bShieldBroken = false;
	UPROPERTY(BlueprintReadOnly)
	bool bLethal = false;
	UPROPERTY(BlueprintReadOnly)
	bool bPrevented = false;
	UPROPERTY(BlueprintReadOnly)
	bool bBasic = false;
	UPROPERTY(BlueprintReadOnly)
	bool bSkill = false;
	UPROPERTY(BlueprintReadOnly)
	bool bCritical = false;
	UPROPERTY(BlueprintReadOnly)
	bool bHeavy = false;
	UPROPERTY(BlueprintReadOnly)
	bool bResolved = false;
	UPROPERTY(BlueprintReadOnly)
	TMap<FName, float> Contributions;
	UPROPERTY(BlueprintReadOnly)
	TMap<FName, float> PreventedBy;
	UPROPERTY(BlueprintReadOnly)
	FGameplayTagContainer BrokenShields;
	UPROPERTY(BlueprintReadOnly)
	FGameplayTagContainer TargetTags;

	float Loss() const { return HealthLoss + Absorbed + BarrierLoss; }
	bool Hit() const { return bResolved && !bEvaded && Loss() > 0.f; }
};

/** Flat + AttackPower * Coefficient. Only an explicit execution may bypass shields. */
struct ELYGAMBITGAMEPLAY_API FEGDamageRequest
{
	explicit FEGDamageRequest(FGameplayTag Type = {}, float Scale = 0.f, float Amount = 0.f)
		: Cause(Type), Coefficient(Scale), Flat(Amount)
	{
	}
	FGameplayTag Cause;
	FGuid ExpectedRound;
	FName Origin;
	float Coefficient = 0.f;
	float Flat = 0.f;
	float DefenseScale = 1.f;
	float Minimum = 1.f;
	bool bIgnoreDefense = false;
	bool bIgnoreBonuses = false;
	bool bSkill = false;
	/** A guaranteed critical outcome may be reported by the originating ability. No presentation RNG. */
	bool bCritical = false;
	bool bAllowMana = true;
	bool bCanEvade = true;
	bool bPrimaryHit = true;
	bool bAllowFriendly = false;
	bool bAllowDeadSource = false;
};

struct ELYGAMBITGAMEPLAY_API FEGDamageEvaluation
{
	FEGDamageRequest Request;
	FEGCombatResolution Receipt;
	float Base = 0.f;
	float DefenseFactor = 1.f;
	float ProtectionFactor = 1.f;
	float ShieldFactor = 1.f;
	FName ShieldCredit;
	float ShieldBonus = 0.f;
	float Damage = 0.f;
	/** Bonuses are applied in registered order. Credit only the marginal amount actually taken. */
	TArray<TPair<FName, float>> Bonuses;
	void Amplify(FName Origin, float Fraction);
	void CreditMultiplier(FName Origin, float Factor, float ScaledFraction = 1.f);
	void Evade();
	float LossFor(float Raw, float Shields, float Health) const;
	void AttributeLoss(float Shields, float Health);
};

/** Shared by the execution calculation, PostGameplayEffectExecute and the synchronous caller.
 * A nested proc gets a distinct context. Never put a "last hit" field on the unit. */
USTRUCT()
struct ELYGAMBITGAMEPLAY_API FEGGameplayEffectContext : public FGameplayEffectContext
{
	GENERATED_BODY()
	TSharedPtr<FEGDamageEvaluation> Evaluation;
	virtual UScriptStruct* GetScriptStruct() const override { return StaticStruct(); }
	virtual FEGGameplayEffectContext* Duplicate() const override;
	static FEGDamageEvaluation* From(const FGameplayEffectContextHandle& Context);
};

template <> struct TStructOpsTypeTraits<FEGGameplayEffectContext> : TStructOpsTypeTraitsBase2<FEGGameplayEffectContext>
{
	enum
	{
		WithCopy = true
	};
};
