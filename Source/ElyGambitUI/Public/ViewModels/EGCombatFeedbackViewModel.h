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
	// Layout hint for a rider and device sharing one projected anchor.
	FGuid RiderId;
	UPROPERTY(BlueprintReadOnly)
	FVector Anchor = FVector::ZeroVector;
	// Airborne poses can move toward the vanishing point without increasing world Z.
	TOptional<FVector> Top;
	// During combat keep other meters away from this point.
	TOptional<FVector> Face;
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
	UPROPERTY(BlueprintReadOnly)
	bool bCritical = false;
	UPROPERTY(BlueprintReadOnly)
	bool bHeavy = false;
	UPROPERTY(BlueprintReadOnly)
	int32 Seed = 0;
	UPROPERTY(BlueprintReadOnly)
	float Intensity = 0.f;
	double Birth = 0.;
	float Amount = 0.f;
	// Presentation only. A concentrated volley keeps one subtotal per kind and
	// severity. Neither a later pulse nor a larger subtotal restarts the flight.
	bool bConcentrated = false;
	double LastPulse = 0.;
	bool SameChannel(const FEGFloatingValue& Next) const;
	double ReleaseAt() const;
	bool CanYieldTo(const FEGFloatingValue& Next) const;
	bool TryCombine(const FEGFloatingValue& Next, float MaxHealth);
};

// Holds a new focus-fire subtotal until the previous amount is readable.
// All fields are values, keyed by the old readout ID within this round.
struct FEGNumberQueue
{
	void Reset();
	void Push(TArray<FEGFloatingValue>& Hits, FEGFloatingValue Pulse, float MaxHP);
	void Flush(TArray<FEGFloatingValue>& Hits, double Now);

private:
	struct FPending
	{
		int32 Prior;
		double Ready;
		FEGFloatingValue Total;
	};
	void Launch(TArray<FEGFloatingValue>& Hits, FEGFloatingValue Pulse);
	TArray<FPending> Waiting;
	uint32 Sequence = 0;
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
	void AddValue(const AEGChessUnit& Target, EEGFeedbackKind Kind, float Amount, const FEGCombatResolution* Damage = nullptr);
	void BeginRound(FGuid RoundId);
	FGuid ActiveRound;
	FEGNumberQueue Numbers;
	bool bHadValues = false;
};
