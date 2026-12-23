#pragma once

#include "CoreMinimal.h"
#include "EGBalance.generated.h"

struct FEGStatBlock;

/** Applied to the incoming encounter after its level and stage curve, once per spec. */
USTRUCT(BlueprintType)
struct ELYGAMBITCORE_API FEGCorruptionTier
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	int32 StartAt = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FText Label;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	int32 AttackPct = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	int32 DefensePct = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	int32 HealthPct = 0;
	/** Probability per complete shop roll. A hit contaminates at most one offer. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0", ClampMax="20"))
	int32 PollutionChancePct = 0;
	void Apply(FEGStatBlock& Stats) const;
};

/** Shared by effect calculations, the economy and the description formatter. */
USTRUCT(BlueprintType)
struct ELYGAMBITCORE_API FEGBalance
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float DefenseConstant = 100.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float InitialHeroMana = .2f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	int32 BaseFreeRefreshesPerPreparation = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	int32 SaleRefundNumerator = 2;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	int32 SaleRefundDenominator = 3;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	int32 CopyLevelBonusLow = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	int32 CopyLevelBonusMid = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	int32 CopyLevelBonusHigh = 2;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	int32 CopyLevelCap = 11;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float OvertimeSpeed = 1.5f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float OvertimeRealSeconds = 15.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float BossNormalRealSeconds = 60.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float CombatResolveHoldSeconds = .9f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float SettlementRealSeconds = 4.3f;
	float TotalSettlementSeconds() const { return CombatResolveHoldSeconds + SettlementRealSeconds; }
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float PreparationRealSeconds = 90.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	int32 RefreshCost = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	int32 ShopSlots = 4;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	int32 LowCorruption = 40;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	int32 HighCorruption = 70;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	int32 MaxCorruption = 200;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TArray<FEGCorruptionTier> CorruptionTiers;
	int32 CorruptionTierIndex(int32 Value) const;
	int32 PollutionChance(int32 Value) const;
	bool HasReinforcements(int32 Value) const { return Value > HighCorruption; }
	int32 CopyBonus(int32 Value) const
	{
		return Value < LowCorruption ? CopyLevelBonusLow
									 : HasReinforcements(Value) ? CopyLevelBonusHigh : CopyLevelBonusMid;
	}
	int32 SaleValue(int64 PaidCost) const;
	bool Validate(FString& Error) const;
};

USTRUCT(BlueprintType)
struct ELYGAMBITCORE_API FEGBossTuning
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float LowHealthMultiplier = 0.75f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float MediumHealthMultiplier = 0.85f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float HighHealthBaseMultiplier = 0.85f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float HighHealthStepMultiplier = 0.01f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float MaximumHealthMultiplier = 1.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	int32 HighHealthStepSize = 10;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float FirstLifeHealthMultiplier = 1.4f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float SecondLifeHealthMultiplier = 3.5f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float BarrierHealthRatio = 0.3f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float SupportMana = 10.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float SupportRadius = 300.0f;
};
