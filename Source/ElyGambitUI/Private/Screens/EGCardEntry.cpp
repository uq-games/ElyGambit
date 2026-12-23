#include "Screens/EGBoardScreens.h"
#include "EGGameConfigDataAsset.h"

#include "Blueprint/SlateBlueprintLibrary.h"
#include "CommonTextBlock.h"
#include "EGGameplayTags.h"
#include "Layout/EGRootLayoutWidget.h"
#include "Components/CanvasPanel.h"
#include "Components/Image.h"
#include "Engine/Texture2D.h"
#include "Game/EGChessPlayerController.h"
#include "Layout/EGViewModelSubsystem.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Run/EGEconomySubsystem.h"
#include "Run/EGRunDirectorSubsystem.h"
#include "ViewModels/EGViewText.h"

namespace
{
	UEGBoardHUD* BoardHUD(const UWidget& Widget)
	{
		auto* World = Widget.GetWorld();
		auto* UI = World && !World->bIsTearingDown ? World->GetSubsystem<UEGViewModelSubsystem>() : nullptr;
		auto* Root = UI && !UI->IsClosing() ? UI->Layout() : nullptr;
		return Root ? Cast<UEGBoardHUD>(Root->Active(EGTags::UILayerGame)) : nullptr;
	}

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
	const bool bNewStock = DealBack && !Item.bEmpty && Item.StockGeneration != Card.StockGeneration;
	if (bNewStock || Card.Order.Unit != Item.Order.Unit || Card.Artwork != Item.Artwork ||
		Card.bPolluted != Item.bPolluted)
	{
		Arrival = 0.f;
		BlockedTime = 0.f;
	}
	if (DealBack)
	{
		if (bNewStock)
		{
			DealTime = .17f + .018f * FMath::Max(0, Item.Order.Slot);
			const FLinearColor Print = Item.bEnhanced || Item.bMerge ? FLinearColor(1.f, .86f, .60f)
				: FLinearColor(.85f, .93f, 1.f);
			DealBack->SetColorAndOpacity(Print);
		}
		if (Item.bEmpty) DealTime = 0.f;
		DealBack->SetVisibility(DealTime > 0.f ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	}
	Card = Item;
	if (auto* HUD = BoardHUD(*this); HUD && IsHovered())
	{
		HUD->HoverCard(this, Item.bEmpty ? nullptr : &Card);
	}
	// Keep a pointer-down's revision across a refresh. A newly bound item cannot consume the release.
	Face->SetVisibility(EGView::Label(!Item.bEmpty));
	Sold->SetVisibility(EGView::Label(Item.bEmpty));
	CardName->SetText(Item.Name);
	CardLevel->SetText(Item.Level);
	CardBadge->SetText(Item.Label);
	Role->SetText(Item.Role);
	if (OfferSummary)
	{
		OfferSummary->SetText(FText::Format(NSLOCTEXT("ElyGambit", "OfferHint", "{0}   {1}\n{2}"), Item.Role,
											Item.Specialty, Item.Summary));
	}
	Price->SetText(Item.Price);
	// The stock uses full-bleed 5:7 artwork. For a contaminated offer the same
	// rectangle is the foil back; the separate, uncropped sprite sits above it.
	Artwork->SetBrushFromTexture(Item.bPolluted
		? Cast<UTexture2D>(EGGameData::Resolve(TEXT("card_back_02")).ResolveObject()) : Item.Artwork.Get());
	Artwork->SetColorAndOpacity(Item.bPolluted ? FLinearColor(.082f, .33f, .30f, 1.f) : FLinearColor::White);
	if (Taint && Cost && TaintFigure)
	{
		Taint->SetVisibility(Item.bPolluted ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
		Cost->SetVisibility(Item.bPolluted ? ESlateVisibility::Hidden : ESlateVisibility::HitTestInvisible);
		TaintFigure->SetBrushFromTexture(Item.bPolluted ? Item.Artwork.Get() : nullptr);
		TaintFigure->SetRenderTranslation(FVector2D::ZeroVector);
		TaintFigure->SetRenderTransformAngle(0.f);
	}
	Badge->SetVisibility(EGView::Label(!Item.Label.IsEmpty()));
	UpgradeGlow->SetVisibility(EGView::Label(Item.bMerge || Item.bEnhanced));
	Shortfall->SetVisibility(EGView::Label(Item.bUnaffordable));
	CurrentHighlight->SetVisibility(EGView::Label(!Item.bEmpty && IsHovered()));
}

void UEGCardEntry::NativeDestruct()
{
	if (auto* HUD = BoardHUD(*this))
	{
		HUD->HoverCard(this, nullptr);
	}
	Arrival = Lift = BlockedTime = DealTime = 0.f;
	Pressed.Reset();
	Super::NativeDestruct();
}

void UEGCardEntry::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);
	// Only ShopCard binds DealBack. Face and back meet edge-on while the parent
	// retains its normal hit rectangle. The existing hand preview is independent.
	if (DealBack && DealTime > 0.f)
	{
		// A player targeting an offer can read and act on it immediately.
		if (IsHovered()) Arrival = 1.f;
		DealTime = IsHovered() ? 0.f : FMath::Max(0.f, DealTime - DeltaTime);
		const float Progress = FMath::SmoothStep(0.f, .105f, DealTime);
		DealBack->SetRenderScale({FMath::Max(.009f, Progress), 1.f - .045f * (1.f - Progress)});
		DealBack->SetRenderTranslation({0., -5. * (1.f - Progress)});
		if (DealTime <= 0.f) DealBack->SetVisibility(ESlateVisibility::Hidden);
	}
	Arrival = DealTime > 0.f ? 0.f : FMath::Min(1.f, Arrival + DeltaTime * (DealBack ? 7.f : 5.f));
	Lift = FMath::FInterpTo(Lift, IsHovered() && !Card.bEmpty ? 1.f : 0.f, DeltaTime, 18.f);
	if (Card.bPolluted && TaintRim)
	{
		// Feedback stays on the locked offer. A global purchase toast would cover the face.
		BlockedTime = FMath::Max(0.f, BlockedTime - DeltaTime);
		const float Age = .58f - BlockedTime;
		const float Pulse = FMath::SmoothStep(0.f, .06f, Age) * (1.f - FMath::SmoothStep(.07f, .58f, Age));
		if (TaintFigure)
		{
			const float Bounce = FMath::Sin(PI * Arrival) * (1.f - Arrival);
			TaintFigure->SetRenderTranslation({0., -Bounce * 16. - Pulse * 4.});
			TaintFigure->SetRenderTransformAngle(Bounce * 4.f - Pulse * 2.f);
		}
		if (TaintPadlock && TaintReason)
		{
			const float Rattle = BlockedTime > 0.f ? FMath::Sin(Age * 55.f) * FMath::Exp(-Age * 8.f) : 0.f;
			TaintPadlock->SetRenderTranslation({Rattle * 4., 0.});
			TaintPadlock->SetRenderTransformAngle(12.f * Rattle);
			TaintPadlock->SetRenderScale(FVector2D(1. + .13 * Pulse));
			TaintReason->SetColorAndOpacity(FSlateColor(FMath::Lerp(
				FLinearColor(.22f, 1.f, .68f), FLinearColor(1.f, .85f, .47f), Pulse)));
		}
		if (auto* Foil = TaintRim->GetDynamicMaterial())
		{
			Foil->SetVectorParameterValue(TEXT("State"), FLinearColor(Lift, Arrival, Pulse));
		}
	}
	if (OfferTip)
	{
		const auto* PC = GetOwningPlayer<AEGChessPlayerController>();
		const bool bShow = IsHovered() && !Card.bEmpty && PC && !PC->IsDragging();
		OfferTip->SetVisibility(bShow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		OfferTip->SetRenderOpacity(Lift);
	}
	const bool bFullPreview = Card.Order.Action == EEGOrder::Deploy && IsHovered();
	const float Width = FMath::SmoothStep(0.f, .82f, Arrival);
	if (DealBack)
	{
		Face->SetRenderScale({FMath::Max(.009f, Width), .955f + .045f * Width});
	}
	Face->SetRenderOpacity((DealBack ? FMath::Min(1.f, Arrival * 6.f) : Arrival) *
						   (bFullPreview ? 1.f - Lift : 1.f));
	CurrentHighlight->SetRenderOpacity(bFullPreview ? 0.f : 1.f);
	Face->SetRenderTranslation({0., (DealBack ? -5. : 32.) * FMath::Square(1. - Arrival) - Lift * 8.});
	CurrentHighlight->SetRenderTranslation(Face->GetRenderTransform().Translation);
}

void UEGCardEntry::NativeOnMouseEnter(const FGeometry& Geometry, const FPointerEvent& Event)
{
	Super::NativeOnMouseEnter(Geometry, Event);
	if (Card.bEmpty)
	{
		return;
	}
	if (auto* HUD = BoardHUD(*this))
	{
		HUD->HoverCard(this, &Card);
	}
	CurrentHighlight->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (auto* UI = GetWorld()->GetSubsystem<UEGViewModelSubsystem>())
	{
		UI->PlayUI(TEXT("Hover"));
	}
}

void UEGCardEntry::NativeOnMouseLeave(const FPointerEvent& Event)
{
	if (auto* HUD = BoardHUD(*this))
	{
		HUD->HoverCard(this, nullptr);
	}
	CurrentHighlight->SetVisibility(ESlateVisibility::Collapsed);
	Super::NativeOnMouseLeave(Event);
}

FReply UEGCardEntry::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (Card.bPolluted)
	{
		Pressed.Reset();
		if (auto* UI = GetWorld()->GetSubsystem<UEGViewModelSubsystem>(); UI && !UI->IsClosing())
		{
			BlockedTime = .58f;
			UI->PlayUI(TEXT("Cancel"));
		}
		return FReply::Handled();
	}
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
	if (auto* PC = GetOwningPlayer<AEGChessPlayerController>();
		!PC || !PC->GetWorld()->GetSubsystem<UEGRunDirectorSubsystem>()->CanTradeShop())
	{
		return FReply::Handled();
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
	if (!Card.bPolluted && Selection && Event.GetEffectingButton() == EKeys::LeftMouseButton &&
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
	if (Card.bPolluted || !Pressed || !Event.IsMouseButtonDown(EKeys::LeftMouseButton))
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
