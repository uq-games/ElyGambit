#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "EGPauseMenuWidget.generated.h"

class AEGChessGameMode;
class UButton;
class UEGMainMenuSettingsWidget;

/** Single-player pause UI. Its pause request is independent of combat presentation holds. */
UCLASS()
class ELYGAMBIT_API UEGPauseMenuWidget : public UUserWidget
{
 GENERATED_BODY()
public:
 bool OpenMenu();
 bool HasValidLayout() const;
 bool IsMenuOpen() const { return bMenuOpen; }
 void HandleEscape();
 void CloseMenu();
protected:
 virtual void NativeOnInitialized() override;
 virtual void NativeDestruct() override;
private:
 void BuildNativeLayout();
 bool CanReleasePause() const { return !bOwnPause; }
 void ReleaseOwnedPause();
 void SettingsClosed();
 UFUNCTION() void ContinueClicked();
 UFUNCTION() void SettingsClicked();
 UFUNCTION() void ReturnMenuClicked();
 UFUNCTION() void ExitClicked();
 // The four controls are required at runtime. Optional binding lets the native fallback provide them.
 UPROPERTY(Transient, meta=(BindWidgetOptional)) TObjectPtr<UButton> PauseContinue;
 UPROPERTY(Transient, meta=(BindWidgetOptional)) TObjectPtr<UButton> PauseSettings;
 UPROPERTY(Transient, meta=(BindWidgetOptional)) TObjectPtr<UButton> PauseReturnMenu;
 UPROPERTY(Transient, meta=(BindWidgetOptional)) TObjectPtr<UButton> PauseExit;
 UPROPERTY(Transient) TObjectPtr<UEGMainMenuSettingsWidget> Settings;
 TWeakObjectPtr<AEGChessGameMode> PauseMode;
 FDelegateHandle PauseHandle;
 bool bOwnPause=false;
 bool bMenuOpen=false;
};
