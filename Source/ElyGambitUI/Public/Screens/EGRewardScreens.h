#pragma once

#include "CoreMinimal.h"
#include "Layout/EGScreen.h"
#include "ViewModels/EGStigmataViewModel.h"
#include "EGRewardScreens.generated.h"

class UImage;
class URichTextBlock;
class UDynamicEntryBox;

USTRUCT(BlueprintType)
struct ELYGAMBITUI_API FEGSignetPortrait
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, Category = "Artwork")
	TObjectPtr<UTexture2D> Art;
	UPROPERTY(EditAnywhere, Category = "Artwork")
	TObjectPtr<UTexture2D> Crest;
	/** Packed UV bounds in left, right, top, bottom order. */
	UPROPERTY(EditAnywhere, Category = "Artwork")
	FLinearColor Crop = FLinearColor(0, 1, 0, 1);
};

USTRUCT(BlueprintType)
struct ELYGAMBITUI_API FEGSignetComposition
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, Category = "Artwork")
	FName Choice;
	UPROPERTY(EditAnywhere, Category = "Artwork")
	TArray<FEGSignetPortrait> Members;
};

UCLASS(Abstract)
class ELYGAMBITUI_API UEGSignetCard : public UCommonButtonBase
{
	GENERATED_BODY()
public:
	void Present(const FEGSignetChoice& Entry);
	FName Key() const { return Signet.Id; }
	void ReflectSelection(FName Selection);

protected:
	UPROPERTY(EditDefaultsOnly, Category = "Artwork")
	TArray<FEGSignetComposition> Compositions;
	UPROPERTY(EditDefaultsOnly, Category = "Artwork")
	TObjectPtr<UTexture2D> CornerLight;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> LeftPortrait;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> MiddlePortrait;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> RightPortrait;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> LeftCrest;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> MiddleCrest;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> RightCrest;
	void ApplyPortraits(const FEGSignetChoice& Entry);
	virtual void NativeOnPressed() override;
	virtual void NativeOnReleased() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;
	virtual void NativeOnClicked() override;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> HoldRing;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> HoldProgress;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> HoldLabel;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> FocusGlow;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> ActivePlate;
	void ResetHold();
	void DrawSelection(float Progress, float Flash);
	void TrySeal(double Now);
	void CancelSeal();
	static constexpr double HoldSeconds = .85;
	static constexpr double FlashSeconds = .22;
	double FlashStart = -1.;
	int32 LastPercent = INDEX_NONE;
	UPROPERTY(Transient)
	TObjectPtr<class UMaterialInstanceDynamic> FrameMaterial;
	UPROPERTY(Transient)
	TObjectPtr<class UMaterialInstanceDynamic> FillMaterial;
	double PressTime = -1.;
	float FocusAmount = 0.f;
	bool bHoldSound = false;
	bool bCommitted = false;
	virtual void NativeOnHovered() override;
	virtual void NativeOnUnhovered() override;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> SignetTitle;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> SignetClass;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> Description;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<URichTextBlock> Engraving;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> BondPill0;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> BondLabel0;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> BondPill1;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> BondLabel1;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> BondPill2;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> BondLabel2;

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

	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> Imprint;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> Gleam;

private:
	void DrawImprint();
	double ImprintStart = -1.;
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
