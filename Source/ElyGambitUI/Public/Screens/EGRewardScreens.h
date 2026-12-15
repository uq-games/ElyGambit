#pragma once

#include "CoreMinimal.h"
#include "Layout/EGScreen.h"
#include "ViewModels/EGStigmataViewModel.h"
#include "EGRewardScreens.generated.h"

class UImage;
class UDynamicEntryBox;

UCLASS(Abstract)
class ELYGAMBITUI_API UEGSignetCard : public UCommonButtonBase
{
	GENERATED_BODY()
public:
	void Present(const FEGSignetChoice& Entry);
	FName Key() const { return Signet.Id; }
	void ReflectSelection(FName Selection);

protected:
	virtual void NativeOnClicked() override;
	virtual void NativeOnHovered() override;
	virtual void NativeOnUnhovered() override;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> SignetTitle;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> SignetClass;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> Description;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> State;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UImage> Portrait;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UImage> Symbol;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UImage> Highlight;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UImage> SelectedMark;

private:
	UPROPERTY(Transient)
	FEGSignetChoice Signet;
	FName SelectedId;
};

UCLASS(Abstract)
class ELYGAMBITUI_API UEGSignetShortcut : public UCommonButtonBase
{
	GENERATED_BODY()
public:
	void Present(const FEGSignetChoice& Entry);
	FName Key() const { return ItemId; }

protected:
	virtual void NativeOnClicked() override;
	virtual void NativeOnHovered() override;
	virtual void NativeOnUnhovered() override;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UImage> Symbol;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UImage> Inactive;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UImage> RouteFrame;

private:
	FName ItemId;
};

UCLASS(Abstract)
class ELYGAMBITUI_API UEGRewardChoice : public UEGModalScreen
{
	GENERATED_BODY()
public:
	virtual bool CanDismiss() const override { return false; }
	UFUNCTION(BlueprintCallable)
	void SetChoices(const TArray<FEGSignetChoice>& Entries);
	UFUNCTION(BlueprintCallable)
	void SetSelectedChoice(FName Selected);

protected:
	virtual void NativeOnInitialized() override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UDynamicEntryBox> Options;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UEGActionButton> ConfirmChoice;

private:
	FName Selection;
};

UCLASS(Abstract)
class ELYGAMBITUI_API UEGRunResult : public UEGModalScreen
{
	GENERATED_BODY()
public:
	virtual bool CanDismiss() const override { return false; }

protected:
	virtual void NativeOnInitialized() override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override { return NewRun; }
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UEGActionButton> Retry;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UEGActionButton> NewRun;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UEGActionButton> ToTitle;
};
