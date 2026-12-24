#include "ViewModels/EGMenuViewModels.h"

#include "Engine/Texture.h"
#include "Engine/Texture2D.h"
#include "Layout/EGViewModelSubsystem.h"
#include "Run/EGRunDirectorSubsystem.h"
#include "Run/EGRunResourceSubsystem.h"
#include "Engine/World.h"

UEGViewModelSubsystem& UEGViewModel::Session() const
{
	return *CastChecked<UEGViewModelSubsystem>(GetOuter());
}

namespace
{
	ESlateVisibility LabelVisibility(bool bVisible)
	{
		return bVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
	}
} // namespace

void UEGSceneViewModel::Update(bool bHasTitle)
{
	const auto* View = Session().Scene();
	if (!View)
	{
		return;
	}
	const auto State = View->State();
	const bool bLoading = State == EEGSceneState::Loading || State == EEGSceneState::Opening;
	if (!bLoading)
	{
		UE_MVVM_SET_PROPERTY_VALUE(Progress, State == EEGSceneState::Board ? 1.f : 0.f);
		UE_MVVM_SET_PROPERTY_VALUE(ProgressText,
								   FText::FromString(State == EEGSceneState::Board ? TEXT("100%") : TEXT("0%")));
	}
	const bool bFailed = State == EEGSceneState::Failed;
	const bool bMovie = View->MovieFrame() != nullptr;
	const FText Line = View->Subtitle();
	const bool bDialogue = State == EEGSceneState::Finale && !bMovie && !Line.IsEmpty();
	const bool bCanSkip =
		State == EEGSceneState::Opening || State == EEGSceneState::Finale || State == EEGSceneState::Transformation;
	UE_MVVM_SET_PROPERTY_VALUE(bCanStart, Session().IsAtTitle());
	UE_MVVM_SET_PROPERTY_VALUE(CoverVisible, LabelVisibility(!bHasTitle || bFailed));
	UE_MVVM_SET_PROPERTY_VALUE(Status, FText::FromString(bFailed	 ? TEXT("场景未能加载")
														 : bHasTitle ? TEXT("正在准备棋局")
																	 : TEXT("正在进入庭院")));
	UE_MVVM_SET_PROPERTY_VALUE(RetryVisible, bFailed ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	UE_MVVM_SET_PROPERTY_VALUE(ProgressVisible, LabelVisibility(bLoading || State == EEGSceneState::Board));
	UE_MVVM_SET_PROPERTY_VALUE(SkipVisible, bCanSkip ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	UE_MVVM_SET_PROPERTY_VALUE(Speaker, View->Speaker());
	UE_MVVM_SET_PROPERTY_VALUE(Subtitle, Line);
	UE_MVVM_SET_PROPERTY_VALUE(DialogueVisible, LabelVisibility(bDialogue));
	UE_MVVM_SET_PROPERTY_VALUE(MovieFrame, TObjectPtr<UTexture>(View->MovieFrame()));
	UE_MVVM_SET_PROPERTY_VALUE(MovieVisible, LabelVisibility(bMovie));
}

void UEGSceneViewModel::Sample(float Delta)
{
	const auto* Stream = Session().GetWorld()->GetSubsystem<UEGRunResourceSubsystem>();
	const float Actual = Stream->Progress();
	const float Value = Actual >= 1.f ? 1.f : FMath::FInterpTo(Progress, FMath::Max(Progress, Actual), Delta, 9.f);
	const int32 Percent = FMath::FloorToInt(Value * 100.f);
	if (ProgressText.IsEmpty() || Percent != FMath::FloorToInt(Progress * 100.f))
	{
		UE_MVVM_SET_PROPERTY_VALUE(ProgressText, FText::FromString(FString::Printf(TEXT("%d%%"), Percent)));
	}
	UE_MVVM_SET_PROPERTY_VALUE(Progress, Value);
}

void UEGSceneViewModel::Play()
{
	if (!bCanStart || !Session().IsAtTitle())
	{
		return;
	}
	auto* View = Session().Scene();
	if (View && View->StartGame())
	{
		UE_MVVM_SET_PROPERTY_VALUE(bCanStart, false);
	}
}

void UEGSceneViewModel::ReturnToTitle()
{
	Session().MainMenu();
}

void UEGSceneViewModel::ContinueScene()
{
	if (auto* View = Session().Scene())
	{
		View->Skip();
	}
}

void UEGSceneViewModel::Disconnect()
{
	MovieFrame = nullptr;
}

void UEGSettingsViewModel::Read()
{
	ReadVideo();
	if (const auto* Service = Session().Audio())
	{
		for (auto Bus : {EEGAudioBus::Master, EEGAudioBus::Music, EEGAudioBus::Effects, EEGAudioBus::Voice})
		{
			Show(Bus, Service->Level(Bus));
		}
	}
	UE_MVVM_SET_PROPERTY_VALUE(CheckVisible,
							   Session().IsAtTitle() ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
}

void UEGSettingsViewModel::Show(EEGAudioBus Bus, float Value)
{
	const auto Percent = FText::AsNumber(FMath::RoundToInt(100.f * Value));
	switch (Bus)
	{
		case EEGAudioBus::Master:
			UE_MVVM_SET_PROPERTY_VALUE(Master, Value);
			UE_MVVM_SET_PROPERTY_VALUE(MasterText, Percent);
			break;
		case EEGAudioBus::Music:
			UE_MVVM_SET_PROPERTY_VALUE(Music, Value);
			UE_MVVM_SET_PROPERTY_VALUE(MusicText, Percent);
			break;
		case EEGAudioBus::Effects:
			UE_MVVM_SET_PROPERTY_VALUE(Effects, Value);
			UE_MVVM_SET_PROPERTY_VALUE(EffectsText, Percent);
			break;
		case EEGAudioBus::Voice:
			UE_MVVM_SET_PROPERTY_VALUE(Voice, Value);
			UE_MVVM_SET_PROPERTY_VALUE(VoiceText, Percent);
			break;
	}
}

void UEGSettingsViewModel::Adjust(EEGAudioBus Bus, float Value)
{
	if (!FMath::IsFinite(Value))
	{
		return;
	}
	if (auto* Service = Session().Audio())
	{
		// A bound slider can echo its initial value during MVVM initialization.
		if (FMath::IsNearlyEqual(Service->Level(Bus), Value))
		{
			return;
		}
		Service->SetLevel(Bus, FMath::Clamp(Value, 0.f, 1.f));
		Show(Bus, Service->Level(Bus));
	}
}

void UEGSettingsViewModel::Save()
{
	UndoVideo();
	if (auto* Service = Session().Audio())
	{
		Service->SaveLevels();
	}
}

void UEGLivePatchViewModel::Connect()
{
	if (auto* Provider = Session().Patch())
	{
		Handle = Provider->PatchChanged().AddUObject(this, &ThisClass::Read);
	}
	Read();
}

void UEGLivePatchViewModel::Disconnect()
{
	if (auto* Provider = Session().Patch())
	{
		Provider->PatchChanged().Remove(Handle);
	}
	Handle.Reset();
}

UTexture2D* UEGLivePatchViewModel::TitlePicture() const
{
	return ActivePicture.Get();
}

void UEGLivePatchViewModel::Read()
{
	const auto* Provider = Session().Patch();
	const auto State = Provider ? Provider->ReadPatchStatus() : FEGLivePatchStatus{};
	ActivePicture = State.TitlePicture;
	Current = State.Active.Revision;
	Candidate = State.Pending ? State.Pending->Revision : INDEX_NONE;
	const bool bBusy = State.State == EEGManifestState::Polling;
	const bool bOffer = State.Pending.IsSet() && Session().IsAtTitle();
	const bool bEnabled = Provider && !bBusy && Session().IsAtTitle();
	const TCHAR* Text = TEXT("暂时无法检查更新，当前配置仍可使用。");
	switch (State.State)
	{
		case EEGManifestState::Current:
			Text = ActivePicture.IsValid() ? TEXT("星海棋局已启用，可以离线游玩。") : TEXT("已是最新配置，可以离线游玩。");
			break;
		case EEGManifestState::Polling:
			Text = TEXT("正在检查配置…");
			break;
		case EEGManifestState::Available:
			Text = State.OfferedPicture.IsValid() ? TEXT("星海棋局  ·  更新开局画面与补给")
				: ActivePicture.IsValid() ? TEXT("重返庭院  ·  恢复原开局画面") : TEXT("已验证新的局间配置。");
			break;
		case EEGManifestState::Rejected:
			Text = TEXT("配置未通过校验，已保留当前版本。");
			break;
		case EEGManifestState::SaveFailed:
			Text = TEXT("保存失败，可以重新确认。");
			break;
		default:
			break;
	}
	UE_MVVM_SET_PROPERTY_VALUE(
		Version, FText::FromString(FString::Printf(TEXT("版本 %s　配置 %d"), FEGLivePatchStatus::Version, Current)));
	UE_MVVM_SET_PROPERTY_VALUE(Summary, FText::FromString(Text));
	const auto Details = bOffer ? FString::Printf(TEXT("确认后立即生效，下一局初始崩坏能为 %d。"),
												  State.Pending->StartingGold.Get(0))
		: State.Active.StartingGold.IsSet()
			? FString::Printf(TEXT("当前初始崩坏能为 %d，已开始的对局不受影响。"), State.Active.StartingGold.GetValue())
			: FString(TEXT("配置只在主菜单确认后生效，不影响进行中的对局。"));
	UE_MVVM_SET_PROPERTY_VALUE(NextRun, FText::FromString(Details));
	UE_MVVM_SET_PROPERTY_VALUE(bCanCheck, bEnabled);
	UE_MVVM_SET_PROPERTY_VALUE(bCanApply, bEnabled && bOffer && State.bCanConfirm);
	UE_MVVM_SET_PROPERTY_VALUE(ApplyVisible, bOffer ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	Session().OnPatchChanged();
}

void UEGLivePatchViewModel::Check()
{
	if (auto* Provider = Session().Patch(); Provider && bCanCheck)
	{
		Provider->RequestManifest();
	}
}

void UEGLivePatchViewModel::Apply()
{
	if (auto* Provider = Session().Patch(); Provider && bCanApply)
	{
		const int32 RevisionAtConfirmation = Candidate;
		if (!Provider->ConfirmManifest(RevisionAtConfirmation))
		{
			Read();
		}
	}
}
