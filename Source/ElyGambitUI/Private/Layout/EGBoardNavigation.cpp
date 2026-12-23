#include "Layout/EGViewModelSubsystem.h"

#include "Board/EGChessUnit.h"
#include "EGGameplayTags.h"
#include "Engine/World.h"
#include "Game/EGChessPlayerController.h"
#include "Layout/EGRootLayoutWidget.h"
#include "Misc/CoreDelegates.h"
#include "Run/EGEconomySubsystem.h"
#include "Run/EGRunDirectorSubsystem.h"
#include "Screens/EGBoardScreens.h"
#include "Screens/EGInfoScreens.h"
#include "ViewModels/EGCombatViewModels.h"
#include "ViewModels/EGStigmataViewModel.h"

void UEGViewModelSubsystem::RefreshBoard()
{
	const auto* Campaign = Director().Run();
	if (!Campaign)
	{
		return;
	}
	if (ActiveRun != Director().RunId())
	{
		ActiveRun = Director().RunId();
		Model<UEGBattleStatsViewModel>()->Reset();
	}
	PendingRefresh = EInventoryRefresh::Party;
	Model<UEGMatchViewModel>()->Read();
	RefreshInventory();
	Model<UEGResultsViewModel>()->Read();
	Model<UEGBossStatusViewModel>()->Read();
}

void UEGViewModelSubsystem::RefreshInventory()
{
	const auto Scope = PendingRefresh;
	PendingRefresh = EInventoryRefresh::None;
	if (Scope == EInventoryRefresh::Party)
	{
		Model<UEGStigmataViewModel>()->Read();
	}
	// Both sets of card widgets carry the transaction revision, even when
	// the only visible change was locking the shop or collecting gold.
	Model<UEGEconomyViewModel>()->Read();
	Model<UEGHandViewModel>()->Read();
}

void UEGViewModelSubsystem::QueueBoardRefresh()
{
	// Slate can finish a drop after this world's tick. Don't remove the drop
	// target or rebuild its lists while Slate is still dispatching the event.
	if (!BoardRefresh.IsValid() && Root && !bClosing && !bTravelling)
	{
		BoardRefresh = FCoreDelegates::OnEndFrame.AddUObject(this, &ThisClass::FlushBoardInput);
	}
}

void UEGViewModelSubsystem::CancelBoardRefresh()
{
	if (BoardRefresh.IsValid())
	{
		FCoreDelegates::OnEndFrame.Remove(BoardRefresh);
		BoardRefresh.Reset();
	}
}

void UEGViewModelSubsystem::FlushBoardInput()
{
	CancelBoardRefresh();
	const auto* World = GetWorld();
	if (bClosing || bTravelling || !Root || !World || World->bIsTearingDown)
	{
		return;
	}
	if (PendingRefresh != EInventoryRefresh::None && !World->IsPaused() && Scene() &&
		Scene()->State() == EEGSceneState::Board)
	{
		const auto Phase = Director().Phase();
		if (Phase == EEGRunPhase::Preparation || Phase == EEGRunPhase::Combat)
		{
			RefreshInventory();
		}
	}
	// A rejected drop has no trade notification. Do not dismiss a new drag
	// that started before the previous release could be processed.
	if (Root && Player() && !Player()->IsDragging())
	{
		if (auto* Drag = Cast<UEGDragFeedback>(Root->Active(EGTags::UILayerOverlay)))
		{
			Drag->DeactivateWidget();
		}
	}
}

void UEGViewModelSubsystem::RecordTrade(int64 Revision, EEGOrder Order)
{
	if (bClosing)
	{
		return;
	}
	const bool bTradeOnly = Order == EEGOrder::Collect || Order == EEGOrder::LockShop ||
							Order == EEGOrder::Refresh || Order == EEGOrder::Reorder;
	if (PendingRefresh != EInventoryRefresh::Party)
	{
		PendingRefresh = bTradeOnly ? EInventoryRefresh::Trade : EInventoryRefresh::Party;
	}
	QueueBoardRefresh();
	FName Sound;
	switch (Order)
	{
		case EEGOrder::Collect:
		case EEGOrder::Sell:
			Sound = TEXT("Sell");
			break;
		case EEGOrder::Refresh:
			Sound = TEXT("Refresh");
			break;
		case EEGOrder::LockShop:
			Sound = Economy().Wallet().bShopLocked ? TEXT("Lock") : TEXT("Unlock");
			break;
		case EEGOrder::Merge:
			Sound = TEXT("Merge");
			break;
		default:
			Sound = TEXT("Place");
			break;
	}
	PlayUI(Sound);
}

void UEGViewModelSubsystem::ToggleDrawer(FName Name)
{
	if (!Root || !Player() || bClosing || bTravelling || Player()->IsDragging() || Root->Active(EGTags::UILayerModal) ||
		!Scene() || Scene()->State() != EEGSceneState::Board || !Root->Active(EGTags::UILayerGame))
	{
		return;
	}
	auto* Menu = Root->Active(EGTags::UILayerGameMenu);
	if (Menu && Menu->Id() == Name)
	{
		Back();
		return;
	}
	if (Menu && !Menu->AllowsBoardInput())
	{
		return;
	}
	if (Menu)
	{
		Root->Clear(EGTags::UILayerGameMenu);
	}
	Show(Name);
}

void UEGViewModelSubsystem::ToggleShop()
{
	if (Director().CanTradeShop())
	{
		ToggleDrawer(TEXT("ShopDrawer"));
	}
}

void UEGViewModelSubsystem::ToggleStats()
{
	ToggleDrawer(TEXT("BattleStatsDrawer"));
}

void UEGViewModelSubsystem::InspectCard(const FEGOrder& Card)
{
	if (!Root || !Player() || Player()->IsDragging() || Root->Active(EGTags::UILayerModal) || !Director().CanTradeShop() ||
		!Root->Active(EGTags::UILayerGame))
	{
		return;
	}
	if (Model<UEGUnitInspectionViewModel>()->Inspect(Card))
	{
		if (auto* Panel = Cast<UEGUnitInspector>(Show(TEXT("UnitInspector"))))
		{
			Panel->ResetScroll();
		}
	}
}

void UEGViewModelSubsystem::InspectUnit(AEGChessUnit* Unit)
{
	if (!Root || !Player() || Player()->IsDragging() || bClosing || bTravelling || Root->Active(EGTags::UILayerModal) ||
		!Root->Active(EGTags::UILayerGame))
	{
		return;
	}
	if (!Unit)
	{
		if (auto* Drawer = Root->Active(EGTags::UILayerGameMenu); Drawer && Drawer->AllowsBoardInput())
		{
			Back();
		}
		return;
	}
	if (Model<UEGUnitInspectionViewModel>()->Inspect(Unit))
	{
		if (auto* Panel = Cast<UEGUnitInspector>(Show(TEXT("UnitInspector"))))
		{
			Panel->ResetScroll();
		}
	}
}

EEGDropZone UEGViewModelSubsystem::ResolveDrop(FVector2D Pixel, FEGOrder& Order)
{
	const auto* HUD = Root ? Cast<UEGBoardHUD>(Root->Active(EGTags::UILayerGame)) : nullptr;
	if (!HUD)
	{
		return EEGDropZone::Cancel;
	}
	if (auto* Shop = Cast<UEGShopDrawer>(Root->Active(EGTags::UILayerGameMenu));
		Shop && Shop->ContainsOfferPanel(Pixel))
	{
		return EEGDropZone::Cancel;
	}
	return HUD->ResolveDrop(Pixel, Order) ? EEGDropZone::Order : EEGDropZone::Board;
}

void UEGViewModelSubsystem::TrackDrag(const FEGDragPreview* Preview)
{
	if (bClosing || !Root || (Preview && (!Player() || !Player()->IsDragging())))
	{
		return;
	}
	const FEGOrder* Intent = Preview ? &Preview->Intent : nullptr;
	const FVector2D Pixel = Preview ? Preview->Pixel : FVector2D::ZeroVector;
	auto* Hand = Model<UEGHandViewModel>();
	const bool bStart = Intent && !Hand->bDragging;
	DragPoint = Pixel;
	Hand->DragChanged(Intent);
	auto* HUD = Cast<UEGBoardHUD>(Root->Active(EGTags::UILayerGame));
	if (HUD)
	{
		HUD->UpdateSale(Pixel, Intent != nullptr);
		if (bStart)
		{
			HUD->HoverCard(nullptr, nullptr);
			HUD->HoverUnit(nullptr, Pixel);
		}
	}
	if (auto* Shop = Cast<UEGShopDrawer>(Root->Active(EGTags::UILayerGameMenu)))
	{
		Shop->TrackPurchase(Intent && Intent->Action == EEGOrder::BuyAndDeploy);
	}
	if (bStart)
	{
		if (auto* Info = Cast<UEGUnitInspector>(Root->Active(EGTags::UILayerGameMenu)))
		{
			Info->DeactivateWidget();
		}
		Model<UEGMatchViewModel>()->DismissNotice();
		Root->Clear(EGTags::UILayerOverlay);
		Show(TEXT("DragFeedback"));
		PlayUI(TEXT("Drag"));
	}
	if (!Preview)
	{
		QueueBoardRefresh();
		return;
	}
	if (auto* Feedback = Cast<UEGDragFeedback>(Root->Active(EGTags::UILayerOverlay)))
	{
		Feedback->ShowMerge(Preview->MergeUnit.Get(), Preview->Gain);
		Feedback->SetTokenVisible(Intent->Cell.X < 0 || (Preview->IsMerge() && !Preview->OverTarget()));
		Feedback->Track(Pixel);
	}
}

void UEGViewModelSubsystem::BoardTick(float DeltaTime)
{
	const auto Phase = Director().Phase();
	if (Phase != EEGRunPhase::Combat && Phase != EEGRunPhase::Preparation)
	{
		return;
	}
	if (BoardRefresh.IsValid() || PendingRefresh != EInventoryRefresh::None)
	{
		FlushBoardInput();
	}
	auto* Match = Model<UEGMatchViewModel>();
	Match->Tick();
	Model<UEGCombatFeedbackViewModel>()->Update();
	auto* Front = Root->Active(EGTags::UILayerOverlay);
	if (auto* Drag = Cast<UEGDragFeedback>(Front))
	{
		if (Player() && Player()->IsDragging())
		{
			Drag->Track(DragPoint);
		}
	}
	else if (Match->MessageVisible != ESlateVisibility::Collapsed)
	{
		if (!Front)
		{
			if (auto* Banner = Show(TEXT("EncounterNotice")))
			{
				Banner->SetRenderOpacity(1.f);
			}
		}
	}
	else if (Front && Front->Id() == TEXT("EncounterNotice"))
	{
		Front->DeactivateWidget();
	}
	RefreshIn -= DeltaTime;
	if (RefreshIn > 0.)
	{
		return;
	}
	RefreshIn = .1;
	const auto* Page = Root->Active(EGTags::UILayerGameMenu);
	if (auto* HUD = Cast<UEGBoardHUD>(Root->Active(EGTags::UILayerGame)))
	{
		float X = 0.f, Y = 0.f;
		auto* PC = Player();
		const bool bPick = PC && !Page && !HUD->PressureOpen() && !PC->IsDragging() && !Root->Active(EGTags::UILayerModal) &&
						   Match->MapVisible == ESlateVisibility::Collapsed && PC->GetMousePosition(X, Y);
		const FVector2D Pixel(X, Y);
		HUD->HoverUnit(bPick ? PC->Pick(Pixel) : nullptr, Pixel);
	}
	if (Page && Page->Id() == TEXT("UnitInspector") && !Model<UEGUnitInspectionViewModel>()->Refresh())
	{
		Back();
	}
	if (Page && Page->Id() == TEXT("BattleStatsDrawer"))
	{
		Model<UEGBattleStatsViewModel>()->Read();
	}
	if (Phase == EEGRunPhase::Combat && Director().Run() &&
		Director().Run()->Stage(Director().Stage())->Encounter == EEGEncounterType::Boss)
	{
		Model<UEGBossStatusViewModel>()->Read();
	}
}
