#pragma once

#include "CoreMinimal.h"
#include "Layout/EGScreen.h"
#include "ViewModels/EGCombatViewModels.h"
#include "EGInfoScreens.generated.h"

class UDynamicEntryBox;
class UImage;
class UProgressBar;
class UScrollBox;

UCLASS(Abstract)
class ELYGAMBITUI_API UEGUnitInspector : public UEGScreen
{
	GENERATED_BODY()
protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeOnActivated() override;
	virtual void NativeOnDeactivated() override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override { return CloseInfo; }
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UScrollBox> Skills;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UEGActionButton> CloseInfo;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UEGActionButton> Recall;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UEGActionButton> Sell;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UEGActionButton> Buy;
};

UCLASS(Abstract)
class ELYGAMBITUI_API UEGBattleStatsDrawer : public UEGScreen
{
	GENERATED_BODY()
public:
	virtual bool AllowsBoardInput() const override { return true; }
	UFUNCTION(BlueprintCallable)
	void SetRanking(const TArray<FEGStatisticRow>& Items);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeOnActivated() override;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UEGActionButton> ShowDamage;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UEGActionButton> ShowTaken;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UEGActionButton> ShowHealing;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UEGActionButton> ShowShield;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UEGActionButton> TeamToggle;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UEGActionButton> CloseStats;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UDynamicEntryBox> Leaders;
};

UCLASS(Abstract)
class ELYGAMBITUI_API UEGStatisticEntry : public UUserWidget
{
	GENERATED_BODY()
public:
	void Present(const FEGStatisticRow& Row);

protected:
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> Rank;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> UnitName;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> Amount;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> Share;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UImage> Artwork;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UProgressBar> Proportion;
};
