#include "Layout/EGViewModelSubsystem.h"

#include "Board/EGChessUnit.h"
#include "EGGameplayTags.h"
#include "Engine/World.h"
#include "Game/EGChessPlayerController.h"
#include "Layout/EGRootLayoutWidget.h"
#include "Run/EGEconomySubsystem.h"
#include "Run/EGRunDirectorSubsystem.h"
#include "Screens/EGBoardScreens.h"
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
	bChangedInventory = false;
	Model<UEGMatchViewModel>()->Read();
	Model<UEGStigmataViewModel>()->Read();
	Model<UEGResultsViewModel>()->Read();
	Model<UEGEconomyViewModel>()->Read();
	Model<UEGHandViewModel>()->Read();
	Model<UEGBossStatusViewModel>()->Read();
}

void UEGViewModelSubsystem::RecordTrade(int64 Revision, EEGOrder Order)
{
	if (bClosing)
	{
		return;
	}
	bChangedInventory = true;
	FName Sound;
	switch (Order)
	{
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
	if (Director().CanTrade())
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
	if (!Root || !Player() || Player()->IsDragging() || Root->Active(EGTags::UILayerModal) || !Director().CanTrade() ||
		!Root->Active(EGTags::UILayerGame))
	{
		return;
	}
	if (Model<UEGUnitInspectionViewModel>()->Inspect(Card))
	{
		Show(TEXT("UnitInspector"));
	}
}

void UEGViewModelSubsystem::InspectUnit(AEGChessUnit* Unit)
{
	if (!Unit || !Root || !Player() || Player()->IsDragging() || bClosing || bTravelling ||
		Root->Active(EGTags::UILayerModal) || !Root->Active(EGTags::UILayerGame))
	{
		return;
	}
	if (Model<UEGUnitInspectionViewModel>()->Inspect(Unit))
	{
		Show(TEXT("UnitInspector"));
	}
}

bool UEGViewModelSubsystem::ResolveDrop(FVector2D Pixel, FEGOrder& Order)
{
	const auto* HUD = Root ? Cast<UEGBoardHUD>(Root->Active(EGTags::UILayerGame)) : nullptr;
	return HUD && HUD->ResolveDrop(Pixel, Order);
}

void UEGViewModelSubsystem::TrackDrag(const FEGOrder* Intent, FVector2D Pixel)
{
	if (bClosing || !Root)
	{
		return;
	}
	auto* Hand = Model<UEGHandViewModel>();
	const bool bStart = Intent && !Hand->bDragging;
	DragPoint = Pixel;
	Hand->DragChanged(Intent);
	if (bStart)
	{
		Model<UEGMatchViewModel>()->DismissNotice();
		Root->Clear(EGTags::UILayerOverlay);
		Show(TEXT("DragFeedback"));
		PlayUI(TEXT("Drag"));
	}
	if (Intent)
	{
		if (auto* Feedback = Cast<UEGDragFeedback>(Root->Active(EGTags::UILayerOverlay)))
		{
			Feedback->Track(Pixel);
		}
	}
}

void UEGViewModelSubsystem::BoardTick(float DeltaTime)
{
	const auto Phase = Director().Phase();
	if (Phase != EEGRunPhase::Combat && Phase != EEGRunPhase::Preparation)
	{
		return;
	}
	// Don't rebuild a list while it is dispatching its own pointer release.
	if (bChangedInventory)
	{
		RefreshBoard();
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
		else
		{
			Drag->DeactivateWidget();
		}
	}
	else if (Match->MessageVisible != ESlateVisibility::Collapsed)
	{
		if (!Front)
		{
			Show(TEXT("EncounterNotice"));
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
