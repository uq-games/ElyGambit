#include "Screens/EGBoardScreens.h"

#include "Blueprint/SlateBlueprintLibrary.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Components/CanvasPanel.h"
#include "Components/DynamicEntryBox.h"
#include "Screens/EGRewardScreens.h"
#include "EGGameplayTags.h"
#include "EGViewportProjection.h"
#include "Game/EGChessPlayerController.h"
#include "Layout/EGViewModelSubsystem.h"

namespace
{
	void PresentCards(UDynamicEntryBox& List, const TArray<FEGCardSlot>& Items)
	{
		if (List.GetAllEntries().Num() != Items.Num())
		{
			List.Reset();
			for (int32 I = 0; I < Items.Num(); ++I)
			{
				if (!ensure(List.CreateEntry<UEGCardEntry>()))
				{
					return;
				}
			}
		}
		for (int32 I = 0; I < Items.Num(); ++I)
		{
			CastChecked<UEGCardEntry>(List.GetAllEntries()[I])->Present(Items[I]);
		}
	}

	bool Contains(const UWidget& Widget, FVector2D Absolute)
	{
		return Widget.IsVisible() && Widget.GetCachedGeometry().IsUnderLocation(Absolute);
	}
} // namespace

FGameplayTag UEGBoardHUD::Layer() const
{
	return EGTags::UILayerGame;
}

void UEGBoardHUD::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	auto& UI = Session();
	OpenShop->OnClicked().AddUObject(&UI, &UEGViewModelSubsystem::ToggleShop);
	OpenStats->OnClicked().AddUObject(&UI, &UEGViewModelSubsystem::ToggleStats);
	PauseGame->OnClicked().AddUObject(&UI, &UEGViewModelSubsystem::Pause);
	BeginCombat->OnClicked().AddUObject(UI.Model<UEGMatchViewModel>(), &UEGMatchViewModel::Start);
	StageMap->OnClicked().AddUObject(UI.Model<UEGMatchViewModel>(), &UEGMatchViewModel::ToggleStages);
}

void UEGBoardHUD::SetCards(const TArray<FEGCardSlot>& Items)
{
	if (HandCards)
	{
		PresentCards(*HandCards, Items);
	}
}

void UEGBoardHUD::SetSignets(const TArray<FEGSignetChoice>& Items)
{
	if (!SignetIcons)
	{
		return;
	}
	if (SignetIcons->GetAllEntries().Num() != Items.Num())
	{
		SignetIcons->Reset();
		for (int32 I = 0; I < Items.Num(); ++I)
		{
			if (!ensure(SignetIcons->CreateEntry<UEGSignetShortcut>()))
			{
				return;
			}
		}
	}
	for (int32 I = 0; I < Items.Num(); ++I)
	{
		CastChecked<UEGSignetShortcut>(SignetIcons->GetAllEntries()[I])->Present(Items[I]);
	}
}

bool UEGBoardHUD::ResolveDrop(FVector2D Pixel, FEGOrder& Intent) const
{
	FVector2D Point;
	if (!IsActivated() || !EGViewportProjection::FromPixels(GetOwningPlayer(), Pixel, Point))
	{
		return false;
	}
	auto* Hand = Session().Model<UEGHandViewModel>();
	if (Contains(*SellLeft, Point) || Contains(*SellRight, Point))
	{
		return Hand->ToSale(Intent);
	}
	if (!Contains(*HandTray, Point))
	{
		return false;
	}
	FGuid Target;
	for (auto* Widget : HandCards->GetAllEntries())
	{
		if (auto* Card = Cast<UEGCardEntry>(Widget); Card && Contains(*Card, Point))
		{
			Target = Card->Request().Unit;
			break;
		}
	}
	return Hand->ToHand(Intent, Target);
}

void UEGShopDrawer::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	auto* VM = Session().Model<UEGEconomyViewModel>();
	Reroll->OnClicked().AddUObject(VM, &UEGEconomyViewModel::Refresh);
	HoldStock->OnClicked().AddUObject(VM, &UEGEconomyViewModel::ToggleLock);
	CloseShop->OnClicked().AddUObject(&Session(), &UEGViewModelSubsystem::Back);
}

void UEGShopDrawer::SetOffers(const TArray<FEGCardSlot>& Items)
{
	if (ShopCards)
	{
		PresentCards(*ShopCards, Items);
	}
}

void UEGDragFeedback::Track(FVector2D Pixel)
{
	FVector2D Point;
	if (!DragToken || !EGViewportProjection::FromPixels(GetOwningPlayer(), Pixel, Point))
	{
		return;
	}
	const auto& Surface = GetCachedGeometry();
	const auto Size = Surface.GetLocalSize();
	const FVector2D Extent = DragToken->GetCachedGeometry().GetLocalSize();
	FVector2D Relative = Surface.AbsoluteToLocal(Point) - Extent * FVector2D(.5, .93);
	Relative.X = FMath::Clamp(Relative.X, 0., FMath::Max(0., Size.X - Extent.X));
	Relative.Y = FMath::Clamp(Relative.Y, 0., FMath::Max(0., Size.Y - Extent.Y));
	DragToken->SetRenderTranslation(Relative);
}

bool UEGDragFeedback::NativeOnDragOver(const FGeometry& Geometry, const FDragDropEvent& Event,
									   UDragDropOperation* Operation)
{
	return Cast<UEGCardDragOperation>(Operation) != nullptr;
}

bool UEGDragFeedback::NativeOnDrop(const FGeometry& Geometry, const FDragDropEvent& Event,
								   UDragDropOperation* Operation)
{
	auto* Drag = Cast<UEGCardDragOperation>(Operation);
	auto* PC = Session().Player();
	if (!Drag || !PC || Drag->Controller.Get() != PC || !PC->IsDragging())
	{
		return false;
	}
	if (Event.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		PC->CancelDrag();
		return true;
	}
	FVector2D Pixel, Local;
	USlateBlueprintLibrary::AbsoluteToViewport(this, Event.GetScreenSpacePosition(), Pixel, Local);
	Drag->Controller.Reset();
	PC->Drop(Pixel);
	return true;
}

FReply UEGDragFeedback::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (Event.GetEffectingButton() == EKeys::RightMouseButton)
	{
		Session().Back();
		return FReply::Handled();
	}
	return Super::NativeOnMouseButtonDown(Geometry, Event);
}
