#include "Screens/EGMenuScreens.h"

#include "Components/Image.h"
#include "Components/Slider.h"
#include "Engine/Texture.h"
#include "Layout/EGViewModelSubsystem.h"
#include "ViewModels/EGMenuViewModels.h"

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
	CloseSettings->OnClicked().AddUObject(&Session(), &UEGViewModelSubsystem::Back);
	OpenUpdates->OnClicked().AddUObject(&Session(), &UEGViewModelSubsystem::OpenUpdates);
}

void UEGSettingsModal::NativeOnActivated()
{
	Super::NativeOnActivated();
	Session().Model<UEGSettingsViewModel>()->Read();
}

void UEGSettingsModal::NativeOnDeactivated()
{
	if (GetWorld() && !Session().IsClosing())
	{
		Session().Model<UEGSettingsViewModel>()->Save();
	}
	Super::NativeOnDeactivated();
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
	Reload->OnClicked().AddUObject(Session().Model<UEGSceneViewModel>(), &UEGSceneViewModel::ReturnToTitle);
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
