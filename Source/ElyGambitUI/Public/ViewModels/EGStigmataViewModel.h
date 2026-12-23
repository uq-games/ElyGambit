#pragma once

#include "CoreMinimal.h"
#include "Components/SlateWrapperTypes.h"
#include "ViewModels/EGViewModel.h"
#include "EGStigmataViewModel.generated.h"

struct FEGRewardLineup;

class UTexture2D;

USTRUCT(BlueprintType)
struct ELYGAMBITUI_API FEGSignetChoice
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly)
	FName Id;
	UPROPERTY(BlueprintReadOnly)
	int64 Revision = 0;
	UPROPERTY(BlueprintReadOnly)
	FText Name;
	UPROPERTY(BlueprintReadOnly)
	FText Category;
	UPROPERTY(BlueprintReadOnly)
	FText Description;
	UPROPERTY(BlueprintReadOnly)
	FText Availability;
	TArray<FText> Members;
	TArray<bool> Present;
	UPROPERTY(BlueprintReadOnly)
	TObjectPtr<UTexture2D> Artwork;
	UPROPERTY(BlueprintReadOnly)
	TObjectPtr<UTexture2D> Icon;
	UPROPERTY(BlueprintReadOnly)
	bool bEffective = false;
	UPROPERTY(BlueprintReadOnly)
	bool bRoute = false;
	UPROPERTY(BlueprintReadOnly)
	bool bOwned = false;
	double ImprintStart = -1.;
};

UCLASS()
class ELYGAMBITUI_API UEGStigmataViewModel final : public UEGViewModel
{
	GENERATED_BODY()
public:
	void Read();
	bool Select(FName Id, int64 Revision);
	void Preview(FName Id);
	void ClearPreview(FName Id);
	void Confirm();
	bool BeginSeal(FName Id, int64 Revision);
	void EndSeal(FName Id, int64 Revision, bool bAccept);
	void RecordImprint();
	int64 Revision() const { return OfferRevision; }
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	TArray<FEGSignetChoice> Candidates;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	TArray<FEGSignetChoice> Owned;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	TArray<FEGSignetChoice> Routes;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FName Selected;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText Prompt;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText Title;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText OwnedLabel;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	ESlateVisibility ConfirmVisible = ESlateVisibility::Collapsed;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText DetailName;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText DetailBody;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText DetailStatus;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	TObjectPtr<UTexture2D> DetailIcon;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	bool bCanConfirm = false;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	ESlateVisibility DetailVisible = ESlateVisibility::Collapsed;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	ESlateVisibility StripVisible = ESlateVisibility::Collapsed;

private:
	FEGSignetChoice Describe(FName Id, bool bOwned, const FEGRewardLineup& Lineup) const;
	void ShowSelection();
	FName Previewed;
	FGuid OfferRun;
	int64 OfferRevision = 0;
	bool bSubmitting = false;
	bool bSealing = false;
	FGuid ImprintRun;
	FName ImprintId;
	double ImprintTime = -1.;
};

UCLASS()
class ELYGAMBITUI_API UEGResultsViewModel final : public UEGViewModel
{
	GENERATED_BODY()
public:
	void Read();
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText Title;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText Outcome;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText Path;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText RoundScore;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText Duration;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText BestFighter;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText BestStat;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText RewardList;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText Stage;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText Corruption;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	TObjectPtr<UTexture2D> Portrait;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	ESlateVisibility BestVisible = ESlateVisibility::Collapsed;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	ESlateVisibility RetryVisible = ESlateVisibility::Collapsed;
};
