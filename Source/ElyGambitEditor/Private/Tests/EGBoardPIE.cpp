#if WITH_DEV_AUTOMATION_TESTS
#include "EGUIPlay.h"

#include "Combat/EGBattleSubsystem.h"
#include "Components/TextBlock.h"
#include "EGGameConfigDataAsset.h"
#include "EGGameplayTags.h"
#include "EGViewportProjection.h"
#include "Game/EGChessPlayerController.h"
#include "Layout/EGRootLayoutWidget.h"
#include "Layout/EGViewModelSubsystem.h"
#include "Misc/App.h"
#include "Run/EGEconomySubsystem.h"
#include "Run/EGRunDirectorSubsystem.h"
#include "Screens/EGBoardScreens.h"
#include "Screens/EGInfoScreens.h"
#include "Screens/EGMenuScreens.h"

namespace
{
	class FEGBoardInteraction final : public IAutomationLatentCommand
	{
	public:
		explicit FEGBoardInteraction(FAutomationTestBase* Owner) : Test(Owner), Start(FPlatformTime::Seconds()) {}
		virtual bool Update() override
		{
			const auto Now = FPlatformTime::Seconds();
			if (Now - Start > 240.)
			{
				return Fail(TEXT("Scenario timed out"));
			}
			auto* World = GEditor ? GEditor->PlayWorld.Get() : nullptr;
			if (!World || !World->HasBegunPlay() || World->bIsTearingDown)
			{
				return false;
			}
			auto* UI = World->GetSubsystem<UEGViewModelSubsystem>();
			auto* Layout = UI ? UI->Layout() : nullptr;
			if (!Layout || !UI->Player() || !UI->Scene())
			{
				return false;
			}
			auto* PC = UI->Player();
			auto* Game = Cast<UEGBoardHUD>(Layout->Active(EGTags::UILayerGame));
			auto* Drawer = Layout->Active(EGTags::UILayerGameMenu);
			auto* Window = Layout->Active(EGTags::UILayerModal);
			auto* Overlay = Layout->Active(EGTags::UILayerOverlay);
			auto& Trade = UI->Economy();
			const auto& Party = Trade.Party();
			auto& Flow = UI->Director();
			auto* Hand = UI->Model<UEGHandViewModel>();
			auto* Shop = UI->Model<UEGEconomyViewModel>();
			auto* Stats = UI->Model<UEGBattleStatsViewModel>();
			FString Why;
			if (Now < Ready || FScreenshotRequest::IsScreenshotRequested())
			{
				return false;
			}
			if (UI->Scene()->State() == EEGSceneState::Failed)
			{
				return Fail(TEXT("Scene failed"));
			}
			if (Step >= 3 && Step < 51 && (!Game || Flow.Phase() != EEGRunPhase::Preparation))
			{
				return Fail(TEXT("Board closed during preparation"));
			}
			const auto Home = FIntPoint(3, 0);
			const auto NewCell = FIntPoint(1, 1);
			const auto Side = FIntPoint(5, 1);
			auto Center = [](UWidget* Widget) { return EGViewportProjection::WidgetScreenPosition(Widget, {.5, .5}); };
			auto Target = [&](FIntPoint Cell) { return EGPlay::Cell(*World, Cell); };
			auto Click = [&](UUserWidget* Parent, FName Name) { return EGPlay::Click(Parent, Name, Why); };
			auto Move = [&](FVector2D Point) { return Gesture.Move(Point, Why); };
			auto Drop = [&]() { return Gesture.Release(Why); };
			auto Reach = [&](FGuid Key, FIntPoint Position)
			{
				const auto* Entry = Party.Find(Key);
				return Entry && Entry->IsDeployed() && Entry->Cell == Position;
			};
			auto Matches = [&]()
			{
				const auto* Label = Cast<UTextBlock>(Game->GetWidgetFromName(TEXT("Gold")));
				return Label && Label->GetText().EqualTo(Shop->Gold) && Shop->Revision() == Trade.Revision();
			};

			double Interval = .17;
			switch (Step)
			{
				case 0:
					if (!UI->IsAtTitle() || !Drawer || !Drawer->GetCachedGeometry().GetLocalSize().X)
					{
						return false;
					}
					if (!Click(Drawer, TEXT("OpeningStart")))
					{
						return Fail(Why);
					}
					break;
				case 1:
					if (UI->Scene()->State() == EEGSceneState::Loading)
					{
						return false;
					}
					if (!Cast<UEGCinematicOverlay>(Overlay) || Overlay->GetCachedGeometry().GetLocalSize().X <= 0.f)
					{
						return false;
					}
					if (!Click(Overlay, TEXT("SkipScene")))
					{
						return Fail(Why);
					}
					Interval = .75;
					break;
				case 2:
					if (!Game || Flow.Phase() != EEGRunPhase::Preparation)
					{
						return false;
					}
					if (Hand->Cards.Num() < 2 || UI->Battle().PreviewUnits().IsEmpty() || !Matches())
					{
						return Fail(TEXT("HUD inventory, balance or formation missing"));
					}
					Gift = Hand->Cards[0].Order.Unit;
					Extra = Hand->Cards[1].Order.Unit;
					if (!Trade.Protected(Gift) || !EGPlay::HandCard(Game, Extra))
					{
						return Fail(TEXT("Starting hand entry missing"));
					}
					EGPlay::Picture(TEXT("Preparation"));
					break;
				case 3:
					if (!Click(Game, TEXT("StageMap")))
					{
						return Fail(Why);
					}
					break;
				case 4:
					if (!Game->GetWidgetFromName(TEXT("StageWindow"))->IsVisible())
					{
						return Fail(TEXT("Missing stage preview"));
					}
					EGPlay::Picture(TEXT("Stages"));
					if (!EGPlay::Key(EKeys::Escape))
					{
						return Fail(TEXT("No board Back action"));
					}
					break;
				case 5:
					if (Window || Game->GetWidgetFromName(TEXT("StageWindow"))->IsVisible())
					{
						return Fail(TEXT("Back did not exclusively dismiss preview"));
					}
					if (!Click(Game, TEXT("PauseGame")))
					{
						return Fail(Why);
					}
					break;
				case 6:
					if (!World->IsPaused() || !Cast<UEGPauseMenu>(Window) || Flow.CanTrade())
					{
						return Fail(TEXT("Pause did not own both UI and simulation"));
					}
					Frozen = Flow.Time().Remaining;
					EGPlay::Picture(TEXT("Pause"));
					break;
				case 7:
					if (!Click(Window, TEXT("Settings")))
					{
						return Fail(Why);
					}
					break;
				case 8:
					if (!Cast<UEGSettingsModal>(Window) || !World->IsPaused() ||
						!FMath::IsNearlyEqual(Flow.Time().Remaining, Frozen))
					{
						return Fail(TEXT("Clock moved behind settings"));
					}
					if (!EGPlay::Key(EKeys::Escape))
					{
						return Fail(TEXT("Cannot dismiss settings"));
					}
					break;
				case 9:
					if (!Cast<UEGPauseMenu>(Window) || !World->IsPaused() || !Click(Window, TEXT("Resume")))
					{
						return Fail(TEXT("Pause resume: ") + Why);
					}
					break;
				case 10:
					if (Window || World->IsPaused() || !Flow.CanTrade())
					{
						return Fail(TEXT("Preparation not resumed"));
					}
					Revision = Trade.Revision();
					if (!Gesture.Begin(EGPlay::HandCard(Game, Extra), Why))
					{
						return Fail(Why);
					}
					break;
				case 11:
					if (!Move(Target(Home)))
					{
						return Fail(Why);
					}
					break;
				case 12:
					if (!PC->IsDragging() || !Hand->bDragging || !Cast<UEGDragFeedback>(Overlay))
					{
						return Fail(TEXT("No live card drag"));
					}
					if (!Move(Target(NewCell)))
					{
						return Fail(Why);
					}
					EGPlay::Picture(TEXT("Drag"));
					break;
				case 13:
					if (!EGPlay::Key(EKeys::Escape))
					{
						return Fail(TEXT("Cannot cancel"));
					}
					break;
				case 14:
					if (PC->IsDragging() || Hand->bDragging || Trade.Revision() != Revision || Window)
					{
						return Fail(TEXT("Cancel mutated board or paused"));
					}
					Gesture.Cancel();
					break;
				case 15:
					if (!Gesture.Begin(EGPlay::HandCard(Game, Extra), Why))
					{
						return Fail(Why);
					}
					break;
				case 16:
					if (!Move(Center(EGPlay::HandCard(Game, Gift))))
					{
						return Fail(Why);
					}
					break;
				case 17:
					if (!Drop())
					{
						return Fail(Why);
					}
					break;
				case 18:
					if (Hand->Cards[0].Order.Unit != Extra || Trade.Revision() != Revision + 1)
					{
						return Fail(TEXT("Reorder must publish once"));
					}
					if (!Gesture.Begin(EGPlay::HandCard(Game, Gift), Why))
					{
						return Fail(Why);
					}
					break;
				case 19:
					if (!Move(Target(Home)))
					{
						return Fail(Why);
					}
					break;
				case 20:
					if (!Drop())
					{
						return Fail(Why);
					}
					break;
				case 21:
					if (!Reach(Gift, Home) || !Trade.Unit(Gift) || PC->IsDragging() || !Matches())
					{
						return Fail(TEXT("Placement failed"));
					}
					EGPlay::Picture(TEXT("Deployed"));
					if (!Gesture.Press(Target(Home), Why))
					{
						return Fail(Why);
					}
					break;
				case 22:
					if (!Drop())
					{
						return Fail(Why);
					}
					break;
				case 23:
					if (!Cast<UEGUnitInspector>(Drawer) || !UI->Model<UEGUnitInspectionViewModel>()->bCanRecall ||
						UI->Model<UEGUnitInspectionViewModel>()->bCanSell)
					{
						return Fail(FString::Printf(
							TEXT("Expected protected roster entry. Page %s actor %s recall=%d sale=%d"),
							*GetNameSafe(Drawer), *UI->Model<UEGUnitInspectionViewModel>()->InspectedId().ToString(),
							UI->Model<UEGUnitInspectionViewModel>()->bCanRecall,
							UI->Model<UEGUnitInspectionViewModel>()->bCanSell));
					}
					EGPlay::Picture(TEXT("Inspect"));
					break;
				case 24:
					if (!Click(Drawer, TEXT("CloseInfo")))
					{
						return Fail(Why);
					}
					break;
				case 25:
					if (!Gesture.Press(Target(Home), Why))
					{
						return Fail(Why);
					}
					break;
				case 26:
					if (!Move(Target(NewCell)))
					{
						return Fail(Why);
					}
					break;
				case 27:
					if (!PC->IsDragging() || !Drop())
					{
						return Fail(TEXT("Move drag: ") + Why);
					}
					break;
				case 28:
					if (!Reach(Gift, NewCell))
					{
						return Fail(TEXT("Move did not publish to the target cell"));
					}
					if (!Gesture.Press(Target(NewCell), Why))
					{
						return Fail(Why);
					}
					break;
				case 29:
					if (!Move(Center(Game->GetWidgetFromName(TEXT("HandTray")))))
					{
						return Fail(Why);
					}
					break;
				case 30:
					if (!Drop())
					{
						return Fail(Why);
					}
					break;
				case 31:
					if (!Party.Find(Gift) || Party.Find(Gift)->Location != EEGLocation::Reserve ||
						!EGPlay::HandCard(Game, Gift))
					{
						return Fail(TEXT("Withdraw failed"));
					}
					if (!Click(Game, TEXT("OpenShop")))
					{
						return Fail(Why);
					}
					break;
				case 32:
					if (!Cast<UEGShopDrawer>(Drawer) || Shop->Shop.Num() != Trade.Wallet().Shop.Num())
					{
						return Fail(TEXT("Wrong shop inventory"));
					}
					EGPlay::Picture(TEXT("Shop"));
					break;
				case 33:
					if (!Click(Drawer, TEXT("HoldStock")))
					{
						return Fail(Why);
					}
					break;
				case 34:
					if (!Shop->bLocked || !Trade.Wallet().bShopLocked || !Click(Drawer, TEXT("Reroll")))
					{
						return Fail(TEXT("Lock or reroll failed: ") + Why);
					}
					break;
				case 35:
					if (Trade.Wallet().FreeRefreshes != 0 || !Trade.ShopCard(0))
					{
						return Fail(TEXT("Free roll not consumed"));
					}
					Gold = Trade.Wallet().Gold;
					Cost = Trade.ShopCard(0)->Cost;
					if (!EGPlay::Click(EGPlay::Offer(Drawer, 0), Why))
					{
						return Fail(Why);
					}
					break;
				case 36:
					if (!Matches() || Trade.Wallet().Gold != Gold - Cost || Trade.ShopCard(0) || Hand->Cards.Num() != 3)
					{
						return Fail(TEXT("Purchase did not update the wallet and hand"));
					}
					Bought = Hand->Cards.Last().Order.Unit;
					if (Trade.Protected(Bought))
					{
						Bought = Extra;
					}
					if (!Gesture.Begin(EGPlay::HandCard(Game, Bought), Why))
					{
						return Fail(Why);
					}
					break;
				case 37:
					if (!Move(Target(Home)))
					{
						return Fail(Why);
					}
					break;
				case 38:
					Gold = Trade.Wallet().Gold;
					Refund = Trade.SaleValue(Bought);
					if (!Move(Center(Game->GetWidgetFromName(TEXT("SellLeft")))))
					{
						return Fail(Why);
					}
					break;
				case 39:
					EGPlay::Picture(TEXT("SellLeft"));
					break;
				case 40:
					if (!Drop())
					{
						return Fail(Why);
					}
					break;
				case 41:
					if (!Matches() || Trade.Wallet().Gold != Gold + Refund || Party.Find(Bought))
					{
						return Fail(TEXT("Sale did not settle on the left"));
					}
					Slot = INDEX_NONE;
					for (int32 I = 1; I < Trade.Wallet().Shop.Num(); ++I)
					{
						if (Trade.ShopCard(I) && !Flow.Run()->StartingCards.Contains(Trade.ShopCard(I)) &&
							Trade.ShopCard(I)->Cost <= Trade.Wallet().Gold)
						{
							Slot = I;
							break;
						}
					}
					if (Slot < 0 || !Gesture.Begin(EGPlay::Offer(Drawer, Slot), Why))
					{
						return Fail(TEXT("Cannot drag directly from stock: ") + Why);
					}
					break;
				case 42:
					if (!Move(Target(Side)))
					{
						return Fail(Why);
					}
					break;
				case 43:
					if (!Drop())
					{
						return Fail(Why);
					}
					break;
				case 44:
					if (Trade.ShopCard(Slot) || Party.Count(EEGLocation::Board) != 1 || !Matches())
					{
						return Fail(TEXT("Drag purchase failed"));
					}
					Bought = Party.Records.Last().Id;
					if (!Reach(Bought, Side) || !Click(Drawer, TEXT("CloseShop")))
					{
						return Fail(TEXT("Close shop: ") + Why);
					}
					break;
				case 45:
					Gold = Trade.Wallet().Gold;
					Refund = Trade.SaleValue(Bought);
					if (!Gesture.Press(Target(Side), Why))
					{
						return Fail(Why);
					}
					break;
				case 46:
					if (!Move(Target(NewCell)))
					{
						return Fail(Why);
					}
					break;
				case 47:
					if (!Move(Center(Game->GetWidgetFromName(TEXT("SellRight")))))
					{
						return Fail(Why);
					}
					break;
				case 48:
					if (!Drop())
					{
						return Fail(Why);
					}
					break;
				case 49:
					if (!Matches() || Trade.Wallet().Gold != Gold + Refund || Trade.Unit(Bought) || Party.Find(Bought))
					{
						return Fail(TEXT("Sale did not settle on the right"));
					}
					if (!Gesture.Begin(EGPlay::HandCard(Game, Gift), Why))
					{
						return Fail(Why);
					}
					break;
				case 50:
					if (!Move(Target(NewCell)))
					{
						return Fail(Why);
					}
					break;
				case 51:
					if (!Drop())
					{
						return Fail(Why);
					}
					break;
				case 52:
					if (!Reach(Gift, NewCell) || !Click(Game, TEXT("BeginCombat")))
					{
						return Fail(TEXT("Combat button: ") + Why);
					}
					break;
				case 53:
					if (Flow.Phase() != EEGRunPhase::Combat || !Game || !Click(Game, TEXT("OpenStats")))
					{
						return Fail(TEXT("Open statistics: ") + Why);
					}
					break;
				case 54:
					if (!Cast<UEGBattleStatsDrawer>(Drawer) || Stats->Ranking.IsEmpty() ||
						!Click(Drawer, TEXT("ShowTaken")))
					{
						return Fail(TEXT("Combat totals: ") + Why);
					}
					break;
				case 55:
					if (Stats->Current() != EEGStatistic::Received || !Click(Drawer, TEXT("ShowHealing")))
					{
						return Fail(TEXT("Healing tab: ") + Why);
					}
					break;
				case 56:
					if (Stats->Current() != EEGStatistic::Healing || !Click(Drawer, TEXT("ShowShield")))
					{
						return Fail(TEXT("Shield tab: ") + Why);
					}
					break;
				case 57:
					if (Stats->Current() != EEGStatistic::Shield || !Click(Drawer, TEXT("ShowDamage")))
					{
						return Fail(TEXT("Damage tab: ") + Why);
					}
					break;
				case 58:
					if (!Click(Drawer, TEXT("TeamToggle")))
					{
						return Fail(Why);
					}
					Interval = .65;
					break;
				case 59:
					if (Stats->ShownTeam() != EEGTeam::Enemies || Stats->Ranking.IsEmpty())
					{
						return Fail(TEXT("Missing opposing scores"));
					}
					EGPlay::Picture(TEXT("Scoreboard"));
					break;
				case 60:
					if (!Click(Drawer, TEXT("CloseStats")))
					{
						return Fail(Why);
					}
					break;
				case 61:
					if (!EGPlay::Key(EKeys::Escape))
					{
						return Fail(TEXT("Cannot pause combat"));
					}
					break;
				case 62:
					if (!Cast<UEGPauseMenu>(Window) || !World->IsPaused() || !Click(Window, TEXT("ToTitle")))
					{
						return Fail(TEXT("Return to title: ") + Why);
					}
					break;
				default:
					if (!UI->IsAtTitle() || !Cast<UEGMainMenu>(Drawer))
					{
						return false;
					}
					if (World->IsPaused() || Game || Window || Flow.RunId().IsValid())
					{
						return Fail(TEXT("Previous game continued behind the title"));
					}
					Test->AddInfo(TEXT("BOARD=checked hand, reorder, cancel, deploy, move, inspect, withdraw, pause, "
									   "settings, shop, refresh, lock, sale, statistics and return"));
					return true;
			}
			++Step;
			Ready = Now + Interval;
			return false;
		}

	private:
		bool Fail(const FString& Why)
		{
			Gesture.Cancel();
			EGPlay::Picture(TEXT("Failure"));
			Test->AddError(FString::Printf(TEXT("Board step %d. %s"), Step, *Why));
			return true;
		}
		FAutomationTestBase* Test;
		double Start = 0., Ready = 0.;
		int32 Step = 0, Gold = 0, Cost = 0, Refund = 0, Slot = 0;
		int64 Revision = 0;
		float Frozen = 0.f;
		FGuid Gift, Extra, Bought;
		EGPlay::FGesture Gesture;
	};
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGBoardPIE, "ElyGambit.Integration.FullFlow.Board",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FEGBoardPIE::RunTest(const FString&)
{
	if (!GEditor || !GUnrealEd || GEditor->PlayWorld || !FApp::CanEverRender())
	{
		AddError(TEXT("A graphical editor and idle PIE are required"));
		return false;
	}
	ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(EGGameData::BoardMapName().ToString()));
	ADD_LATENT_AUTOMATION_COMMAND(FEGStartInWindow());
	ADD_LATENT_AUTOMATION_COMMAND(FEGBoardInteraction(this));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}
#endif
