#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GameplayTagContainer.h"
#include "EGRootLayoutWidget.generated.h"

class UCommonActivatableWidgetStack;
class UEGScreen;

/** The WBP owns all panels. CommonUI owns activation, focus, transitions and instance pooling. */
UCLASS(Abstract)
class ELYGAMBITUI_API UEGRootLayoutWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	UCommonActivatableWidgetStack* Stack(FGameplayTag Layer) const;
	UEGScreen* Active(FGameplayTag Layer) const;
	UEGScreen* Push(FName Id, TSubclassOf<UEGScreen> Screen);
	void Clear(FGameplayTag Layer);
	void ResetLayout();

protected:
	virtual FReply NativeOnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCommonActivatableWidgetStack> Game;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCommonActivatableWidgetStack> GameMenu;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCommonActivatableWidgetStack> Modal;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCommonActivatableWidgetStack> Overlay;
};
