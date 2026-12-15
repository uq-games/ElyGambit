#pragma once

#include "CoreMinimal.h"
#include "ViewModels/EGViewModel.h"
#include "EGCombatFeedbackViewModel.generated.h"

class AEGChessUnit;
struct FEGCombatResolution;

/** Snapshots contain no owner references. Eliminated and recalled pawns can be collected immediately. */
USTRUCT(BlueprintType)
struct ELYGAMBITUI_API FEGUnitGauge
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly)
	FGuid Id;
	UPROPERTY(BlueprintReadOnly)
	FVector Anchor = FVector::ZeroVector;
	UPROPERTY(BlueprintReadOnly)
	int32 Level = 0;
	UPROPERTY(BlueprintReadOnly)
	bool bAlly = false;
	UPROPERTY(BlueprintReadOnly)
	bool bAwakened = false;
	UPROPERTY(BlueprintReadOnly)
	FText State;
	UPROPERTY(BlueprintReadOnly)
	float Life = 0.f;
	UPROPERTY(BlueprintReadOnly)
	float Mana = 0.f;
	UPROPERTY(BlueprintReadOnly)
	float Shield = 0.f;
};

UENUM(BlueprintType)
enum class EEGFeedbackKind : uint8
{
	Strike,
	Skill,
	Received,
	Healing,
	Shield,
	Evade
};

USTRUCT(BlueprintType)
struct ELYGAMBITUI_API FEGFloatingValue
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly)
	FVector Anchor = FVector::ZeroVector;
	UPROPERTY(BlueprintReadOnly)
	FGuid Subject;
	UPROPERTY(BlueprintReadOnly)
	EEGFeedbackKind Kind = EEGFeedbackKind::Strike;
	UPROPERTY(BlueprintReadOnly)
	int32 Number = 0;
	UPROPERTY(BlueprintReadOnly)
	float Progress = 0.f;
	UPROPERTY(BlueprintReadOnly)
	int32 Lane = 0;
	double Birth = 0.;
	float Amount = 0.f;
};

UCLASS()
class ELYGAMBITUI_API UEGCombatFeedbackViewModel final : public UEGViewModel
{
	GENERATED_BODY()
public:
	virtual void Connect() override;
	virtual void Disconnect() override;
	void Update();
	void Reset();
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	TArray<FEGUnitGauge> Meters;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	TArray<FEGFloatingValue> Hits;

private:
	void Sample(const AEGChessUnit* Unit, bool bCombat);
	void Resolve(AEGChessUnit& Source, AEGChessUnit& Target, const FEGCombatResolution& Result);
	void AddValue(const AEGChessUnit& Target, EEGFeedbackKind Kind, float Amount);
	void BeginRound(FGuid RoundId);
	FGuid ActiveRound;
	bool bHadValues = false;
};
