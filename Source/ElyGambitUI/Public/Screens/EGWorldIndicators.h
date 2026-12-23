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
#if WITH_DEV_AUTOMATION_TESTS
	FVector2D LaunchPoint = FVector2D::ZeroVector;
#endif
	FVector2D HalfInk() const { return Ink; }
	// Allow a wider total during the attack. The slot can narrow again after the overshoot.
	FVector2D FlightInk(float Progress) const
	{
		return FVector2D(Progress < PeakTime ? BatchHalfWidth : Ink.X, Ink.Y);
	}
	// Reserve the four-digit sum during focus fire, even after the initial pop.
	FVector2D PlanningInk(const FEGFloatingValue& Data) const
	{
		return Data.bConcentrated ? FVector2D(BatchHalfWidth, Ink.Y) : FlightInk(Data.Progress);
	}
	static constexpr float PeakTime = .14f;
	static float PeakScale(const FEGFloatingValue& Data);
	static float PopScale(const FEGFloatingValue& Data);
	static FVector2D Travel(const FEGFloatingValue& Data);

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
	FVector2D Ink = FVector2D::ZeroVector;
	double BatchHalfWidth = 0.;
	TWeakObjectPtr<UCommonTextBlock> Caption;
	int32 LastNumber = INDEX_NONE;
	bool bEmphasized = false;
	bool bStarred = false;
	bool bLongBatch = false;
	FSlateFontInfo NormalFont;
	FSlateColor NormalColor;
};
