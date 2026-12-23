#include "ViewModels/EGMenuViewModels.h"

#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/GameUserSettings.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Layout/EGViewModelSubsystem.h"
#include "UnrealClient.h"
#include "Widgets/SWindow.h"

FEGDisplayChoice UEGSettingsViewModel::ActualDisplay() const
{
	const auto* World = Session().GetWorld();
	const auto* Client = World ? World->GetGameViewport() : nullptr;
	if (const auto* Viewport = Client ? Client->Viewport : nullptr)
	{
		// A PIE render target may be tagged fullscreen inside a windowed Slate host.
		// Confirm the actual top-level mode and the rendered client extent together.
		const auto Window = Client->GetWindow();
		return {Viewport->GetSizeXY(), Window ? Window->GetWindowMode() : Viewport->GetWindowMode()};
	}
	return {};
}

bool UEGSettingsViewModel::AllowVideo() const
{
	const auto* World = Session().GetWorld();
	return !GIsEditor && World && World->WorldType == EWorldType::Game &&
		!FPlatformProperties::HasFixedResolution() && UGameUserSettings::GetGameUserSettings();
}

void UEGSettingsViewModel::ReadVideo()
{
	UndoVideo();
	const auto* Settings = UGameUserSettings::GetGameUserSettings();
	const auto Current = ActualDisplay();
	auto Desktop = Settings ? Settings->GetDesktopResolution() : FIntPoint::ZeroValue;
	if (Desktop.GetMin() < 1) Desktop = Current.Size;
	TArray<FIntPoint> Modes;
	UKismetSystemLibrary::GetSupportedFullscreenResolutions(Modes);
	Display.Open(Current, Desktop, Modes);
}

void UEGSettingsViewModel::CycleMode()
{
	if (Display.StepMode()) Message = FText::GetEmpty();
}

void UEGSettingsViewModel::CycleSize()
{
	if (Display.StepSize()) Message = FText::GetEmpty();
}

void UEGSettingsViewModel::RequestVideo(FEGDisplayChoice Choice) const
{
	if (AllowVideo() && Choice.Size.GetMin() > 0)
	{
		const auto* Settings = UGameUserSettings::GetGameUserSettings();
		UGameUserSettings::RequestResolutionChange(Choice.Size.X, Choice.Size.Y, Choice.Mode, false,
												 Settings->GetClosestMonitorIndex());
	}
}

bool UEGSettingsViewModel::CanConfirmVideo() const
{
	return AllowVideo() && (Display.IsTesting() ? bReadyToKeep : Display.HasChanges());
}

void UEGSettingsViewModel::ApplyVideo()
{
	if (!AllowVideo()) return;
	const double Now = FPlatformTime::Seconds();
	if (Display.IsTesting())
	{
		if (!bReadyToKeep || !Display.Accept(Now, ActualDisplay()))
		{
			UndoVideo();
			Message = FText::FromString(TEXT("未确认画面，已还原"));
			return;
		}
		const auto Confirmed = Display.Original();
		auto* Settings = UGameUserSettings::GetGameUserSettings();
		Settings->SetFullscreenMode(Confirmed.Mode);
		Settings->SetScreenResolution(Confirmed.Size);
		Settings->ConfirmVideoMode();
		Settings->SaveSettings();
		bReadyToKeep = false;
		Seconds = 0;
		Message = FText::FromString(TEXT("已保存画面设置"));
		return;
	}
	if (Display.Preview(Now))
	{
		Message = FText::GetEmpty();
		Seconds = Display.SecondsLeft(Now);
		bReadyToKeep = false;
		RequestVideo(Display.Selection());
	}
}

bool UEGSettingsViewModel::UpdateTrial()
{
	if (!Display.IsTesting()) return false;
	const int32 Left = Display.SecondsLeft(FPlatformTime::Seconds());
	if (Left == 0)
	{
		UndoVideo();
		Message = FText::FromString(TEXT("确认超时，已还原画面"));
		return true;
	}
	const bool bMatches = ActualDisplay() == Display.Selection();
	if (Left == Seconds && bMatches == bReadyToKeep) return false;
	Seconds = Left;
	bReadyToKeep = bMatches;
	return true;
}

void UEGSettingsViewModel::UndoVideo()
{
	if (Display.IsTesting()) RequestVideo(Display.Original());
	Display.Discard();
	bReadyToKeep = false;
	Seconds = 0;
	Message = FText::GetEmpty();
}

void UEGSettingsViewModel::Disconnect()
{
	UndoVideo();
}
