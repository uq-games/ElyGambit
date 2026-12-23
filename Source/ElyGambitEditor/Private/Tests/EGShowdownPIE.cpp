#if WITH_DEV_AUTOMATION_TESTS
#include "EGUIPlay.h"
#include "Tests/EGAbilityFixture.h"
#include "Board/EGChessBoard.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/Image.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Presentation/EGSettlementDirector.h"
#include "Components/TextBlock.h"
#include "EGGameConfigDataAsset.h"
#include "Game/EGChessPlayerController.h"
#include "Layout/EGRootLayoutWidget.h"
#include "Layout/EGViewModelSubsystem.h"
#include "Presentation/EGPresentationWorldSubsystem.h"
#include "Screens/EGBoardScreens.h"
#include "Screens/EGMenuScreens.h"

namespace
{
	// A controlled defeat through actual lethal damage and a later win with the same locked offers.
	// The complete unscripted battle benchmark is kept separate from these screenshots.
	class FShowdownSequence final : public IAutomationLatentCommand
	{
	public:
		explicit FShowdownSequence(FAutomationTestBase* Owner) : Test(Owner) {}
		virtual ~FShowdownSequence() override { Gesture.Cancel(); }

		virtual bool Update() override
		{
			const bool bSaved = Captures.Pump();
			auto* W = GEditor ? GEditor->PlayWorld.Get() : nullptr;
			if (FPlatformTime::Seconds() - Start > 245.) return Fail(TEXT("Timeout"));
			if (!W || !W->HasBegunPlay() || W->bIsTearingDown || Frames > GFrameCounter ||
				FScreenshotRequest::IsScreenshotRequested()) return false;
			auto* UI = W->GetSubsystem<UEGViewModelSubsystem>();
			auto* Root = UI->Layout();
			auto* View = W->GetSubsystem<UEGPresentationWorldSubsystem>();
			if (!Root || !View || !UI->Player() || !W->GetSubsystem<UEGBoardNavigationSubsystem>()->Board()) return false;
			auto& Flow = UI->Director();
			auto& E = UI->Economy();
			auto& Battle = UI->Battle();
			auto* HUD = Cast<UEGBoardHUD>(Root->Active(EGTags::UILayerGame));
			auto* Menu = Root->Active(EGTags::UILayerGameMenu);
			auto* Shop = Cast<UEGShopDrawer>(Menu);
			auto* Entry = Shop && Slot >= 0 ? EGPlay::Offer(Shop, Slot) : nullptr;
			const double Now = W->GetTimeSeconds();
			if (Now < Since) return false;
			FString Why;
			auto Advance = [&](EState Next, double Delay = 0.)
			{
				Step = Next;
				Since = Now + Delay;
				Frame = 0;
				Frames = GFrameCounter + 2;
				return false;
			};
			auto Ready = [&]
			{
				return HUD && HUD->GetCachedGeometry().GetLocalSize().X && Flow.CanEditBoard() &&
					   !Root->Active(EGTags::UILayerOverlay) && !Root->Active(EGTags::UILayerModal);
			};
			auto Unchanged = [&]
			{
				return !UI->Player()->IsDragging() && Gold == E.Wallet().Gold && Revision == E.Revision() &&
					Seed == E.Wallet().Random.GetCurrentSeed() && ChanceSeed == E.Wallet().PollutionRandom.GetCurrentSeed() &&
					Generation == E.Wallet().StockGeneration && Owned == E.Party().Records.Num() &&
					E.PollutedSlot() == Slot && !E.ShopCard(Slot);
			};
			auto Panel = [&](const TCHAR* Label, const TCHAR* Attack, const TCHAR* Army, const TCHAR* Store)
			{
				return HUD && HUD->PressureOpen() && Text(HUD, TEXT("PressureTier")).Contains(Label) &&
					Text(HUD, TEXT("PressureAttack")) == Attack && Text(HUD, TEXT("PressureArmy")).Contains(Army) &&
					Text(HUD, TEXT("PressureStore")).Contains(Store);
			};
			const double Elapsed = Now - Since;
			switch (Step)
			{
				case Title:
					if (!UI->IsAtTitle() || !Menu || !Menu->GetCachedGeometry().GetLocalSize().X) return false;
					if (!EGPlay::Click(Menu, TEXT("OpeningStart"), Why)) return Fail(Why);
					return Advance(First);
				case First:
					if (!Ready() || E.Party().Records.Num() < 2 || View->HasPendingEffects()) return false;
					for (int32 I = 0; I < 2; I++)
					{
						auto Deploy = E.NewOrder(EEGOrder::Deploy, E.Party().Records[I].Id);
						Deploy.Cell = I ? FIntPoint(4, 2) : FIntPoint(2, 1);
						if (E.Execute(Deploy) != EEGOrderResult::Success) return Fail(TEXT("Deploy opening pair"));
					}
					return Advance(Open, 2.65);
				case Open:
					if (!Ready() || Flow.Corruption() != 50) return Fail(TEXT("Initial corruption"));
					if (!EGPlay::Click(HUD, TEXT("PressureButton"), Why)) return Fail(Why);
					return Advance(Current);
				case Current:
					if (!Panel(TEXT("当前"), TEXT("+2%"), TEXT("常规"), TEXT("正常"))) return Fail(TEXT("Current tier"));
					if (!Series(TEXT("Pressure_Open"), Elapsed)) return false;
					if (!EGPlay::Click(HUD, TEXT("Tier4"), Why)) return Fail(Why);
					return Advance(Preview);
				case Preview:
					if (!Panel(TEXT("预览"), TEXT("+5%"), TEXT("增援"), TEXT("10%")) ||
						Flow.Corruption() != 50 || E.PollutedSlot() >= 0) return Fail(TEXT("Preview mutated the shop"));
					if (!Series(TEXT("Pressure_Preview"), Elapsed)) return false;
					if (!EGPlay::Click(HUD, TEXT("Tier0"), Why)) return Fail(Why);
					return Advance(Low);
				case Low:
					if (!Panel(TEXT("预览"), TEXT("-3%"), TEXT("撤退"), TEXT("正常")) || Flow.Corruption() != 50)
						return Fail(TEXT("Low tier"));
					if (!Series(TEXT("Pressure_Low"), Elapsed)) return false;
					if (!EGPlay::Click(HUD, TEXT("PressureButton"), Why)) return Fail(Why);
					return Advance(Store, .3);
				case Store:
					if (!Ready() || HUD->PressureOpen()) return Fail(TEXT("Close pressure"));
					if (!EGPlay::Click(HUD, TEXT("OpenShop"), Why)) return Fail(Why);
					return Advance(Lock, .43);
				case Lock:
					if (!Shop || !EGPlay::Click(Shop, TEXT("HoldStock"), Why)) return Fail(TEXT("Lock ") + Why);
					return Advance(Close, .29);
				case Close:
					if (!Shop || !E.Wallet().bShopLocked || !EGPlay::Click(Shop, TEXT("CloseShop"), Why))
						return Fail(TEXT("Unlock or missing shop ") + Why);
					return Advance(Fight, .33);
				case Fight:
					if (!Ready() || Menu || View->HasPendingEffects()) return false;
					if (!E.Wallet().bShopLocked || E.BoardUnits().Num() != 2) return Fail(TEXT("Lost locked roster"));
					Round = Flow.Stage();
					Before = Flow.Corruption();
					if (Round > 5 || Round < 1 || !Flow.BeginCombat()) return Fail(TEXT("Start battle"));
					return Advance(Finish);
				case Finish:
				{
					const bool bWin = Round == 5;
					if (Flow.Phase() != EEGRunPhase::Settlement)
					{
						if (Flow.Stage() != Round || Elapsed > 12.) return Fail(TEXT("Missed victory tick"));
						if (!Battle.Running()) return false;
						for (AEGChessUnit* Unit : Battle.Units()) Unit->Brain()->Stop();
						const auto From = Battle.Team(bWin ? EEGTeam::Allies : EEGTeam::Enemies);
						const auto Victims = Battle.Team(bWin ? EEGTeam::Enemies : EEGTeam::Allies);
						if (From.IsEmpty()) return Fail(TEXT("Missing attacker"));
						for (auto* Target : Victims)
						{
							if (Target->CanBeTargeted()) FEGAbilityFixture::Fixed(*From[0], *Target, 100000.f, true);
						}
						// Damage marks the check. The next battle tick publishes the round receipt.
						return false;
					}
					if (Flow.Settlement().bWon != bWin ||
						!Flow.Settlement().bFinalElimination) return Fail(TEXT("Lethal receipt"));
					After = Flow.ProjectedCorruption();
					Ticket = Flow.Settlement().RoundId;
					bRejected = false;
					MeshSamples = 0;
					return Advance(Watch);
				}
				case Watch:
				{
					const bool bFull = Round == 1 || Round == 5;
					if (Flow.Phase() != EEGRunPhase::Settlement)
					{
						if (!bFull || Frame != 25 || !bRejected) return Fail(TEXT("Early settlement"));
						return Advance(Receipt);
					}
					if (Flow.Corruption() != Before || Flow.Results().Num() != Round - 1 || View->ImpactCount() > Round)
						return Fail(TEXT("Early or duplicate commit"));
					const double T = Flow.SettlementElapsed();
					if ((T >= 2.20 && T <= 2.70) || T >= 3.05)
					{
						TActorIterator<AEGSettlementDirector> Stage(W);
						auto* Piece = Stage ? Stage->FindComponentByClass<UStaticMeshComponent>() : nullptr;
						if (!Piece || Piece->GetOwner() != *Stage || Piece->IsCollisionEnabled())
							return Fail(TEXT("Invalid cosmetic component"));
						if (T < 2.85)
						{
							const FString Expected = Round == 5 ? TEXT("SM_Flight_RoseLyre") : TEXT("SM_Flight_VoidMandible");
							const FVector Eye = (UI->Player()->PlayerCameraManager->GetCameraLocation() -
												 Piece->GetComponentLocation()).GetSafeNormal();
							if (!Piece->IsVisible() || GetNameSafe(Piece->GetStaticMesh()) != Expected ||
								Piece->GetComponentScale().X < .85 || FVector::DotProduct(Eye, Piece->GetUpVector()) < .6)
								return Fail(TEXT("Invalid or edge-on flight piece"));
							++MeshSamples;
						}
						else if (Piece->IsVisible() || Piece->GetStaticMesh() || MeshSamples < 3)
							return Fail(TEXT("Missed model or leaked into hit"));
					}
					if (!bRejected && T > .35)
					{
						if (View->Skip() || View->ImpactCount() != Round - 1) return Fail(TEXT("Premature skip"));
						bRejected = true;
					}
					if (T >= 3.05 && (View->ImpactCount() != Round || View->SettlementImpactAge() < 0.f))
						return Fail(TEXT("Missing hit"));
					if (T < 3.28 && View->CanSkipSettlement()) return Fail(TEXT("Early input"));
					if (bFull)
					{
						SampleBeats(T, Round == 5);
						return false;
					}
					if (T < 3.48) return false;
					if (!View->CanSkipSettlement()) return Fail(TEXT("Cannot skip recovery"));
					if (Round == 2) EGPlay::Key(EKeys::SpaceBar);
					else if (Round == 3)
					{
						if (!Gesture.Press(EGPlay::Cell(*W, {3, 1}), Why) || !Gesture.Release(Why)) return Fail(Why);
					}
					else if (!View->Skip()) return Fail(TEXT("Skip API"));
					return Advance(Receipt, .18);
				}
				case Receipt:
				{
					if (Flow.Phase() == EEGRunPhase::Settlement || Flow.Corruption() != After ||
						View->ImpactCount() != Round || Flow.Results().Num() != Round ||
						Flow.Results().Last().RoundId != Ticket ||
						Flow.FinishSettlement(Ticket)) return Fail(TEXT("Receipt/skip did not commit exactly once"));
					if (Flow.Phase() == EEGRunPhase::Reward)
					{
						const auto Offer = W->GetSubsystem<UEGStigmataSubsystem>()->Offer();
						if (Offer.Ids.IsEmpty() || !Flow.Choose(Offer.Ids[0], Offer.Revision)) return Fail(TEXT("Claim"));
					}
					return Advance(Regroup, .32);
				}
				case Regroup:
					if (!Ready() || Menu) return false;
					if (Round < 4)
					{
						if (E.PollutedSlot() >= 0) return Fail(TEXT("Pollution below threshold"));
						return Advance(Fight);
					}
					if (Round == 4)
					{
						if (E.PollutedSlot() != INDEX_NONE || Flow.Corruption() != 80 || !E.Wallet().bShopLocked)
							return Fail(TEXT("Crossing 70 changed locked stock"));
						return Advance(OpenHigh, 2.55);
					}
					if (Flow.Corruption() != 65 || E.PollutedSlot() >= 0 || !E.ShopCard(Slot) ||
						!E.Wallet().bShopLocked || Seed != E.Wallet().Random.GetCurrentSeed() ||
						ChanceSeed != E.Wallet().PollutionRandom.GetCurrentSeed() || Generation != E.Wallet().StockGeneration)
						return Fail(TEXT("Locked offer was not restored"));
					return Advance(Cleanse, 2.55);
				case OpenHigh:
					if (!EGPlay::Click(HUD, TEXT("PressureButton"), Why)) return Fail(Why);
					return Advance(High);
				case High:
					if (!Panel(TEXT("当前"), TEXT("+5%"), TEXT("增援"), TEXT("10%")) ||
						!Text(HUD, TEXT("PressureStore")).Contains(TEXT("污染")))
						return Fail(TEXT("High tier"));
					if (!Series(TEXT("Pressure_High"), Elapsed)) return false;
					if (!EGPlay::Click(HUD, TEXT("Tier5"), Why)) return Fail(Why);
					return Advance(Deep);
				case Deep:
					if (!Panel(TEXT("预览"), TEXT("+7%"), TEXT("增援"), TEXT("20%")) ||
						Flow.Corruption() != 80 || E.PollutedSlot() >= 0) return Fail(TEXT("Maximum risk preview"));
					if (!Series(TEXT("Pressure_Deep"), Elapsed)) return false;
					if (!EGPlay::Click(HUD, TEXT("OpenShop"), Why)) return Fail(Why);
					return Advance(SafeOffer);
				case SafeOffer:
					if (!Shop || !HUD || HUD->PressureOpen() || E.PollutedSlot() >= 0)
						return Fail(TEXT("Locked stock under pressure"));
					if (!Series(TEXT("Shop_Safe"), Elapsed)) return false;
					if (!CheckShop(Shop, E.Wallet().Shop.Num(), INDEX_NONE)) return Fail(TEXT("Clean stock"));
					return Advance(Reroll);
				case Reroll:
					Revision = E.Revision();
					Generation = E.Wallet().StockGeneration;
					ChanceSeed = E.Wallet().PollutionRandom.GetCurrentSeed();
					if (++Rolls > 12 || !Shop || !EGPlay::Click(Shop, TEXT("Reroll"), Why))
						return Fail(TEXT("Refresh ") + Why);
					return Advance(Rolled);
				case Rolled:
					if (!Shop || E.Revision() == Revision || !E.Wallet().bShopLocked ||
						E.Wallet().StockGeneration != Generation + 1 || ChanceSeed == E.Wallet().PollutionRandom.GetCurrentSeed())
						return Fail(TEXT("Missing stock transaction"));
					if (E.PollutedSlot() == INDEX_NONE)
					{
						if (Rolls == 1)
						{
							if (!Deal(Shop, Elapsed)) return false;
							if (!CheckShop(Shop, E.Wallet().Shop.Num(), INDEX_NONE)) return Fail(TEXT("Clean reroll"));
						}
						return Advance(Reroll, .41);
					}
					Slot = E.PollutedSlot();
					Generation = E.Wallet().StockGeneration;
					ChanceSeed = E.Wallet().PollutionRandom.GetCurrentSeed();
					if (Rolls != 7) return Fail(TEXT("Unexpected first successful roll"));
					return Advance(Taint);
				case Taint:
					if (!Shop || !Entry || !HUD || HUD->PressureOpen()) return Fail(TEXT("Shop remained covered"));
					if (!Series(TEXT("Shop_Tainted"), Elapsed)) return false;
					if (!CheckShop(Shop, E.Wallet().Shop.Num(), Slot)) return Fail(TEXT("Pollution paint"));
					Gold = E.Wallet().Gold;
					Seed = E.Wallet().Random.GetCurrentSeed();
					Owned = E.Party().Records.Num();
					Revision = E.Revision();
					if (!EGPlay::Click(Entry, Why)) return Fail(Why);
					return Advance(Press, .48);
				case Press:
					if (!Unchanged()) return Fail(TEXT("Purchased pollution"));
					if (!Gesture.Begin(Entry, Why)) return Fail(Why);
					return Advance(Inspect);
				case Inspect:
					if (!Entry || !Unchanged()) return Fail(TEXT("Invalid polluted offer"));
					if (Elapsed >= .1 && (!Entry->GetWidgetFromName(TEXT("OfferTip")) ||
						!Entry->GetWidgetFromName(TEXT("OfferTip"))->IsVisible()))
						return Fail(TEXT("Locked slot did not explain its state"));
					if (!Series(TEXT("Shop_Hover"), Elapsed)) return false;
					if (!Text(Entry, TEXT("OfferSummary")).Contains(TEXT("10%")) ||
						!Text(Entry, TEXT("OfferSummary")).Contains(TEXT("70 点")) ||
						!Text(Entry, TEXT("OfferSummary")).Contains(TEXT("锁店保留")))
						return Fail(TEXT("Hover lacks the active risk or cleanse conditions"));
					if (!Gesture.Move(EGPlay::Cell(*W, {3, 1}), Why)) return Fail(Why);
					return Advance(Release, .19);
				case Release:
					if (!Unchanged() || !Gesture.Release(Why)) return Fail(TEXT("Polluted card stolen ") + Why);
					return Advance(Verify, .18);
				case Verify:
					if (!Unchanged()) return Fail(TEXT("Drag polluted card onto board"));
					return Advance(Close);
				case Cleanse:
					if (!EGPlay::Click(HUD, TEXT("OpenShop"), Why)) return Fail(Why);
					return Advance(Returned);
				case Returned:
					if (!Series(TEXT("Shop_Clean"), Elapsed)) return false;
					if (!Entry || !CheckShop(Shop, E.Wallet().Shop.Num(), INDEX_NONE))
						return Fail(TEXT("Crop or decoration leaked after cleanse"));
					if (!E.ShopCard(Slot)) return Fail(TEXT("Missing original offer"));
					Gold = E.Wallet().Gold - E.ShopCard(Slot)->Cost;
					if (!EGPlay::Click(Entry, Why)) return Fail(Why);
					return Advance(Purchased);
				case Purchased:
				{
					if (!Entry || E.ShopCard(Slot) || Gold != E.Wallet().Gold || Generation != E.Wallet().StockGeneration ||
						ChanceSeed != E.Wallet().PollutionRandom.GetCurrentSeed() ||
						Seed != E.Wallet().Random.GetCurrentSeed()) return Fail(TEXT("Restored offer transaction"));
					auto* Stamp = Cast<UImage>(Entry->GetWidgetFromName(TEXT("BoughtCrest")));
					if (!Stamp || !Entry->GetWidgetFromName(TEXT("Sold"))->IsVisible() ||
						Entry->GetWidgetFromName(TEXT("Face"))->IsVisible() ||
						Text(Entry, TEXT("Bought")) != TEXT("已购入") ||
						GetNameSafe(Stamp->GetBrush().GetResourceObject()) != TEXT("T_UI_CardBack_FireMoth_v3"))
						return Fail(TEXT("Missing moth back after buying"));
					if (!Series(TEXT("Shop_Sold"), Elapsed)) return false;
					return Advance(SaveComplete);
				}
				case SaveComplete:
					// The last PNGs still encode on workers. Never stall the prep clock for disk IO.
					if (!bSaved) return false;
					Test->AddInfo(FString::Printf(TEXT("SHOWDOWN=checked captures=%d receipts=%d slot=%d pressure=50-80-65 rolls=%d"),
												  Count, Flow.Results().Num(), Slot, Rolls));
					return true;
			}
			return Fail(TEXT("Invalid state"));
		}

	private:
		static FString Text(UUserWidget* Widget, FName Key)
		{
			auto* Field = Cast<UTextBlock>(Widget->GetWidgetFromName(Key));
			return Field ? Field->GetText().ToString() : FString();
		}

		static bool CheckShop(UEGShopDrawer* Shop, int32 Slots, int32 Expected)
		{
			for (int32 Index = 0; Index < Slots; ++Index)
			{
				auto* Item = EGPlay::Offer(Shop, Index);
				if (!Item) return false;
				auto* TaintPanel = Item->GetWidgetFromName(TEXT("Taint"));
				auto* Art = Cast<UImage>(Item->GetWidgetFromName(TEXT("Artwork")));
				auto* Figure = Cast<UImage>(Item->GetWidgetFromName(TEXT("TaintFigure")));
				auto* Back = Cast<UImage>(Item->GetWidgetFromName(TEXT("DealBack")));
				const bool bPolluted = Expected == Index;
				if (!Art || !TaintPanel || TaintPanel->IsVisible() != bPolluted ||
					!Art->GetBrush().GetResourceObject() || static_cast<FBox2f>(Art->GetBrush().GetUVRegion()).bIsValid ||
					!Figure || static_cast<FBox2f>(Figure->GetBrush().GetUVRegion()).bIsValid ||
					!Back || Back->IsVisible() || GetNameSafe(Back->GetBrush().GetResourceObject()) != TEXT("T_UI_CardBack_FireMoth_v3") ||
					(!bPolluted && (Figure->GetBrush().GetResourceObject() ||
					  GetNameSafe(Art->GetBrush().GetResourceObject()) == TEXT("T_UI_CardBack_FireMoth_v3")))) return false;
				if (bPolluted && (!Item->GetWidgetFromName(TEXT("TaintPadlock")) ||
					!Item->GetWidgetFromName(TEXT("TaintPadlock"))->IsVisible() ||
					!Item->GetWidgetFromName(TEXT("TaintRim")) || !Item->GetWidgetFromName(TEXT("TaintRim"))->IsVisible()))
					return false;
				if (bPolluted && (GetNameSafe(Art->GetBrush().GetResourceObject()) != TEXT("T_UI_CardBack_FireMoth_v3") ||
					!Figure->IsVisible() || GetNameSafe(Figure->GetBrush().GetResourceObject()) != TEXT("T_Card_Corruption_Chibi") ||
					Text(Item, TEXT("CardName")) != TEXT("侵蚀之律者"))) return false;
			}
			return true;
		}

		bool Deal(UEGShopDrawer* Shop, double Seconds)
		{
			static constexpr double Times[] = {.012, .078, .143, .217, .47};
			// Keep the last interaction unchanged until Slate presents its sample.
			if (Frame == UE_ARRAY_COUNT(Times)) return true;
			if (Seconds < Times[Frame]) return false;
			if (!Frame)
			{
				auto* First = EGPlay::Offer(Shop, 0);
				auto* Back = First ? Cast<UImage>(First->GetWidgetFromName(TEXT("DealBack"))) : nullptr;
				if (!Back || !Back->IsVisible() ||
					GetNameSafe(Back->GetBrush().GetResourceObject()) != TEXT("T_UI_CardBack_FireMoth_v3"))
					Test->AddError(TEXT("Missing back during refresh"));
			}
			Save(TEXT("Shop_Missed"), Frame, Seconds);
			++Frame;
			return false;
		}

		bool Series(const TCHAR* Group, double Seconds)
		{
			static constexpr double Times[] = {.04, .15, .30, .60, .98};
			// Keep the last interaction unchanged until Slate presents its sample.
			if (Frame == UE_ARRAY_COUNT(Times)) return true;
			if (Seconds < Times[Frame]) return false;
			Save(Group, Frame, Seconds);
			++Frame;
			return false;
		}

		void SampleBeats(double Seconds, bool bWin)
		{
			static constexpr double Times[] = {.10, .26, .43, .60, .79, .98, 1.23, 1.55, 1.81, 1.99,
				2.12, 2.27, 2.44, 2.61, 2.78, 2.92, 3.04, 3.22, 3.48, 3.92, 4.20, 4.42, 4.64, 4.87, 5.07};
			static const TCHAR* Beats[] = {TEXT("Hold"), TEXT("Challenge"), TEXT("Flight"), TEXT("Hit"), TEXT("Recover")};
			if (Frame >= UE_ARRAY_COUNT(Times) || Seconds < Times[Frame]) return;
			const FString Group = FString(bWin ? TEXT("Victory_") : TEXT("Defeat_")) + Beats[Frame / 5];
			Save(*Group, Frame % 5, Seconds);
			++Frame;
		}

		void Save(const TCHAR* Group, int32 Index, double Seconds)
		{
			const FString Name = FString::Printf(TEXT("%s_%02d"), Group, Index + 1);
			Captures.CaptureNext(Name);
			Test->AddInfo(FString::Printf(TEXT("showdown %s t=%.4f"), *Name, Seconds));
			++Count;
		}

		bool Fail(const FString& Reason)
		{
			Gesture.Cancel();
			Test->AddError(FString::Printf(TEXT("Showdown state=%d round=%d frame=%d: %s"), Step, Round, Frame, *Reason));
			EGPlay::Picture(TEXT("Failure"));
			return true;
		}

		enum EState
		{
			Title, First, Open, Current, Preview, Low, Store, Lock, Close, Fight, Finish, Watch, Receipt,
			Regroup, OpenHigh, High, Deep, SafeOffer, Reroll, Rolled, Taint, Press, Inspect, Release, Verify,
			Cleanse, Returned, Purchased, SaveComplete
		};
		EState Step = Title;
		FAutomationTestBase* Test;
		EGPlay::FWindowCaptures Captures;
		EGPlay::FGesture Gesture;
		FGuid Ticket;
		double Start = FPlatformTime::Seconds(), Since = 0.;
		uint64 Frames = 0;
		int64 Revision = 0;
		int32 MeshSamples = 0;
		int32 Frame = 0, Count = 0, Slot = INDEX_NONE, Round = 0, Before = 0, After = 0;
		int32 Gold = 0, Seed = 0, Owned = 0, Rolls = 0, ChanceSeed = 0;
		uint32 Generation = 0;
		bool bRejected = false;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGShowdownPIE, "ElyGambit.Integration.FullFlow.Showdown",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FEGShowdownPIE::RunTest(const FString&)
{
	if (!GEditor || !GUnrealEd || GEditor->PlayWorld || !FApp::CanEverRender()) return false;
	ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(EGGameData::BoardMapName().ToString()));
	ADD_LATENT_AUTOMATION_COMMAND(FEGStartInWindow());
	ADD_LATENT_AUTOMATION_COMMAND(FShowdownSequence(this));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}
#endif
