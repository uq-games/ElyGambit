#include "Layout/EGRootLayoutWidget.h"

#include "EGGameplayTags.h"
#include "Layout/EGScreen.h"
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
