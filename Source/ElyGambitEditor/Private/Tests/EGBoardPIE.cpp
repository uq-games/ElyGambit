#if WITH_DEV_AUTOMATION_TESTS
#include "EGUIPlay.h"

#include "Combat/EGBattleSubsystem.h"
#include "Board/EGChessBoard.h"
#include "Board/EGBoardNavigationSubsystem.h"
#include "Engine/AssetManager.h"
#include "Engine/Texture2D.h"
#include "EGCardDataAsset.h"
#include "Presentation/EGPresentationWorldSubsystem.h"
#include "ViewModels/EGMenuViewModels.h"
#include "Components/TextBlock.h"
#include "EGGameConfigDataAsset.h"
#include "EGGameplayTags.h"
#include "EGViewportProjection.h"
#include "Game/EGChessPlayerController.h"
#include "Layout/EGRootLayoutWidget.h"
#include "Layout/EGViewModelSubsystem.h"
#include "Misc/App.h"
#include "Misc/CoreDelegates.h"
#include "Run/EGEconomySubsystem.h"
#include "Run/EGRunDirectorSubsystem.h"
#include "Misc/CommandLine.h"
#include "Screens/EGBoardScreens.h"
#include "Screens/EGInfoScreens.h"
#include "Screens/EGMenuScreens.h"

namespace
{
	static bool CheckProjection(APlayerController* Player, const AEGChessBoard& Board)
	{
		EGViewportProjection::FBatch Camera(Player);
		for (const FVector Offset : {FVector::ZeroVector, FVector(-120., 100., 45.), FVector(190., -160., 225.)})
		{
			const FVector WorldPoint = Board.GetActorLocation() + Offset;
			FVector2D Reference, Projected;
			if (!EGViewportProjection::TryProject(Player, WorldPoint, Reference) ||
				!Camera.Project(WorldPoint, Projected) || !Reference.Equals(Projected, 0.01))
			{
				return false;
			}
		}
		return true;
	}

	class FEGBoardInteraction final : public IAutomationLatentCommand
	{
	public:
		explicit FEGBoardInteraction(FAutomationTestBase* Owner) : Test(Owner), Start(FPlatformTime::Seconds()) {}
		virtual bool Update() override
		{
			const auto Now = FPlatformTime::Seconds();
			if (Now - Start > 480.)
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
			const auto* View = World->GetSubsystem<UEGPresentationWorldSubsystem>();
			const auto* Grid = World->GetSubsystem<UEGBoardNavigationSubsystem>()->Board();
			const auto* Match = UI->Model<UEGMatchViewModel>();
			if (Step == 1 || Step == 2)
			{
				const float Loaded = UI->Model<UEGSceneViewModel>()->Progress;
				if (Loaded < LastProgress || Loaded > 1.f ||
					(PC->BoardInputEnabled() && (!View->Streamed() || !View->OrbitArrived())))
				{
					return Fail(TEXT("Progress regressed or preparation escaped its gate"));
				}
				LastProgress = Loaded;
				if (View->OrbitArrived() && !View->Streamed() && Loaded > .40f && !bCapturedWait)
				{
					bCapturedWait = true;
					EGPlay::Picture(TEXT("Waiting"));
				}
				bWaitObserved |= View->OrbitArrived() && !View->Streamed() && !Flow.CanEditBoard();
			}
			if (Game && Step >= 3 && Step < 6 && !World->IsPaused())
			{
				if (Match->Time.EqualTo(LastTime) && Match->TimeRatio < LastRatio)
				{
					++ContinuousSamples;
				}
				LastTime = Match->Time;
				LastRatio = Match->TimeRatio;
			}
			if (Now < Ready || GFrameCounter < NextInputFrame || FScreenshotRequest::IsScreenshotRequested())
			{
				return false;
			}
			// Match the campaign test. One long frame can consume the entire wall-clock
			// delay without processing a drop, refreshing the model and laying out Slate.
			NextInputFrame = GFrameCounter + 3;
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
					if (TextureSeries(TEXT("Menu"))) return false;
					if (!Click(Drawer, TEXT("OpeningStart")))
					{
						return Fail(Why);
					}
					if (UI->Scene()->State() != EEGSceneState::Opening || View->Streamed() || Flow.CanEditBoard())
					{
						return Fail(TEXT("Orbit was serialized behind streaming"));
					}
					break;
				case 1:
					if (UI->Scene()->State() == EEGSceneState::Loading)
					{
						return false;
					}
					if (!Cast<UEGOpeningLoadingOverlay>(Overlay) ||
						Overlay->GetCachedGeometry().GetLocalSize().X <= 0.f)
					{
						return false;
					}
					EGPlay::Picture(TEXT("OpeningLoad"));
					if (!Click(Overlay, TEXT("SkipScene")))
					{
						return Fail(Why);
					}
					Interval = .75;
					break;
				case 2:
					if (!Game || Flow.Phase() != EEGRunPhase::Preparation || Cast<UEGOpeningLoadingOverlay>(Overlay))
					{
						return false;
					}
					if (!View->WarmSystemCount() || LastProgress != 1.f || !View->Streamed() ||
						!View->OrbitArrived() || Grid->PlanningVisible())
					{
						return Fail(TEXT("Invalid preparation gate or persistent deployment tint"));
					}
					Test->AddInfo(FString::Printf(TEXT("ORBIT=parallel waited=%d progress=100"), bWaitObserved));
					if (Hand->Cards.Num() < 2 || UI->Battle().PreviewUnits().IsEmpty() || !Matches())
					{
						return Fail(TEXT("HUD inventory, balance or formation missing"));
					}
					if (!CheckProjection(World->GetFirstPlayerController(), *Grid))
					{
						return Fail(TEXT("HUD batch projection disagrees with the engine viewport"));
					}
					Gift = Hand->Cards[0].Order.Unit;
					Extra = Hand->Cards[1].Order.Unit;
					if (!Trade.Protected(Gift) || !EGPlay::HandCard(Game, Extra))
					{
						return Fail(TEXT("Starting hand entry missing"));
					}
					if (TextureSeries(TEXT("HUD"))) return false;
					EGPlay::Picture(TEXT("Preparation"));
					break;
				case 3:
					if (Probe == 0)
					{
						if (!Click(Game, TEXT("QuickVolume")))
						{
							return Fail(Why);
						}
						++Probe;
						Ready = Now + .25;
						return false;
					}
					if (Probe == 1)
					{
						if (!Game->GetWidgetFromName(TEXT("VolumePanel"))->IsVisible())
						{
							return Fail(TEXT("Volume control failed to open"));
						}
						EGPlay::Picture(TEXT("Volume"));
						++Probe;
						return false;
					}
					if (!Click(Game, TEXT("StageMap")) || Game->GetWidgetFromName(TEXT("VolumePanel"))->IsVisible())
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
					if (!Gesture.Press(Target(Side), Why) || !Drop())
					{
						return Fail(TEXT("Outside stage click: ") + Why);
					}
					break;
				case 5:
					if (Window || Game->GetWidgetFromName(TEXT("StageWindow"))->IsVisible())
					{
						return Fail(TEXT("Back did not exclusively dismiss preview"));
					}
					if (ContinuousSamples < 2)
					{
						return Fail(TEXT("No sub-second MVVM clock samples"));
					}
					if (!Click(Game, TEXT("PauseGame")))
					{
						return Fail(Why);
					}
					break;
				case 6:
					if (!World->IsPaused() || !Cast<UEGPauseMenu>(Window) || Flow.CanEditBoard())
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
					if (!Gesture.Press(EGViewportProjection::WidgetScreenPosition(Window, {.1, .53}), Why) || !Drop())
					{
						return Fail(TEXT("Cannot dismiss settings via shade: ") + Why);
					}
					break;
				case 9:
					if (!Cast<UEGPauseMenu>(Window) || !World->IsPaused() || !Click(Window, TEXT("Resume")))
					{
						return Fail(TEXT("Pause resume: ") + Why);
					}
					break;
				case 10:
					if (Window || World->IsPaused() || !Flow.CanEditBoard())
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
					if (Probe == 2)
					{
						if (!Game->GetWidgetFromName(TEXT("CardPreview"))->IsVisible())
						{
							return Fail(TEXT("Missing full hand preview"));
						}
						if (TextureSeries(TEXT("HandHover"))) return false;
						EGPlay::Picture(TEXT("HandHover"));
						++Probe;
						return false;
					}
					if (!Move(Target(Home)))
					{
						return Fail(Why);
					}
					break;
				case 12:
				{
					if (!PC->IsDragging() || !Hand->bDragging || !Cast<UEGDragFeedback>(Overlay))
					{
						return Fail(TEXT("No live card drag"));
					}
					if (!Grid->PlanningVisible() || !View->ActivePreview() ||
						Overlay->GetWidgetFromName(TEXT("DragToken"))->IsVisible())
					{
						return Fail(TEXT("Missing field or model, or 2D token overlaps 3D"));
					}
					if (!bSampledPointer)
					{
						if (!Move(Target(NewCell)))
						{
							return Fail(Why);
						}
						bSampledPointer = true;
						Ready = Now + .2;
						return false;
					}
					if (!bShift)
					{
						bShift = true;
						BeforeShift = View->ActivePreview()->GetActorLocation();
						if (!Move(FMath::Lerp(Target(NewCell), Target({2, 1}), .3)))
						{
							return Fail(Why);
						}
						Ready = Now + .2;
						return false;
					}
					const FVector Preview = View->ActivePreview()->GetActorLocation();
					FIntPoint Landing;
					if (!Grid->WorldToCell(Preview, Landing) || Landing != NewCell ||
						FVector::Dist2D(Preview, BeforeShift) < Grid->CellWidth * .15 ||
						FVector::Dist2D(Preview, Grid->CellToWorld(NewCell)) < Grid->CellWidth * .15)
					{
						return Fail(TEXT("Preview snapped to cell center"));
					}
					if (TextureSeries(TEXT("Drag"))) return false;
					bSampledPointer = false;
					EGPlay::Picture(TEXT("Drag"));
					break;
				}
				case 13:
					if (!EGPlay::Key(EKeys::Escape))
					{
						return Fail(TEXT("Cannot cancel"));
					}
					break;
				case 14:
					if (Grid->PlanningVisible() || View->ActivePreview() || PC->IsDragging() || Hand->bDragging ||
						Cast<UEGDragFeedback>(Overlay) ||
						Trade.Revision() != Revision || Window)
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
					if (!ObserveDrop(*UI, Revision))
					{
						return Fail(TEXT("Reorder must commit once and defer widget publication"));
					}
					break;
				case 18:
					if (!bOverlayClosed)
					{
						return Fail(TEXT("Drag feedback still active at frame start after reorder"));
					}
					if (!bPublished || Hand->Cards.IsEmpty() || Hand->Cards[0].Order.Unit != Extra ||
						Trade.Revision() != Revision + 1)
					{
						return Fail(TEXT("Reorder did not publish both lists before the next world tick"));
					}
					LeadingSlot = EGPlay::HandCard(Game, Extra);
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
					if (!ObserveDrop(*UI, Revision + 1))
					{
						return Fail(TEXT("Placement must commit once and defer widget publication"));
					}
					break;
				case 21:
					if (!Reach(Gift, Home) || !Trade.Unit(Gift) || PC->IsDragging() || !Matches())
					{
						return Fail(TEXT("Placement failed"));
					}
					if (!bOverlayClosed || !bPublished || !RetainedFirstSlot(Game, Trade.Revision()))
					{
						return Fail(TEXT("Deployment replaced the leading slot or left its order stale"));
					}
					Test->AddInfo(TEXT("ORDER=checked commit=1 deferred=1 publishedBeforeWorldTick=1 reorder=1 deploy=1"));
					EGPlay::Picture(TEXT("Deployed"));
					if (!Gesture.Press(Target(Home), Why))
					{
						return Fail(Why);
					}
					break;
				case 22:
					if (!bSampledPointer)
					{
						EGPlay::Picture(TEXT("UnitHover"));
						bSampledPointer = true;
						return false;
					}
					bSampledPointer = false;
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
					if (TextureSeries(TEXT("Inspect"))) return false;
					EGPlay::Picture(TEXT("Inspect"));
					break;
				case 24:
					if (!PC->BoardInputEnabled() || !Cast<UEGUnitInspector>(Drawer))
					{
						return Fail(TEXT("Inspector blocked board input"));
					}
					if (SwitchStep == 0)
					{
						if (!EGPlay::Click(EGPlay::HandCard(Game, Extra), Why))
						{
							return Fail(Why);
						}
						++SwitchStep;
						Ready = Now + .2;
						return false;
					}
					if (UI->Model<UEGUnitInspectionViewModel>()->InspectedId() != Extra)
					{
						return Fail(TEXT("Did not switch directly to second card"));
					}
					if (SwitchStep == 1)
					{
						if (!Gesture.Press(Target(Side), Why))
						{
							return Fail(Why);
						}
						++SwitchStep;
						Ready = Now + .1;
						return false;
					}
					if (!Drop())
					{
						return Fail(Why);
					}
					break;
				case 25:
					if (Drawer || !Gesture.Press(Target(Home), Why))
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
					if (!bSampledPointer)
					{
						EGPlay::Picture(TEXT("MovePreview"));
						bSampledPointer = true;
						return false;
					}
					bSampledPointer = false;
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
					if (!RetainedFirstSlot(Game, Trade.Revision()))
					{
						return Fail(TEXT("Withdraw replaced the leading slot or left its order stale"));
					}
					Test->AddInfo(TEXT("SLOTS=checked shrink=1 grow=1 fresh=1"));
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
					if (TextureSeries(TEXT("Shop"))) return false;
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
					if (!bSampledPointer)
					{
						auto* Offer = EGPlay::Offer(Drawer, Slot);
						auto* Tip = Offer ? Offer->GetWidgetFromName(TEXT("OfferTip")) : nullptr;
						if (!Tip || !Tip->IsVisible())
						{
							return Fail(TEXT("No shop card hover information"));
						}
						EGPlay::Picture(TEXT("ShopHover"));
						bSampledPointer = true;
						return false;
					}
					bSampledPointer = false;
					if (!Move(Target(Side)))
					{
						return Fail(Why);
					}
					break;
				case 43:
					if (Probe == 3)
					{
						EGPlay::Picture(TEXT("ShopDrag"));
						Gold = Trade.Wallet().Gold;
						Revision = Trade.Revision();
						++Probe;
						return false;
					}
					if (Probe == 4)
					{
						if (!Move(Center(EGPlay::Offer(Drawer, Slot))))
						{
							return Fail(Why);
						}
						++Probe;
						Ready = Now + .2;
						return false;
					}
					if (Probe == 5)
					{
						EGPlay::Picture(TEXT("ShopReturn"));
						++Probe;
						return false;
					}
					if (Probe == 6)
					{
						if (!Drop() || PC->IsDragging() || Trade.Revision() != Revision || !Trade.ShopCard(Slot) ||
							Trade.Wallet().Gold != Gold)
						{
							return Fail(TEXT("Returning stock mutated the order: ") + Why);
						}
						if (!ObserveDrop(*UI, Revision, false))
						{
							return Fail(TEXT("Shop cancellation changed the published revision"));
						}
						++Probe;
						Ready = Now + .25;
						return false;
					}
					if (Probe == 7)
					{
						if (!bOverlayClosed || !bPublished)
						{
							return Fail(TEXT("Shop cancellation left a drag overlay or stale order"));
						}
						Test->AddInfo(TEXT("DROP=checked cleared=reorder,deploy,cancel"));
						if (!Gesture.Begin(EGPlay::Offer(Drawer, Slot), Why))
						{
							return Fail(Why);
						}
						++Probe;
						Step = 42;
						Ready = Now + .2;
						return false;
					}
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
					if (!Reach(Bought, Side) || !Gesture.Press(Target(NewCell), Why))
					{
						return Fail(TEXT("Close shop: ") + Why);
					}
					break;
				case 45:
					if (Gesture.Active())
					{
						if (!Drop())
						{
							return Fail(Why);
						}
						Ready = Now + .25;
						return false;
					}
					if (Drawer)
					{
						return Fail(TEXT("Shop ignored outside click"));
					}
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
					if (!bSampledPointer)
					{
						EGPlay::Picture(TEXT("SellRight"));
						bSampledPointer = true;
						return false;
					}
					bSampledPointer = false;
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
					if (Flow.IsCombatQueued())
					{
						return false;
					}
					if (Flow.Phase() != EEGRunPhase::Combat || View->HasPendingEffects() || !Game || !Click(Game, TEXT("OpenStats")))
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
					if (!Gesture.Press(Target(Side), Why))
					{
						return Fail(Why);
					}
					break;
				case 61:
					if (Gesture.Active())
					{
						if (!Drop())
						{
							return Fail(Why);
						}
						Ready = Now + .25;
						return false;
					}
					if (Drawer)
					{
						return Fail(TEXT("Statistics ignored outside click"));
					}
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
				case 63:
					if (!UI->IsAtTitle() || !Cast<UEGMainMenu>(Drawer))
					{
						return false;
					}
					if (World->IsPaused() || Game || Window || Flow.RunId().IsValid())
					{
						return Fail(TEXT("Previous game continued behind the title"));
					}
					if (TextureSeries(TEXT("Menu"))) return false;
					if (!Click(Drawer, TEXT("OpeningStart")))
					{
						return Fail(Why);
					}
					Interval = 1.6;
					break;
				case 64:
					if (!Cast<UEGOpeningLoadingOverlay>(Overlay) || View->OrbitArrived())
					{
						return Fail(TEXT("Second orbit not visible"));
					}
					EGPlay::Picture(TEXT("Orbit"));
					break;
				case 65:
					if (!Game || !Flow.CanEditBoard())
					{
						return false;
					}
					if (!Click(Game, TEXT("OpenShop")))
					{
						return Fail(Why);
					}
					Interval = .4;
					break;
				case 66:
				{
					auto* Page = Cast<UEGShopDrawer>(Drawer);
					if (!Page)
					{
						return Fail(TEXT("No shop for comparison"));
					}
					// Render unmodified DA art beside the production card. Only the test widget is populated.
					auto& Manager = UAssetManager::Get();
					TArray<FPrimaryAssetId> Ids;
					Manager.GetPrimaryAssetIdList(TEXT("Card"), Ids);
					Ids.Sort([](const auto& A, const auto& B) { return A.ToString() < B.ToString(); });
					if (Ids.Num() != 12)
					{
						return Fail(TEXT("Expected twelve card assets"));
					}
					if (Pair > 0)
					{
						EGPlay::Picture(FString::Printf(TEXT("Cards_%02d"), Pair));
					}
					if (Pair == 6)
					{
						Page->SetOffers(Shop->Shop);
						if (!Click(Drawer, TEXT("CloseShop")))
						{
							return Fail(Why);
						}
						break;
					}
					TArray<FEGCardSlot> Items;
					for (int32 I = 0; I < 2; ++I)
					{
						const auto* Card =
							Cast<UEGCardDataAsset>(Manager.GetPrimaryAssetPath(Ids[2 * Pair + I]).ResolveObject());
						if (!Card || !Card->CardArtwork.IsValid())
						{
							return Fail(TEXT("Unloaded comparison art"));
						}
						FEGCardSlot Sample;
						Sample.Name = Card->DisplayName;
						Sample.Level = FText::FromString(TEXT("Lv.1"));
						Sample.Price = FText::AsNumber(Card->Cost);
						Sample.Artwork = Card->CardArtwork.Get();
						Items.Add(Sample);
						Items.Add(Sample);
						Test->AddInfo(FString::Printf(TEXT("PAIR=%d %s"), Pair + 1, *Card->GetName()));
					}
					Page->SetOffers(Items);
					for (int32 I : {0, 2})
					{
						auto* Entry = EGPlay::Offer(Page, I);
						if (!Entry)
						{
							return Fail(TEXT("Missing comparison slot"));
						}
						for (const TCHAR* Layer : {TEXT("InscriptionShade"), TEXT("CrystalVeil"), TEXT("LevelSetting"),
												   TEXT("CardNameFit"), TEXT("CardLevel"), TEXT("Cost")})
						{
							auto* Control = Entry->GetWidgetFromName(Layer);
							if (!Control)
							{
								return Fail(Layer);
							}
							Control->SetVisibility(ESlateVisibility::Collapsed);
						}
					}
					++Pair;
					Ready = Now + .45;
					return false;
				}
				case 67:
					if (Drawer || !Game || !Match->bCanFight || !Click(Game, TEXT("BeginCombat")))
					{
						return Fail(TEXT("Empty manual start: ") + Why);
					}
					Interval = .75;
					break;
				case 68:
				case 71:
					if (Flow.Phase() != EEGRunPhase::Settlement || !Flow.Settlement().bEmptyBoard ||
						Flow.Settlement().bWon || !Flow.Settlement().RoundId.IsValid() ||
						UI->Scene()->State() != EEGSceneState::Showdown || !Overlay ||
						Overlay->Id() != TEXT("EncounterNotice") || Overlay->GetRenderOpacity() < .5f)
					{
						return Fail(TEXT("Expected empty loss with visible notice and master sequence"));
					}
					EGPlay::Picture(Step == 68 ? TEXT("Forfeit") : TEXT("TimeoutForfeit"));
					Interval = .5;
					break;
				case 69:
					if (View->ImpactCount() < 1)
					{
						if (Flow.Phase() != EEGRunPhase::Settlement)
						{
							return Fail(TEXT("Master sequence completed without impact"));
						}
						return false;
					}
					if (!bCapturedImpact)
					{
						bCapturedImpact = true;
						Ready = Now + .1;
						return false;
					}
					EGPlay::Picture(TEXT("ForfeitStrike"));
					break;
				case 70:
					if (Flow.Stage() == 1)
					{
						return false;
					}
					if (Flow.CanEditBoard())
					{
						if (Flow.Stage() != 2 || !Flow.Results()[0].bEmptyBoard)
						{
							return Fail(TEXT("Incorrect empty loss advancement"));
						}
						bWaitedTimeout = true;
						return false;
					}
					if (!bWaitedTimeout || Flow.Phase() != EEGRunPhase::Settlement)
					{
						return Fail(TEXT("Preparation did not expire into settlement"));
					}
					Interval = .75;
					break;
				default:
					if (Flow.Phase() == EEGRunPhase::Settlement)
					{
						return false;
					}
					if (View->ImpactCount() != 2 || Flow.Results().Num() != 2 || !Flow.Results()[1].bEmptyBoard ||
						Flow.Phase() != EEGRunPhase::Reward)
					{
						return Fail(TEXT("Timeout did not advance to signet choice"));
					}
					Test->AddInfo(FString::Printf(TEXT("POLISH=checked subsecond=%d cards=12 empty=manual,timeout"),
												  ContinuousSamples));
					Test->AddInfo(TEXT("BOARD=checked volume, hand preview, shop return, hand, reorder, cancel, "
									   "deploy, move, inspect, withdraw, pause, "
									   "settings, shop, refresh, lock, sale, statistics and return"));
					return true;
			}
			++Step;
			Ready = Now + Interval;
			return false;
		}

	private:
		bool ObserveDrop(UEGViewModelSubsystem& UI, int64 Before, bool bCommitted = true)
		{
			// A valid order commits during release. The active list must not be rebuilt on that stack.
			const int64 Expected = Before + int64(bCommitted);
			if (UI.Economy().Revision() != Expected || UI.Model<UEGEconomyViewModel>()->Revision() != Before)
			{
				return false;
			}
			bOverlayClosed = bPublished = false;
			NextFrameCheck = FCoreDelegates::OnBeginFrame.AddSP(SharedThis(this), &FEGBoardInteraction::CheckPublication,
																TWeakObjectPtr<UEGViewModelSubsystem>(&UI), Expected);
			return true;
		}

		void CheckPublication(TWeakObjectPtr<UEGViewModelSubsystem> Owner, int64 Expected)
		{
			FCoreDelegates::OnBeginFrame.Remove(NextFrameCheck);
			const auto* UI = Owner.Get();
			const auto* Shop = UI ? UI->Model<UEGEconomyViewModel>() : nullptr;
			const auto* Hand = UI ? UI->Model<UEGHandViewModel>() : nullptr;
			const auto* Root = UI ? UI->Layout() : nullptr;
			bOverlayClosed = Root && !Cast<UEGDragFeedback>(Root->Active(EGTags::UILayerOverlay));
			auto Stale = [Expected](const FEGCardSlot& Slot) { return Slot.Order.Revision != Expected; };
			bPublished = Shop && Hand && Shop->Revision() == Expected && !Shop->Shop.ContainsByPredicate(Stale) &&
						 !Hand->Cards.ContainsByPredicate(Stale);
		}

		bool RetainedFirstSlot(UEGBoardHUD* Game, int64 Expected) const
		{
			const auto* Entry = EGPlay::HandCard(Game, Extra);
			return Entry && Entry == LeadingSlot.Get() && Entry->Request().Revision == Expected;
		}

		bool TextureSeries(const FString& Id)
		{
			if (!bTextureReview || Step == CapturedStep) return false;
			if (GFrameCounter <= NextSample) return true;
			EGPlay::Picture(FString::Printf(TEXT("Textures_%s_%02d"), *Id, ++TextureSampleIndex));
			NextSample = GFrameCounter + 2;
			if (TextureSampleIndex == 6)
			{
				CapturedStep = Step;
				TextureSampleIndex = 0;
			}
			return true;
		}

		const bool bTextureReview = FParse::Param(FCommandLine::Get(), TEXT("EGTextureReview"));
		int32 CapturedStep = INDEX_NONE, TextureSampleIndex = 0;
		uint64 NextSample = 0;

		bool Fail(const FString& Why)
		{
			Gesture.Cancel();
			EGPlay::Picture(TEXT("Failure"));
			Test->AddError(FString::Printf(TEXT("Board step %d. %s"), Step, *Why));
			return true;
		}
		FAutomationTestBase* Test;
		double Start = 0., Ready = 0.;
		TWeakObjectPtr<UEGCardEntry> LeadingSlot;
		FDelegateHandle NextFrameCheck;
		bool bOverlayClosed = false;
		bool bPublished = false;
		uint64 NextInputFrame = 0;
		bool bSampledPointer = false;
		bool bShift = false, bWaitObserved = false, bCapturedWait = false;
		float LastProgress = 0.f, LastRatio = 0.f;
		FText LastTime;
		FVector BeforeShift = FVector::ZeroVector;
		int32 SwitchStep = 0, ContinuousSamples = 0;
		int32 Pair = 0;
		bool bWaitedTimeout = false, bCapturedImpact = false;
		int32 Probe = 0;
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
