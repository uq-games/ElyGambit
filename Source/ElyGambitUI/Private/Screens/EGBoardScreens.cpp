#include "Screens/EGBoardScreens.h"

#include "Blueprint/SlateBlueprintLibrary.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Board/EGChessUnit.h"
#include "CommonTextBlock.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/RichTextBlock.h"
#include "ViewModels/EGViewText.h"
#include "Components/Slider.h"
#include "Engine/Texture2D.h"
#include "ViewModels/EGMenuViewModels.h"
#include "ViewModels/EGCombatViewModels.h"
#include "Components/DynamicEntryBox.h"
#include "Screens/EGEntryList.h"
#include "Screens/EGRewardScreens.h"
#include "EGGameplayTags.h"
#include "EGViewportProjection.h"
#include "Game/EGChessPlayerController.h"
#include "Layout/EGRootLayoutWidget.h"
#include "Layout/EGViewModelSubsystem.h"

namespace
{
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
	ConfigurePressure();
	QuickVolume->OnClicked().AddUObject(this, &ThisClass::ToggleVolume);
	VolumeSlider->OnValueChanged.AddDynamic(this, &ThisClass::VolumeChanged);
	QuickMusic->OnValueChanged.AddDynamic(this, &ThisClass::MusicChanged);
	QuickEffects->OnValueChanged.AddDynamic(this, &ThisClass::EffectsChanged);
	for (USlider* Slider : {VolumeSlider.Get(), QuickMusic.Get(), QuickEffects.Get()})
	{
		Slider->OnMouseCaptureEnd.AddDynamic(this, &ThisClass::SaveVolume);
		Slider->OnControllerCaptureEnd.AddDynamic(this, &ThisClass::SaveVolume);
	}
	OpenShop->OnClicked().AddUObject(&UI, &UEGViewModelSubsystem::ToggleShop);
	OpenStats->OnClicked().AddUObject(&UI, &UEGViewModelSubsystem::ToggleStats);
	PauseGame->OnClicked().AddUObject(&UI, &UEGViewModelSubsystem::Pause);
	BeginCombat->OnClicked().AddUObject(UI.Model<UEGMatchViewModel>(), &UEGMatchViewModel::Start);
	StageMap->OnClicked().AddUObject(UI.Model<UEGMatchViewModel>(), &UEGMatchViewModel::ToggleStages);
}

void UEGBoardHUD::DismissOutside(FVector2D Point)
{
	if (bPressureOpen && !Contains(*PressureSheet, Point) && !Contains(*PressureButton, Point))
	{
		ClosePressure();
	}
	if (!Contains(*VolumePanel, Point) && !Contains(*QuickVolume, Point))
	{
		VolumePanel->SetVisibility(ESlateVisibility::Collapsed);
	}
	auto* Match = Session().Model<UEGMatchViewModel>();
	const auto* Panel = GetWidgetFromName(TEXT("StageWindow"));
	if (Match->MapVisible != ESlateVisibility::Collapsed && Panel && !Contains(*Panel, Point) &&
		!Contains(*StageMap, Point) && !Contains(*Phase, Point))
	{
		Match->ToggleStages();
	}
}

void UEGBoardHUD::ToggleVolume()
{
	const bool bOpen = !VolumePanel->IsVisible();
	if (bOpen)
	{
		Session().Model<UEGSettingsViewModel>()->Read();
	}
	VolumePanel->SetVisibility(bOpen ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
}

void UEGBoardHUD::VolumeChanged(float Value)
{
	Session().Model<UEGSettingsViewModel>()->Adjust(EEGAudioBus::Master, Value);
}

void UEGBoardHUD::MusicChanged(float Value)
{
	Session().Model<UEGSettingsViewModel>()->Adjust(EEGAudioBus::Music, Value);
}

void UEGBoardHUD::EffectsChanged(float Value)
{
	Session().Model<UEGSettingsViewModel>()->Adjust(EEGAudioBus::Effects, Value);
}

void UEGBoardHUD::SaveVolume()
{
	Session().Model<UEGSettingsViewModel>()->Save();
}

void UEGBoardHUD::NativeOnDeactivated()
{
	ClosePressure();
	EnterSettlement(false);
	NumberOffsets.Reset();
	MeterBounds.Reset();
	VolumePanel->SetVisibility(ESlateVisibility::Collapsed);
	HoverCard(nullptr, nullptr);
	HoverUnit(nullptr, FVector2D::ZeroVector);
	PreviewAlpha = 0.f;
	CardPreview->SetVisibility(ESlateVisibility::Collapsed);
	Super::NativeOnDeactivated();
}

void UEGBoardHUD::HoverCard(const UEGCardEntry* Source, const FEGCardSlot* Card)
{
	if (!Card)
	{
		if (!Source || HoveredCard.Get() == Source)
		{
			HoveredCard.Reset();
		}
		return;
	}
	if (!Source || Card->bEmpty || Card->Order.Action != EEGOrder::Deploy ||
		Session().Model<UEGHandViewModel>()->bDragging)
	{
		return;
	}
	HoveredCard = Source;
	FullArtwork->SetBrushFromTexture(Card->Artwork);
	FullName->SetText(Card->Name);
	PreviewName->SetText(Card->Name);
	PreviewLevel->SetText(Card->Level);
	PreviewRole->SetText(Card->Role);
	PreviewSpecialty->SetText(Card->Specialty);
	PreviewSecondChip->SetVisibility(EGView::Label(!Card->Specialty.IsEmpty()));
	PreviewSummary->SetText(EGView::Highlight(Card->Summary));
	CardPreview->SetVisibility(ESlateVisibility::HitTestInvisible);
	UnitTip->SetVisibility(ESlateVisibility::Collapsed);
}

void UEGBoardHUD::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);
	AnimatePressure(DeltaTime);
	if (!CardPreview->IsVisible())
	{
		return;
	}
	const auto* Source = HoveredCard.Get();
	const bool bShow = Source && Source->IsHovered() && IsActivated();
	PreviewAlpha = FMath::FInterpConstantTo(PreviewAlpha, bShow ? 1.f : 0.f, DeltaTime, 8.f);
	if (!bShow && PreviewAlpha <= 0.f)
	{
		CardPreview->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	if (bShow)
	{
		const auto& Bounds = Source->GetCachedGeometry();
		const auto Top = Geometry.AbsoluteToLocal(Bounds.LocalToAbsolute(Bounds.GetLocalSize() * FVector2D(.5, 0)));
		const auto Size = CastChecked<UCanvasPanelSlot>(CardPreview->Slot)->GetSize();
		const auto Bottom = Geometry.AbsoluteToLocal(Bounds.LocalToAbsolute(Bounds.GetLocalSize()));
		const double Left = FMath::Clamp(Top.X - 145., 0., FMath::Max(0., Geometry.GetLocalSize().X - Size.X));
		CardPreview->SetRenderTranslation({Left, FMath::Max(0., Bottom.Y - Size.Y - 8.)});
	}
	CardPreview->SetRenderOpacity(PreviewAlpha);
	CardPreview->SetRenderScale(FVector2D(.92 + .08 * PreviewAlpha));
}

void UEGBoardHUD::HoverUnit(AEGChessUnit* Unit, FVector2D Pixel)
{
	FVector2D Point;
	auto* VM = Session().Model<UEGUnitInspectionViewModel>();
	if (!Unit || HoveredCard.IsValid() || !EGViewportProjection::FromPixels(GetOwningPlayer(), Pixel, Point) ||
		(!(HoveredUnit.Get() == Unit && VM->Refresh()) && !VM->Inspect(Unit)))
	{
		HoveredUnit.Reset();
		UnitTip->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	HoveredUnit = Unit;
	const auto Mouse = GetCachedGeometry().AbsoluteToLocal(Point);
	const auto Surface = GetCachedGeometry().GetLocalSize();
	const auto Size = CastChecked<UCanvasPanelSlot>(UnitTip->Slot)->GetSize();
	const double X = Mouse.X + Size.X + 24. < Surface.X ? Mouse.X + 22. : Mouse.X - Size.X - 22.;
	UnitTip->SetRenderTranslation({X, FMath::Clamp(Mouse.Y - Size.Y / 2., 0., FMath::Max(0., Surface.Y - Size.Y))});
	UnitTip->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UEGBoardHUD::UpdateSale(FVector2D Pixel, bool bActive)
{
	FVector2D Point = FVector2D::ZeroVector;
	const bool bShow = bActive && EGViewportProjection::FromPixels(GetOwningPlayer(), Pixel, Point);
	const bool bLeft = bShow && Contains(*SellLeft, Point);
	const bool bRight = bShow && Contains(*SellRight, Point);
	SellLeft->SetRenderOpacity(bLeft ? 1.f : .78f);
	SellRight->SetRenderOpacity(bRight ? 1.f : .78f);
	if (!bInSale && (bLeft || bRight))
	{
		Session().PlayUI(TEXT("SellZone"));
	}
	bInSale = bLeft || bRight;
}

void UEGBoardHUD::SetCards(const TArray<FEGCardSlot>& Items)
{
	EGEntryList::Present<UEGCardEntry>(HandCards.Get(), Items);
}

void UEGBoardHUD::SetSignets(const TArray<FEGSignetChoice>& Items)
{
	EGEntryList::Present<UEGSignetShortcut>(SignetIcons.Get(), Items);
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
	double Nearest = DBL_MAX;
	for (auto* Widget : HandCards->GetAllEntries())
	{
		if (auto* Card = Cast<UEGCardEntry>(Widget))
		{
			const double Distance = FMath::Abs(EGViewportProjection::WidgetScreenPosition(Card, {.5, .5}).X - Point.X);
			if (Distance < Nearest)
			{
				Nearest = Distance;
				Target = Card->Request().Unit;
			}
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

void UEGShopDrawer::NativeOnActivated()
{
	Super::NativeOnActivated();
	bShoppingDrag = false;
	Tuck = 0.f;
	Drawer->SetRenderTransformPivot({.5, 0.});
	Reveal = 0.f;
}

void UEGShopDrawer::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);
	Reveal = FMath::FInterpConstantTo(Reveal, 1.f, DeltaTime, 6.f);
	Tuck = FMath::FInterpTo(Tuck, bShoppingDrag ? 1.f : 0.f, DeltaTime, 17.f);
	const double Scale = 1. - .40 * Tuck;
	Drawer->SetRenderScale({Scale, Scale});
	Drawer->SetRenderTranslation({-9. * Tuck, -25. * FMath::Square(1. - Reveal) - 6. * Tuck});
	Drawer->SetRenderOpacity(Reveal * (1.f - .26f * Tuck));
}

bool UEGShopDrawer::ContainsOfferPanel(FVector2D Pixel) const
{
	FVector2D Point;
	return EGViewportProjection::FromPixels(GetOwningPlayer(), Pixel, Point) && Contains(*Drawer, Point);
}

void UEGShopDrawer::TrackPurchase(bool bDragging)
{
	bShoppingDrag = bDragging;
}

void UEGShopDrawer::SetOffers(const TArray<FEGCardSlot>& Items)
{
	EGEntryList::Present<UEGCardEntry>(ShopCards.Get(), Items);
}

void UEGDragFeedback::ShowMerge(AEGChessUnit* Unit, int32 Gain)
{
	// Retain only the id. A drag may outlive its pawn or the current layout.
	MergeSubject = IsValid(Unit) ? Unit->Id() : FGuid();
	if (MergeSubject.IsValid() && DisplayedGain != Gain)
	{
		DisplayedGain = Gain;
		MergeLevel->SetText(FText::FromString(FString::Printf(TEXT("可合成 +%d 级"), Gain)));
	}
}

void UEGDragFeedback::PositionMergeHint()
{
	// Use the settled meter even if the pointer has stopped moving. The bar may
	// have shifted for a neighbouring gauge since the last drag event.
	FBox2D Meter(ForceInit);
	if (MergeSubject.IsValid())
	{
		const auto* Root = Session().Layout();
		if (const auto* HUD = Root ? Cast<UEGBoardHUD>(Root->Active(EGTags::UILayerGame)) : nullptr)
		{
			Meter = HUD->MeterBoundsIn(MergeSubject, *this);
		}
	}
	const auto HintVisibility = EGView::Label(Meter.bIsValid);
	MergePill->SetVisibility(HintVisibility);
	MergeLevel->SetVisibility(HintVisibility);
	if (Meter.bIsValid)
	{
		const auto* Canvas = Cast<UCanvasPanelSlot>(MergePill->Slot);
		const FVector2D Size =
			Canvas && !Canvas->GetAutoSize() ? Canvas->GetSize() : MergePill->GetCachedGeometry().GetLocalSize();
		const double MaxX = FMath::Max(0., GetCachedGeometry().GetLocalSize().X - Size.X);
		constexpr double BadgeClearance = 16.;
		const FVector2D Position(FMath::Clamp(Meter.GetCenter().X - Size.X * .5, 0., MaxX),
								 FMath::Max(0., Meter.Min.Y - Size.Y - BadgeClearance));
		MergePill->SetRenderTranslation(Position);
		MergeLevel->SetRenderTranslation(Position);
	}
}

void UEGDragFeedback::SetTokenVisible(bool bVisible)
{
	DragToken->SetVisibility(bVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
}

void UEGDragFeedback::Track(FVector2D Pixel)
{
	PositionMergeHint();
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
