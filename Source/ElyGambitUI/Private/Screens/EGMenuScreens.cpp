#include "Screens/EGMenuScreens.h"
#include "Layout/EGFeather.h"
#include "Components/CanvasPanelSlot.h"

#include "Components/Image.h"
#include "Components/Slider.h"
#include "CommonTextBlock.h"
#include "Engine/Texture.h"
#include "Engine/Texture2D.h"
#include "Layout/EGViewModelSubsystem.h"
#include "ViewModels/EGMenuViewModels.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SOverlay.h"

TSharedRef<SWidget> UEGMainMenu::RebuildWidget()
{
	// The authored WBP still owns all controls and focus. The removable layer cannot intercept a click.
	auto Controls = Super::RebuildWidget();
	return SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SScaleBox)
			.Stretch(EStretch::ScaleToFill)
			.Clipping(EWidgetClipping::ClipToBounds)
			.Visibility(EVisibility::HitTestInvisible)
			[
				SAssignNew(Background, SImage)
				.Image(&TitleBrush)
				.Visibility(TitleBrush.GetResourceObject() ? EVisibility::HitTestInvisible : EVisibility::Collapsed)
			]
		]
		+ SOverlay::Slot()[Controls];
}

void UEGMainMenu::SetTitlePicture(UTexture2D* Texture)
{
	if (Texture == TitleBrush.GetResourceObject())
	{
		return;
	}
	TitleBrush.SetResourceObject(Texture);
	TitleBrush.DrawAs = ESlateBrushDrawType::Image;
	TitleBrush.SetImageSize(Texture ? FVector2f(Texture->GetSizeX(), Texture->GetSizeY()) : FVector2f::ZeroVector);
	if (Background)
	{
		Background->SetVisibility(Texture ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
		Background->Invalidate(EInvalidateWidgetReason::Layout | EInvalidateWidgetReason::Paint);
	}
}

void UEGMainMenu::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	Background.Reset();
}

void UEGMainMenu::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	auto& UI = Session();
	OpeningStart->OnClicked().AddUObject(UI.Model<UEGSceneViewModel>(), &UEGSceneViewModel::Play);
	OpeningSettings->OnClicked().AddUObject(&UI, &UEGViewModelSubsystem::OpenSettings);
	OpeningQuit->OnClicked().AddUObject(&UI, &UEGViewModelSubsystem::QuitGame);
}

void UEGSettingsModal::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	MasterVolume->OnValueChanged.AddDynamic(this, &ThisClass::MasterChanged);
	MusicVolume->OnValueChanged.AddDynamic(this, &ThisClass::MusicChanged);
	EffectVolume->OnValueChanged.AddDynamic(this, &ThisClass::EffectChanged);
	VoiceVolume->OnValueChanged.AddDynamic(this, &ThisClass::VoiceChanged);
	CloseSettings->OnClicked().AddUObject(this, &ThisClass::FinishOrUndo);
	WindowChoice->OnClicked().AddUObject(this, &ThisClass::StepWindow);
	ResolutionChoice->OnClicked().AddUObject(this, &ThisClass::StepResolution);
	ApplyDisplay->OnClicked().AddUObject(this, &ThisClass::ApplyOrKeep);
	OpenUpdates->OnClicked().AddUObject(&Session(), &UEGViewModelSubsystem::OpenUpdates);
}

void UEGSettingsModal::NativeOnActivated()
{
	Super::NativeOnActivated();
	Session().Model<UEGSettingsViewModel>()->Read();
	ShowVideo();
}

void UEGSettingsModal::NativeOnDeactivated()
{
	if (GetWorld() && !Session().IsClosing())
	{
		Session().Model<UEGSettingsViewModel>()->Save();
	}
	Super::NativeOnDeactivated();
}

void UEGSettingsModal::StepWindow()
{
	Session().Model<UEGSettingsViewModel>()->CycleMode();
	ShowVideo();
}

void UEGSettingsModal::StepResolution()
{
	Session().Model<UEGSettingsViewModel>()->CycleSize();
	ShowVideo();
}

void UEGSettingsModal::ApplyOrKeep()
{
	Session().Model<UEGSettingsViewModel>()->ApplyVideo();
	ShowVideo();
}

void UEGSettingsModal::FinishOrUndo()
{
	if (!IsActivated()) return;
	auto* VM = Session().Model<UEGSettingsViewModel>();
	if (VM->Options().IsTesting() || VM->Options().HasChanges())
	{
		VM->UndoVideo();
		ShowVideo();
		return;
	}
	Back();
}

bool UEGSettingsModal::NativeOnHandleBackAction()
{
	if (!IsActivated()) return false;
	FinishOrUndo();
	return true;
}

void UEGSettingsModal::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);
	if (IsActivated() && !Session().IsClosing() && Session().Model<UEGSettingsViewModel>()->UpdateTrial())
	{
		ShowVideo();
	}
}

void UEGSettingsModal::ShowVideo()
{
	const auto* VM = Session().Model<UEGSettingsViewModel>();
	const auto& State = VM->Options();
	const auto Draft = State.Selection();
	const bool bTrial = State.IsTesting();
	const bool bBorderless = Draft.Mode == EWindowMode::WindowedFullscreen;
	WindowChoice->SetCaption(FText::FromString(bBorderless ? TEXT("无边框全屏  ›") :
		Draft.Mode == EWindowMode::Fullscreen ? TEXT("全屏  ›") : TEXT("窗口化  ›")));
	WindowChoice->SetIsEnabled(!bTrial);
	ResolutionChoice->SetCaption(FText::FromString(FString::Printf(TEXT("%d × %d%s"), Draft.Size.X,
		Draft.Size.Y, State.CanResize() ? TEXT("  ›") : TEXT(""))));
	ResolutionChoice->SetIsEnabled(State.CanResize());
	ApplyDisplay->SetCaption(bTrial ? FText::FromString(FString::Printf(TEXT("保留 (%d)"), VM->Countdown()))
									: FText::FromString(TEXT("应用画面")));
	ApplyDisplay->SetIsEnabled(VM->CanConfirmVideo());
	CloseSettings->SetCaption(FText::FromString(State.HasChanges() ? TEXT("还原") : TEXT("完成")));
	OpenUpdates->SetIsEnabled(!State.HasChanges());

	const TCHAR* Hint = TEXT("点击切换画面选项，应用后可预览 15 秒");
	if (bTrial)
		Hint = VM->CanConfirmVideo() ? TEXT("保留当前画面？倒计时结束后自动还原")
									 : TEXT("正在切换画面，未成功将自动还原");
	else if (!VM->AllowVideo())
		Hint = TEXT("可预览选项，在独立游戏中应用画面设置");
	else if (bBorderless)
		Hint = TEXT("无边框全屏使用桌面分辨率");
	VideoHint->SetText(VM->VideoMessage().IsEmpty() ? FText::FromString(Hint) : VM->VideoMessage());
}

void UEGSettingsModal::MasterChanged(float Value)
{
	Session().Model<UEGSettingsViewModel>()->Adjust(EEGAudioBus::Master, Value);
}
void UEGSettingsModal::MusicChanged(float Value)
{
	Session().Model<UEGSettingsViewModel>()->Adjust(EEGAudioBus::Music, Value);
}
void UEGSettingsModal::EffectChanged(float Value)
{
	Session().Model<UEGSettingsViewModel>()->Adjust(EEGAudioBus::Effects, Value);
}
void UEGSettingsModal::VoiceChanged(float Value)
{
	Session().Model<UEGSettingsViewModel>()->Adjust(EEGAudioBus::Voice, Value);
}

void UEGLivePatchModal::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	auto* Patch = Session().Model<UEGLivePatchViewModel>();
	CheckNow->OnClicked().AddUObject(Patch, &UEGLivePatchViewModel::Check);
	AcceptPatch->OnClicked().AddUObject(Patch, &UEGLivePatchViewModel::Apply);
	ClosePatch->OnClicked().AddUObject(&Session(), &UEGViewModelSubsystem::Back);
}

void UEGLivePatchModal::NativeOnActivated()
{
	Super::NativeOnActivated();
	Session().Model<UEGLivePatchViewModel>()->Read();
}

void UEGPauseMenu::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	auto& UI = Session();
	Resume->OnClicked().AddUObject(&UI, &UEGViewModelSubsystem::Back);
	Settings->OnClicked().AddUObject(&UI, &UEGViewModelSubsystem::OpenSettings);
	Quit->OnClicked().AddUObject(&UI, &UEGViewModelSubsystem::QuitGame);
	ToTitle->OnClicked().AddUObject(&UI, &UEGViewModelSubsystem::MainMenu);
}

void UEGOpeningLoadingOverlay::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	SkipScene->OnClicked().AddUObject(Session().Model<UEGSceneViewModel>(), &UEGSceneViewModel::ContinueScene);
	Reload->OnClicked().AddUObject(Session().Model<UEGSceneViewModel>(), &UEGSceneViewModel::ReturnToTitle);
}

void UEGOpeningLoadingOverlay::SetProgress(float Fraction)
{
	if (LoadingFill && LoadingSpark)
	{
		const float Width = CastChecked<UCanvasPanelSlot>(LoadingFill->Slot)->GetSize().X;
		LoadingFill->SetRenderTransformPivot(FVector2D(0., .5));
		LoadingFill->SetRenderScale(FVector2D(FMath::Max(Fraction, .0001f), 1.));
		LoadingSpark->SetRenderTranslation(FVector2D(Fraction * Width, 0.));
	}
}

void UEGCinematicOverlay::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	SkipScene->OnClicked().AddUObject(Session().Model<UEGSceneViewModel>(), &UEGSceneViewModel::ContinueScene);
}

void UEGCinematicOverlay::SetFilm(UTexture* Frame)
{
	if (MovieSurface)
	{
		MovieSurface->SetBrushResourceObject(Frame);
	}
}

void UEGCinematicOverlay::NativeOnDeactivated()
{
	SetFilm(nullptr);
	Super::NativeOnDeactivated();
}
