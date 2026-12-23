#if WITH_DEV_AUTOMATION_TESTS
#include "EGUIPlay.h"
#include "Tests/EGAbilityFixture.h"
#include "Board/EGChessBoard.h"
#include "Components/Image.h"
#include "EGGameConfigDataAsset.h"
#include "Game/EGChessPlayerController.h"
#include "Layout/EGRootLayoutWidget.h"
#include "Layout/EGViewModelSubsystem.h"
#include "Presentation/EGPresentationWorldSubsystem.h"
#include "Screens/EGBoardScreens.h"
#include "Screens/EGInfoScreens.h"

namespace
{
	class FEGSignetSequence final : public IAutomationLatentCommand
	{
	public:
		explicit FEGSignetSequence(FAutomationTestBase* Owner) : Test(Owner) {}
		virtual bool Update() override
		{
			const double Now = FPlatformTime::Seconds();
			if (Now - Started > 480.)
			{
				return Fail(TEXT("Timeout"));
			}
			auto* W = GEditor ? GEditor->PlayWorld.Get() : nullptr;
			if (!W || !W->HasBegunPlay() || W->bIsTearingDown || Now < Ready || GFrameCounter < NextFrame || FScreenshotRequest::IsScreenshotRequested())
			{
				return false;
			}
			auto* UI = W->GetSubsystem<UEGViewModelSubsystem>();
			auto* Root = UI->Layout();
			auto* View = W->GetSubsystem<UEGPresentationWorldSubsystem>();
			auto* Board = W->GetSubsystem<UEGBoardNavigationSubsystem>()->Board();
			if (!Root || !View || !Board || !UI->Player())
			{
				return false;
			}
			auto& Flow = UI->Director();
			auto& E = UI->Economy();
			auto& Combat = UI->Battle();
			auto* HUD = Cast<UEGBoardHUD>(Root->Active(EGTags::UILayerGame));
			auto* Menu = Root->Active(EGTags::UILayerGameMenu);
			auto* Shop = Cast<UEGShopDrawer>(Menu);
			auto* Hero = E.Unit(Lead);
			auto* Foe = Hero && Combat.Running() ? Combat.Nearest(*Hero, EEGTeam::Enemies) : nullptr;
			if (Step >= 16 && (!Hero || !Foe || View->HasPendingEffects()))
			{
				return Fail(FString::Printf(TEXT("Actor=%d enemy=%d pending=%d elapsed=%.2f"),
					Hero!=nullptr, Foe!=nullptr, View->HasPendingEffects(), Combat.Elapsed()));
			}
			FString Why;
			double Delay = .32;
			const FIntPoint Center(3, 2);
			auto Hit = [](AEGChessUnit& From, AEGChessUnit& To)
			{
				FEGDamageRequest Request(EGTags::DamageTypeBasic, 0.f, 5.f);
				Request.bIgnoreDefense = true;
				return FEGCombatEffects::Damage(From, To, Request);
			};
			switch (Step)
			{
				case 0:
					if (!UI->IsAtTitle() || !Menu || !Menu->GetCachedGeometry().GetLocalSize().X) return false;
					if (!EGPlay::Click(Menu, TEXT("OpeningStart"), Why)) return Fail(Why);
					break;
				case 1:
					if (!HUD || !Flow.CanEditBoard() || Root->Active(EGTags::UILayerOverlay) ||
						!HUD->GetCachedGeometry().GetLocalSize().X) return false;
					if (!Flow.SeedSignetPIE()) return Fail(TEXT("Scenario setup"));
					for (int32 J=0; J<3; ++J)
					{
						const auto Id = E.Party().Records[J].Id;
						if (J==1) Lead = Id;
						if (J==2) Caster = Id;
						auto Order = E.NewOrder(EEGOrder::Deploy, Id);
						Order.Cell = FIntPoint(1+J*2, 2);
						if (E.Execute(Order) != EEGOrderResult::Success) return Fail(TEXT("Deploy"));
					}
					Delay = .85;
					break;
				case 2:
					if (UI->Model<UEGEconomyViewModel>()->Revision() != E.Revision()) return false;
					[[fallthrough]];
				case 4:
				case 6:
					UI->Player()->OnInspect.Broadcast(E.Unit(E.Party().Records[(Step-2)/2].Id));
					break;
				case 3:
				case 5:
				case 7:
					if (!Cast<UEGUnitInspector>(Menu)) return Fail(TEXT("No inspector"));
					EGPlay::Picture(Step == 3 ? TEXT("Inspector_Pardo") : Step == 5 ? TEXT("Inspector_Sakura") : TEXT("Inspector_Aponia"));
					break;
				case 8:
					UI->Back();
					break;
				case 9:
					if (!EGPlay::Click(HUD, TEXT("OpenShop"), Why)) return Fail(Why);
					break;
				case 10:
					if (!Shop || !Gesture.Begin(EGPlay::Offer(Shop,1), Why)) return Fail(Why);
					break;
				case 11:
					if (!Gesture.Move(EGPlay::Cell(*W, Center), Why)) return Fail(Why);
					break;
				case 12:
					if (!UI->Player()->IsDragging() || Board->PlanningVisible() || View->ActiveMerge()!=Hero || View->ActivePreview())
						return Fail(FString::Printf(TEXT("Merge focus: drag=%d grid=%d target=%d ghost=%d revision=%lld/%lld"),
							UI->Player()->IsDragging(), Board->PlanningVisible(), View->ActiveMerge()==Hero, View->ActivePreview()!=nullptr,
							UI->Model<UEGEconomyViewModel>()->Revision(), E.Revision()));
					{
						const auto* Drag = Cast<UEGDragFeedback>(Root->Active(EGTags::UILayerOverlay));
						if (!HUD || !Drag || !Drag->MergePill || !Drag->MergePill->IsVisible())
						{
							return Fail(TEXT("Missing visible merge hint"));
						}
						const auto Meter = HUD->MeterBoundsIn(Lead, *Drag);
						const auto& Pill = Drag->MergePill->GetCachedGeometry();
						const auto& Surface = Drag->GetCachedGeometry();
						const FBox2D Hint(Surface.AbsoluteToLocal(Pill.LocalToAbsolute(FVector2D::ZeroVector)),
										  Surface.AbsoluteToLocal(Pill.LocalToAbsolute(Pill.GetLocalSize())));
						const double Gap = Meter.Min.Y - Hint.Max.Y;
						const double Offset = FMath::Abs(Meter.GetCenter().X - Hint.GetCenter().X);
						Test->AddInfo(FString::Printf(TEXT("MERGE_HINT=gap %.1f offset %.1f"), Gap, Offset));
						if (!Meter.bIsValid || Hint.GetArea() <= 0. || Gap < 4. || Gap > 40. ||
							Offset > Meter.GetSize().X * .5 || Hint.Min.Y < 0.)
						{
							return Fail(TEXT("Merge hint must sit above the target gauge"));
						}
					}
					EGPlay::Picture(TEXT("MergeFocus"));
					break;
				case 13:
					Before = E.Wallet().Gold;
					if (!Gesture.Release(Why)) return Fail(Why);
					break;
				case 14:
					if (View->ActiveMerge() || E.Wallet().Gold >= Before || !Hero || Hero->Spec().Level != 6)
						return Fail(TEXT("Merge did not settle or release the visual"));
					UI->Back();
					break;
				case 15:
					if (View->HasPendingEffects()) return false;
					if (View->WarmSignetCount() != 20 || !Flow.BeginCombat() || Flow.Phase() != EEGRunPhase::Combat)
						return Fail(TEXT("Missing warmed signets or combat rejected"));
					for (AEGChessUnit* U : Combat.Units()) U->Brain()->Stop();
					Delay = .22;
					break;
				case 16:
					if (!Hero->GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateRewardShield)) return Fail(TEXT("No shield"));
					EGPlay::Picture(TEXT("DuskStreet"));
					break;
				case 17:
					if (!Hit(*Foe,*Hero).bEvaded) return Fail(TEXT("No evade"));
					Delay = .32;
					break;
				case 18:
					EGPlay::Picture(TEXT("Setsuna"));
					break;
				case 19:
					FEGCombatEffects::Shield(*Foe, *Foe, 3000.f, 20.f);
					for (int32 J=0; J<6; ++J) Hit(*Hero,*Foe);
					Delay = .5;
					break;
				case 20:
					if (!Combat.RewardResults().FindRef(TEXT("Wisdom")).Triggers) return Fail(TEXT("No lotus"));
					EGPlay::Picture(TEXT("Wisdom"));
					break;
				case 21:
					if (Combat.Elapsed() < 4.15f) return false;
					if (!Hero->GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateRewardInfinityStack)) return Fail(TEXT("No stack"));
					EGPlay::Picture(TEXT("Infinity"));
					break;
				case 22:
					if (!EGPlay::Click(HUD, TEXT("OpenShop"), Why)) return Fail(Why);
					break;
				case 23:
					if (!Shop || !Flow.CanTradeShop() || Flow.CanEditBoard()) return Fail(TEXT("Combat trading not enabled"));
					EGPlay::Picture(TEXT("Commerce"));
					break;
				case 24:
					Before = E.Wallet().Gold;
					if (!EGPlay::Click(EGPlay::Offer(Shop,0), Why)) return Fail(Why);
					break;
				case 25:
					if (E.Wallet().Gold >= Before || E.Party().HandCount()!=1 || E.ShopCard(0)) return Fail(TEXT("No combat purchase"));
					EGPlay::Picture(TEXT("Purchased"));
					break;
				case 26:
					UI->Back();
					break;
				case 27:
					if (!FEGAbilityFixture::Start(*E.Unit(Caster))) return Fail(TEXT("Ultimate activation"));
					break;
				case 28:
					if (!E.Unit(Caster)->GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateRewardCharge))
					{
						if (Combat.Elapsed() > 18.f) return Fail(TEXT("No gears"));
						return false;
					}
					EGPlay::Picture(TEXT("Helix"));
					break;
				case 29:
					Hit(*E.Unit(Caster),*Foe);
					Delay = .18;
					break;
				case 30:
					if (!Combat.RewardResults().FindRef(TEXT("Helix")).Triggers) return Fail(TEXT("No discharge"));
					EGPlay::Picture(TEXT("HelixShot"));
					break;
				default:
					Test->AddInfo(TEXT("SIGNETS=checked merge, shop, 3 portraits, 5 combat procs"));
					return true;
			}
			Ready = Now + Delay;
			NextFrame = GFrameCounter + 4;
			++Step;
			return false;
		}
	private:
		bool Fail(const FString& Why)
		{
			Gesture.Cancel();
			EGPlay::Picture(TEXT("Failure"));
			Test->AddError(FString::Printf(TEXT("Signet step %d: %s"), Step, *Why));
			return true;
		}
		FAutomationTestBase* Test;
		double Started = FPlatformTime::Seconds(), Ready = 0.;
		uint64 NextFrame = 0;
		FGuid Lead, Caster;
		int32 Step = 0, Before = 0;
		EGPlay::FGesture Gesture;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGSignetsPIE, "ElyGambit.Integration.FullFlow.Signets",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FEGSignetsPIE::RunTest(const FString&)
{
	if (!GEditor || !GUnrealEd || GEditor->PlayWorld || !FApp::CanEverRender()) return false;
	ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(EGGameData::BoardMapName().ToString()));
	ADD_LATENT_AUTOMATION_COMMAND(FEGStartInWindow());
	ADD_LATENT_AUTOMATION_COMMAND(FEGSignetSequence(this));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}
#endif
