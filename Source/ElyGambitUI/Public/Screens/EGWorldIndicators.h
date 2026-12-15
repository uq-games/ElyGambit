#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ViewModels/EGCombatFeedbackViewModel.h"
#include "EGWorldIndicators.generated.h"

class UCommonTextBlock;
class UImage;
class UProgressBar;

UCLASS(Abstract)
class ELYGAMBITUI_API UEGUnitVitals : public UUserWidget
{
	GENERATED_BODY()
public:
	void SetGauge(const FEGUnitGauge& Data);

protected:
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> Level;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> Status;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UImage> Ascended;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UProgressBar> FriendlyLife;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UProgressBar> HostileLife;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UProgressBar> Energy;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UProgressBar> Protection;

private:
	int32 LastLevel = INDEX_NONE;
};
UCLASS(Abstract)
class ELYGAMBITUI_API UEGDamageNumber : public UUserWidget
{
	GENERATED_BODY()
public:
	void SetValue(const FEGFloatingValue& Data);

protected:
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> Hit;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> Skill;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> Received;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> Heal;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> Absorb;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> Evade;

private:
	TWeakObjectPtr<UCommonTextBlock> Caption;
	int32 LastNumber = INDEX_NONE;
};
