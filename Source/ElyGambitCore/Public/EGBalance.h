#pragma once

#include "CoreMinimal.h"
#include "EGBalance.generated.h"

/** Shared by effect calculations, the economy and the description formatter. */
USTRUCT(BlueprintType)
struct ELYGAMBITCORE_API FEGBalance
{
    GENERATED_BODY()
 UPROPERTY(EditAnywhere, BlueprintReadOnly) float DefenseConstant=100.f;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) float InitialHeroMana=.2f;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) float LoveTeamSpeed=.15f;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) float LoveSpeed=.20f;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) float FlawlessSkillBonus=.25f;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) float FlawlessSeconds=3.f;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) float FlawlessFinisherMultiplier=1.5f;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) float DeliveranceBonus=.50f;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) float DeliveranceDuration=8.f;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) float DisciplineStep=.20f;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) float GoldOpeningMana=.20f;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) float GoldRefund=.35f;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 HelixCharges=3;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) float HelixDamage=1.20f;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) float HelixRadiusCells=1.f;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) float DecimationStep=.05f;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) float DecimationMissingHealthScale=1.20f;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) float DecimationMaxBonus=.60f;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) float DecimationLifesteal=.10f;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 WisdomAttacks=6;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) float WisdomDamage=2.40f;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) float WisdomRadiusCells=1.f;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) float SetsunaSpeed=.40f;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) float SetsunaSpeedDuration=4.f;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) float SetsunaCooldown=6.f;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) float DaybreakDamage=.50f;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) float DaybreakDuration=3.f;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) float DaybreakShieldBonus=.50f;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) float InfinityBonus=.20f;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) float FormSkillBonus=.25f;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) float DuskShield=.35f;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 DuskGold=1;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) float KindredDamage=4.80f;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) float BanquetMana=.30f;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) float BanquetCooldown=8.f;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) float UnityDamageBonus=.35f;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) float UnityHealthBonus=.25f;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 StoryMinimumLevel=6;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 BaseFreeRefreshesPerPreparation=1;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 ReverieExtraFreeRefreshes=1;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 ReverieGold=3;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 SaleRefundNumerator=2;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 SaleRefundDenominator=3;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 CopyLevelBonusLow=0;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 CopyLevelBonusMid=1;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 CopyLevelBonusHigh=2;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 CopyLevelCap=11;

    UPROPERTY(EditAnywhere, BlueprintReadOnly) float OvertimeSpeed = 1.5f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float OvertimeRealSeconds = 15.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float BossNormalRealSeconds = 60.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float SettlementRealSeconds = 2.6f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float PreparationRealSeconds = 45.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 RefreshCost = 1;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 ShopSlots = 4;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 LowCorruption = 40;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 HighCorruption = 70;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 MaxCorruption = 200;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 RoutePopulation = 9;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 FusionLevelMultiplier = 2;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 MergeExperience = 1;
    int32 SaleValue(int64 PaidCost) const;
    bool Validate(FString& Error) const;
};

USTRUCT(BlueprintType)
struct ELYGAMBITCORE_API FEGBossTuning
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float LowHealthMultiplier = 0.75f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float MediumHealthMultiplier = 0.85f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float HighHealthBaseMultiplier = 0.85f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float HighHealthStepMultiplier = 0.01f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float MaximumHealthMultiplier = 1.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 HighHealthStepSize = 10;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float FirstLifeHealthMultiplier = 1.4f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float SecondLifeHealthMultiplier = 3.5f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float BarrierHealthRatio = 0.3f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float PhaseThresholdRatio = 0.5f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float PhaseOneSeedInterval = 8.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float PhaseTwoSeedInterval = 6.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float PhaseShieldHealthRatio = 0.15f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float SupportMana = 10.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float SupportRadius = 300.0f;
};
