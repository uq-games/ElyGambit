#pragma once

#include "CoreMinimal.h"
#include "Layout/EGScreen.h"
#include "EGMenuScreens.generated.h"

class UImage;
class USlider;
class UTexture;

UCLASS(Abstract)
class ELYGAMBITUI_API UEGMainMenu : public UEGScreen
{
	GENERATED_BODY()
public:
	virtual bool CanDismiss() const override { return false; }

protected:
	virtual void NativeOnInitialized() override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override { return OpeningStart; }
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UEGActionButton> OpeningStart;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UEGActionButton> OpeningSettings;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UEGActionButton> OpeningQuit;
};

UCLASS(Abstract)
class ELYGAMBITUI_API UEGSettingsModal : public UEGModalScreen
{
	GENERATED_BODY()
protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeOnActivated() override;
	virtual void NativeOnDeactivated() override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override { return CloseSettings; }
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<USlider> MasterVolume;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<USlider> MusicVolume;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<USlider> EffectVolume;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<USlider> VoiceVolume;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UEGActionButton> CloseSettings;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UEGActionButton> OpenUpdates;

private:
	UFUNCTION()
	void MasterChanged(float Value);
	UFUNCTION()
	void MusicChanged(float Value);
	UFUNCTION()
	void EffectChanged(float Value);
	UFUNCTION()
	void VoiceChanged(float Value);
};

UCLASS(Abstract)
class ELYGAMBITUI_API UEGLivePatchModal : public UEGModalScreen
{
	GENERATED_BODY()
protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeOnActivated() override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override { return ClosePatch; }
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UEGActionButton> CheckNow;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UEGActionButton> AcceptPatch;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UEGActionButton> ClosePatch;
};

UCLASS(Abstract)
class ELYGAMBITUI_API UEGPauseMenu : public UEGModalScreen
{
	GENERATED_BODY()
protected:
	virtual void NativeOnInitialized() override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override { return Resume; }
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UEGActionButton> Resume;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UEGActionButton> Settings;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UEGActionButton> Quit;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UEGActionButton> ToTitle;
};

UCLASS(Abstract)
class ELYGAMBITUI_API UEGOpeningLoadingOverlay : public UEGOverlayScreen
{
	GENERATED_BODY()
protected:
	virtual void NativeOnInitialized() override;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UEGActionButton> Reload;
};

UCLASS(Abstract)
class ELYGAMBITUI_API UEGCinematicOverlay : public UEGOverlayScreen
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable)
	void SetFilm(UTexture* Frame);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeOnDeactivated() override;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UImage> MovieSurface;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UEGActionButton> SkipScene;
};
