#include "Layout/EGRootLayoutWidget.h"

#include "EGGameplayTags.h"
#include "Layout/EGScreen.h"
#include "Layout/EGViewModelSubsystem.h"
#include "Screens/EGBoardScreens.h"
#include "Engine/World.h"
#include "Widgets/CommonActivatableWidgetContainer.h"

UCommonActivatableWidgetStack* UEGRootLayoutWidget::Stack(FGameplayTag Layer) const
{
	if (Layer == EGTags::UILayerGame)
	{
		return Game;
	}
	if (Layer == EGTags::UILayerGameMenu)
	{
		return GameMenu;
	}
	if (Layer == EGTags::UILayerModal)
	{
		return Modal;
	}
	if (Layer == EGTags::UILayerOverlay)
	{
		return Overlay;
	}
	return nullptr;
}

UEGScreen* UEGRootLayoutWidget::Active(FGameplayTag Layer) const
{
	const auto* Container = Stack(Layer);
	return Container ? Cast<UEGScreen>(Container->GetActiveWidget()) : nullptr;
}

UEGScreen* UEGRootLayoutWidget::Push(FName Id, TSubclassOf<UEGScreen> Screen)
{
	if (!Screen || Screen->HasAnyClassFlags(CLASS_Abstract))
	{
		return nullptr;
	}
	const auto Layer = Screen->GetDefaultObject<UEGScreen>()->Layer();
	auto* Container = Stack(Layer);
	if (!Container)
	{
		return nullptr;
	}
	if (auto* Front = Active(Layer); Front && Front->Id() == Id)
	{
		return Front;
	}
	return Container->AddWidget<UEGScreen>(Screen.Get(), [Id](UEGScreen& Item) { Item.SetId(Id); });
}

void UEGRootLayoutWidget::Clear(FGameplayTag Layer)
{
	if (auto* Container = Stack(Layer); Container && Container->GetNumWidgets())
	{
		Container->ClearWidgets();
	}
}

void UEGRootLayoutWidget::ResetLayout()
{
	Clear(EGTags::UILayerOverlay);
	Clear(EGTags::UILayerModal);
	Clear(EGTags::UILayerGameMenu);
	Clear(EGTags::UILayerGame);
}

FReply UEGRootLayoutWidget::NativeOnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	const auto Point = Event.GetScreenSpacePosition();
	auto* UI = GetWorld()->GetSubsystem<UEGViewModelSubsystem>();
	if (auto* Dialog = Active(EGTags::UILayerModal))
	{
		const FName Name = Dialog->Id();
		if (UI && Event.GetEffectingButton() == EKeys::LeftMouseButton && Dialog->CanDismiss() &&
			(Name == TEXT("PauseMenu") || Name == TEXT("SettingsModal") || Name == TEXT("LivePatchModal")))
		{
			const auto* Window = Dialog->GetWidgetFromName(TEXT("Window"));
			if (Window && !Window->GetCachedGeometry().IsUnderLocation(Point))
			{
				UI->Back();
				return FReply::Handled();
			}
		}
	}
	else if (auto* HUD = Cast<UEGBoardHUD>(Active(EGTags::UILayerGame)))
	{
		HUD->DismissOutside(Point);
		const auto* Menu = Active(EGTags::UILayerGameMenu);
		if (UI && Menu && Menu->Id() == TEXT("UnitInspector") && Event.GetEffectingButton() == EKeys::RightMouseButton)
		{
			UI->Back();
			return FReply::Handled();
		}
	}
	return Super::NativeOnPreviewMouseButtonDown(Geometry, Event);
}

FReply UEGRootLayoutWidget::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	// Consume only the painted drawer. The rest of the viewport belongs to the controller.
	if (Active(EGTags::UILayerModal))
	{
		return FReply::Handled();
	}
	if (const auto* Menu = Active(EGTags::UILayerGameMenu))
	{
		for (FName Name : {FName(TEXT("Info")), FName(TEXT("RankingPage")), FName(TEXT("Drawer"))})
		{
			if (const auto* Body = Menu->GetWidgetFromName(Name);
				Body && Body->GetCachedGeometry().IsUnderLocation(Event.GetScreenSpacePosition()))
			{
				return FReply::Handled();
			}
		}
	}
	return Super::NativeOnMouseButtonDown(Geometry, Event);
}
