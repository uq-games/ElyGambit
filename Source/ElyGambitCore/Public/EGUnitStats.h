#pragma once
#include "CoreMinimal.h"
#include "Engine/CurveTable.h"
#include "Engine/DataTable.h"
#include "EGUnitStats.generated.h"

UENUM(BlueprintType)
enum class EEGGrowthType : uint8
{
	Frontline,
	Backline,
	Support
};

USTRUCT(BlueprintType)
struct ELYGAMBITCORE_API FEGStatBlock
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AutoChess|Data")
	float MaxHealth = 100.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AutoChess|Data")
	float MaxMana = 100.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AutoChess|Data")
	float AttackPower = 10.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AutoChess|Data")
	float AttackSpeed = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AutoChess|Data")
	float Defense = 0.f;
};

/** Author once per form. Encounter and run multipliers are applied to values, never to this row. */
USTRUCT(BlueprintType)
struct ELYGAMBITCORE_API FEGUnitStatsRow : public FTableRowBase
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stats")
	EEGGrowthType GrowthType = EEGGrowthType::Frontline;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stats")
	FEGStatBlock BaseStats;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stats")
	FEGStatBlock GrowthPerLevel = ZeroGrowth();
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stats")
	float AttackRange = 150.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stats")
	float MoveSpeed = 350.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stats")
	bool bBoardMovement = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stats")
	float AwakenedUltimateBonus = 1.25f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stats")
	int32 SameNameLevelGain = 5;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stats")
	int32 AwakeningCardCount = 3;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stats")
	int32 SkillTierStep = 5;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stats")
	float ManaOnHit = 10.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stats")
	float ManaOnDamage = 5.f;
	static FEGStatBlock ZeroGrowth()
	{
		FEGStatBlock S;
		S.MaxHealth = S.MaxMana = S.AttackPower = S.AttackSpeed = S.Defense = 0;
		return S;
	}
};

USTRUCT(BlueprintType)
struct ELYGAMBITCORE_API FEGUnitGrowthCurves
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FCurveTableRowHandle Health;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FCurveTableRowHandle Attack;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FCurveTableRowHandle Defense;
	bool IsValid() const;
	FEGStatBlock Evaluate(const FEGUnitStatsRow& Stats, int32 Level) const;
};
