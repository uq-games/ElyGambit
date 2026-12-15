#include "Layout/EGScreen.h"

#include "CommonInputModeTypes.h"
#include "CommonTextBlock.h"
#include "EGGameplayTags.h"
#include "Engine/World.h"
#include "Layout/EGViewModelSubsystem.h"

void UEGActionButton::SetCaption(FText Text)
{
	Caption = MoveTemp(Text);
	if (ButtonLabel)
	{
		ButtonLabel->SetText(Caption);
	}
}

void UEGActionButton::NativePreConstruct()
{
	Super::NativePreConstruct();
	if (ButtonLabel)
	{
		if (auto StyleClass = GetCurrentTextStyleClass())
		{
			ButtonLabel->SetStyle(StyleClass);
		}
		ButtonLabel->SetText(Caption);
	}
}

void UEGActionButton::NativeOnCurrentTextStyleChanged()
{
	Super::NativeOnCurrentTextStyleChanged();
	if (ButtonLabel)
	{
		if (auto StyleClass = GetCurrentTextStyleClass())
		{
			ButtonLabel->SetStyle(StyleClass);
		}
	}
}

void UEGActionButton::NativeOnHovered()
{
	Super::NativeOnHovered();
	if (!IsDesignTime() && GetWorld())
	{
		if (auto* UI = GetWorld()->GetSubsystem<UEGViewModelSubsystem>())
		{
			UI->PlayUI(TEXT("Hover"));
		}
	}
}

UEGScreen::UEGScreen(const FObjectInitializer& Initializer) : Super(Initializer)
{
	bIsBackHandler = true;
	bIsBackActionDisplayedInActionBar = false;
}

FGameplayTag UEGScreen::Layer() const
{
	return EGTags::UILayerGameMenu;
}

UEGViewModelSubsystem& UEGScreen::Session() const
{
	return *GetWorld()->GetSubsystem<UEGViewModelSubsystem>();
}

void UEGScreen::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (!IsDesignTime() && GetOwningPlayer())
	{
		Session().BindSources(*this);
	}
}

void UEGScreen::NativePreConstruct()
{
	Super::NativePreConstruct();
	// Pooled activatables can be reconstructed after their MVVM extension has released its sources.
	if (!IsDesignTime() && GetOwningPlayer())
	{
		Session().BindSources(*this);
	}
}

TOptional<FUIInputConfig> UEGScreen::GetDesiredInputConfig() const
{
	return FUIInputConfig(AllowsBoardInput() ? ECommonInputMode::All : ECommonInputMode::Menu,
						  AllowsBoardInput() ? EMouseCaptureMode::CaptureDuringMouseDown : EMouseCaptureMode::NoCapture,
						  EMouseLockMode::DoNotLock, false);
}

bool UEGScreen::NativeOnHandleBackAction()
{
	if (!IsActivated())
	{
		return false;
	}
	Back();
	return true;
}

void UEGScreen::Back()
{
	Session().Back();
}

UEGModalScreen::UEGModalScreen(const FObjectInitializer& Initializer) : Super(Initializer)
{
	bIsModal = true;
}

FGameplayTag UEGModalScreen::Layer() const
{
	return EGTags::UILayerModal;
}

UEGOverlayScreen::UEGOverlayScreen(const FObjectInitializer& Initializer) : Super(Initializer)
{
	bIsBackHandler = false;
	bSupportsActivationFocus = false;
}

FGameplayTag UEGOverlayScreen::Layer() const
{
	return EGTags::UILayerOverlay;
}
