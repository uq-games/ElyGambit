#pragma once

#include "CoreMinimal.h"
#include "Components/SlateWrapperTypes.h"
#include "Run/EGRunTypes.h"
#include "ViewModels/EGViewModel.h"
#include "EGBoardViewModels.generated.h"

class UTexture2D;

USTRUCT(BlueprintType)
struct ELYGAMBITUI_API FEGStagePreview
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly)
	int32 Number = 0;
	UPROPERTY(BlueprintReadOnly)
	FText Name;
	UPROPERTY(BlueprintReadOnly)
	FText Detail;
	UPROPERTY(BlueprintReadOnly)
	bool bCurrent = false;
	UPROPERTY(BlueprintReadOnly)
	bool bReached = false;
};

USTRUCT(BlueprintType)
struct ELYGAMBITUI_API FEGCardSlot
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly)
	FEGOrder Order;
	UPROPERTY()
	uint32 StockGeneration = 0;
	UPROPERTY(BlueprintReadOnly)
	TObjectPtr<UTexture2D> Artwork;
	UPROPERTY(BlueprintReadOnly)
	FText Name;
	UPROPERTY(BlueprintReadOnly)
	FText Role;
	UPROPERTY(BlueprintReadOnly)
	FText Specialty;
	UPROPERTY(BlueprintReadOnly)
	FText Level;
	UPROPERTY(BlueprintReadOnly)
	FText Label;
	UPROPERTY(BlueprintReadOnly)
	FText Price;
	UPROPERTY(BlueprintReadOnly)
	FText Summary;
	UPROPERTY(BlueprintReadOnly)
	bool bMerge = false;
	UPROPERTY(BlueprintReadOnly)
	bool bEmpty = false;
	UPROPERTY(BlueprintReadOnly)
	bool bPolluted = false;
	UPROPERTY(BlueprintReadOnly)
	bool bEnhanced = false;
	UPROPERTY(BlueprintReadOnly)
	bool bUnaffordable = false;
};

struct ELYGAMBITUI_API FEGPressureView
{
	int32 Active = INDEX_NONE;
	int32 Selection = INDEX_NONE;
	float Fill = 0.f;
	FIntVector Modifiers = FIntVector::ZeroValue;
	FText Title;
	FText Outcome;
	FText Army;
	FText Shop;
	FText Note;
};

UCLASS()
class ELYGAMBITUI_API UEGMatchViewModel final : public UEGViewModel
{
	GENERATED_BODY()
public:
	virtual void Connect() override;
	virtual void Disconnect() override;
	void Read();
	void ClockChanged(const FEGPhaseClockView& View);
	void Start();
	void ToggleStages();
	FEGPressureView DescribePressure(int32 Requested) const;
	void Feedback(EEGOrderResult Result);
	void Notice(FText Message, float Duration = 2.f);
	void DismissNotice();
	void Tick();
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText StageName;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText BattleLabel;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	bool bTradeEnabled = false;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText StageCount;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText Phase;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText Time;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText Corruption;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText CorruptionChange;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText LastResult;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText Message;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText StagesText;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	float TimeRatio = 0.f;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	float Pressure = 0.f;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	ESlateVisibility PreparationVisible = ESlateVisibility::Collapsed;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	ESlateVisibility CombatVisible = ESlateVisibility::Collapsed;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	ESlateVisibility OvertimeVisible = ESlateVisibility::Collapsed;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	ESlateVisibility MessageVisible = ESlateVisibility::Collapsed;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	ESlateVisibility MapVisible = ESlateVisibility::Collapsed;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	bool bCanFight = false;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	bool bCanRetry = false;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	TArray<FEGStagePreview> Stages;

private:
	double HideAt = 0.;
	bool bMapOpen = false;
	FGuid LatestRun;
	int32 LatestStage = 0;
	EEGRunPhase LatestPhase = EEGRunPhase::Inactive;
};

UCLASS()
class ELYGAMBITUI_API UEGEconomyViewModel final : public UEGViewModel
{
	GENERATED_BODY()
public:
	void Read();
	EEGOrderResult Submit(const FEGOrder& Order);
	void Refresh();
	void ToggleLock();
	void Buy(const FEGOrder& Slot);
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText Gold;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText NextIncome;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText Population;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText RefreshLabel;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText LockLabel;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	ESlateVisibility UnlockedVisible = ESlateVisibility::Collapsed;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText ShopTitle;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	bool bCanRefresh = false;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	bool bLocked = false;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	ESlateVisibility LockVisible = ESlateVisibility::Collapsed;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	TArray<FEGCardSlot> Shop;
	int64 Revision() const { return ShownRevision; }

private:
	int64 ShownRevision = 0;
};

UCLASS()
class ELYGAMBITUI_API UEGHandViewModel final : public UEGViewModel
{
	GENERATED_BODY()
public:
	void Read();
	void DragChanged(const FEGOrder* Intent);
	bool ToHand(FEGOrder& Order, FGuid Target) const;
	bool ToSale(FEGOrder& Order) const;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	TArray<FEGCardSlot> Cards;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText Count;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText Warning;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText Hint;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText SaleLabel;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText DragName;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText DragCaption;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	TObjectPtr<UTexture2D> DragArt;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	ESlateVisibility WarningVisible = ESlateVisibility::Collapsed;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	ESlateVisibility HintVisible = ESlateVisibility::Collapsed;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	ESlateVisibility SaleVisible = ESlateVisibility::Collapsed;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	ESlateVisibility ShopVisible = ESlateVisibility::Collapsed;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	ESlateVisibility DragVisible = ESlateVisibility::Collapsed;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	bool bDragging = false;
	int32 Refund() const { return OverflowRefund; }

private:
	int32 OverflowRefund = 0;
	TOptional<FEGOrder> Drag;
};
