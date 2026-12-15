#pragma once

#include "CoreMinimal.h"
#include "Components/SlateWrapperTypes.h"
#include "EGSceneServices.h"
#include "ViewModels/EGViewModel.h"
#include "EGMenuViewModels.generated.h"

UCLASS()
class ELYGAMBITUI_API UEGSceneViewModel final : public UEGViewModel
{
	GENERATED_BODY()
public:
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText Status;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText Speaker;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText Subtitle;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	TObjectPtr<UTexture> MovieFrame;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	ESlateVisibility MovieVisible = ESlateVisibility::Collapsed;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	ESlateVisibility DialogueVisible = ESlateVisibility::Collapsed;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	ESlateVisibility CoverVisible = ESlateVisibility::Visible;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	ESlateVisibility RetryVisible = ESlateVisibility::Collapsed;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	ESlateVisibility ProgressVisible = ESlateVisibility::Collapsed;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	ESlateVisibility SkipVisible = ESlateVisibility::Collapsed;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	bool bCanStart = false;
	void Update(bool bHasTitle);
	void Play();
	void ReturnToTitle();
	void ContinueScene();
	virtual void Disconnect() override;
};

UCLASS()
class ELYGAMBITUI_API UEGSettingsViewModel final : public UEGViewModel
{
	GENERATED_BODY()
public:
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	float Master = 1.f;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	float Music = 1.f;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	float Effects = 1.f;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	float Voice = 1.f;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText MasterText;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText MusicText;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText EffectsText;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText VoiceText;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	ESlateVisibility CheckVisible = ESlateVisibility::Collapsed;
	void Read();
	void Adjust(EEGAudioBus Bus, float Value);
	void Save();

private:
	void Show(EEGAudioBus Bus, float Value);
};

UCLASS()
class ELYGAMBITUI_API UEGLivePatchViewModel final : public UEGViewModel
{
	GENERATED_BODY()
public:
	virtual void Connect() override;
	virtual void Disconnect() override;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText Version;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText Summary;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText NextRun;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	bool bCanCheck = false;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	bool bCanApply = false;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	ESlateVisibility ApplyVisible = ESlateVisibility::Collapsed;
	void Read();
	void Check();
	void Apply();
	int32 OfferedRevision() const { return Candidate; }
	int32 Revision() const { return Current; }

private:
	int32 Current = 0;
	int32 Candidate = INDEX_NONE;
	FDelegateHandle Handle;
};
