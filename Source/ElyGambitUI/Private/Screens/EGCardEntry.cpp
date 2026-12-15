#include "Screens/EGBoardScreens.h"

#include "Blueprint/SlateBlueprintLibrary.h"
#include "CommonTextBlock.h"
#include "Components/CanvasPanel.h"
#include "Components/Image.h"
#include "Engine/Texture2D.h"
#include "Game/EGChessPlayerController.h"
#include "Layout/EGViewModelSubsystem.h"
#include "Run/EGEconomySubsystem.h"
#include "Run/EGRunDirectorSubsystem.h"
#include "ViewModels/EGViewText.h"

namespace
{
	FVector2D DragPixel(const AEGChessPlayerController& PC, const FPointerEvent& Event)
	{
		FVector2D Pixel, Local;
		USlateBlueprintLibrary::AbsoluteToViewport(&PC, Event.GetScreenSpacePosition(), Pixel, Local);
		return Pixel;
	}
} // namespace

void UEGCardDragOperation::Dragged_Implementation(const FPointerEvent& Event)
{
	if (auto* PC = Controller.Get(); PC && PC->IsDragging())
	{
		PC->PreviewDrag(DragPixel(*PC, Event));
	}
	Super::Dragged_Implementation(Event);
}

void UEGCardDragOperation::DragCancelled_Implementation(const FPointerEvent& Event)
{
	if (auto* PC = Controller.Get())
	{
		PC->CancelDrag();
	}
	Controller.Reset();
	Super::DragCancelled_Implementation(Event);
}

void UEGCardEntry::Present(const FEGCardSlot& Item)
{
	Card = Item;
	// Keep a pointer-down's revision across a refresh. A newly bound item cannot consume the release.
	Face->SetVisibility(EGView::Label(!Item.bEmpty));
	Sold->SetVisibility(EGView::Label(Item.bEmpty));
	CardName->SetText(Item.Name);
	CardBadge->SetText(Item.Label);
	Role->SetText(Item.Role);
	Price->SetText(Item.Price);
	Artwork->SetBrushFromTexture(Item.Artwork);
	Badge->SetVisibility(EGView::Label(!Item.Label.IsEmpty()));
	UpgradeGlow->SetVisibility(EGView::Label(Item.bMerge || Item.bEnhanced));
	Shortfall->SetVisibility(EGView::Label(Item.bUnaffordable));
	CurrentHighlight->SetVisibility(EGView::Label(!Item.bEmpty && IsHovered()));
}

void UEGCardEntry::NativeOnMouseEnter(const FGeometry& Geometry, const FPointerEvent& Event)
{
	Super::NativeOnMouseEnter(Geometry, Event);
	if (Card.bEmpty)
	{
		return;
	}
	CurrentHighlight->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (auto* UI = GetWorld()->GetSubsystem<UEGViewModelSubsystem>())
	{
		UI->PlayUI(TEXT("Hover"));
	}
}

void UEGCardEntry::NativeOnMouseLeave(const FPointerEvent& Event)
{
	CurrentHighlight->SetVisibility(ESlateVisibility::Collapsed);
	Super::NativeOnMouseLeave(Event);
}

FReply UEGCardEntry::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (Card.bEmpty)
	{
		return FReply::Handled();
	}
	if (Event.GetEffectingButton() == EKeys::RightMouseButton)
	{
		if (auto* UI = GetWorld()->GetSubsystem<UEGViewModelSubsystem>())
		{
			UI->InspectCard(Card.Order);
		}
		return FReply::Handled();
	}
	if (Event.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return Super::NativeOnMouseButtonDown(Geometry, Event);
	}
	Pressed = Card.Order;
	return FReply::Handled().CaptureMouse(TakeWidget()).DetectDrag(TakeWidget(), EKeys::LeftMouseButton);
}

FReply UEGCardEntry::NativeOnMouseButtonDoubleClick(const FGeometry& Geometry, const FPointerEvent& Event)
{
	return NativeOnMouseButtonDown(Geometry, Event);
}

void UEGCardEntry::NativeOnMouseCaptureLost(const FCaptureLostEvent& Event)
{
	Pressed.Reset();
	Super::NativeOnMouseCaptureLost(Event);
}

FReply UEGCardEntry::NativeOnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event)
{
	const auto Selection = Pressed;
	Pressed.Reset();
	if (Selection && Event.GetEffectingButton() == EKeys::LeftMouseButton &&
		Geometry.IsUnderLocation(Event.GetScreenSpacePosition()))
	{
		if (auto* UI = GetWorld()->GetSubsystem<UEGViewModelSubsystem>(); UI && !UI->IsClosing())
		{
			if (Selection->Action == EEGOrder::BuyAndDeploy)
			{
				UI->Model<UEGEconomyViewModel>()->Buy(*Selection);
			}
			else
			{
				UI->InspectCard(*Selection);
			}
		}
	}
	return FReply::Handled().ReleaseMouseCapture();
}

void UEGCardEntry::NativeOnDragDetected(const FGeometry& Geometry, const FPointerEvent& Event, UDragDropOperation*& Out)
{
	if (!Pressed || !Event.IsMouseButtonDown(EKeys::LeftMouseButton))
	{
		return;
	}
	const auto RequestAtPress = *Pressed;
	Pressed.Reset();
	auto* PC = GetOwningPlayer<AEGChessPlayerController>();
	if (!PC || !PC->BeginDrag(RequestAtPress, DragPixel(*PC, Event)))
	{
		return;
	}
	auto* Drag = NewObject<UEGCardDragOperation>(this);
	Drag->Controller = PC;
	Out = Drag;
}
