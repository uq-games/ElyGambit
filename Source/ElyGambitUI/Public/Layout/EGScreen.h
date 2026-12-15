#pragma once

#include "CoreMinimal.h"
#include "CommonActivatableWidget.h"
#include "CommonButtonBase.h"
#include "Input/UIActionBindingHandle.h"
#include "EGScreen.generated.h"

class UCommonTextBlock;
class UEGViewModelSubsystem;

// WBP_ActionButton supplies the label. Its CommonButtonStyle supplies all brushes and text states.
UCLASS(Abstract)
class ELYGAMBITUI_API UEGActionButton : public UCommonButtonBase
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable)
	void SetCaption(FText Text);
	const FText& GetCaption() const { return Caption; }

protected:
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> ButtonLabel;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Label", meta = (ExposeOnSpawn = "true"))
	FText Caption;
	virtual void NativePreConstruct() override;
	virtual void NativeOnCurrentTextStyleChanged() override;
	virtual void NativeOnHovered() override;
};

UCLASS(Abstract)
class ELYGAMBITUI_API UEGScreen : public UCommonActivatableWidget
{
	GENERATED_BODY()
public:
	explicit UEGScreen(const FObjectInitializer& Initializer);
	virtual TOptional<FUIInputConfig> GetDesiredInputConfig() const override;
	virtual bool AllowsBoardInput() const { return false; }
	virtual bool CanDismiss() const { return true; }
	FName Id() const { return ScreenId; }
	void SetId(FName Id) { ScreenId = Id; }
	virtual FGameplayTag Layer() const;

protected:
	UEGViewModelSubsystem& Session() const;
	virtual void NativeOnInitialized() override;
	virtual void NativePreConstruct() override;
	virtual bool NativeOnHandleBackAction() override;
	void Back();

private:
	FName ScreenId;
};

UCLASS(Abstract)
class ELYGAMBITUI_API UEGModalScreen : public UEGScreen
{
	GENERATED_BODY()
public:
	explicit UEGModalScreen(const FObjectInitializer& Initializer);
	virtual FGameplayTag Layer() const override;
};

UCLASS(Abstract)
class ELYGAMBITUI_API UEGOverlayScreen : public UEGScreen
{
	GENERATED_BODY()
public:
	explicit UEGOverlayScreen(const FObjectInitializer& Initializer);
	virtual TOptional<FUIInputConfig> GetDesiredInputConfig() const override { return {}; }
	virtual FGameplayTag Layer() const override;
};
