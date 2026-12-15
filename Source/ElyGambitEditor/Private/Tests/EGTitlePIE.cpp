#if WITH_DEV_AUTOMATION_TESTS
#include "EGUIPlay.h"

#include "CommonGameViewportClient.h"
#include "CommonInputSettings.h"
#include "Components/TextBlock.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "ICommonInputModule.h"
#include "Input/CommonUIActionRouterBase.h"
#include "Input/UIActionBindingHandle.h"
#include "EGGameConfigDataAsset.h"
#include "EGGameplayTags.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Board/EGBoardNavigationSubsystem.h"
#include "Board/EGChessBoard.h"
#include "Layout/EGRootLayoutWidget.h"
#include "Layout/EGScreen.h"
#include "Layout/EGViewModelSubsystem.h"
#include "Misc/App.h"
#include "Run/EGRunDirectorSubsystem.h"
#include "Screens/EGMenuScreens.h"
#include "ViewModels/EGMenuViewModels.h"
#include "Widgets/CommonActivatableWidgetContainer.h"

namespace
{
	class FEGTitleInteraction final : public IAutomationLatentCommand
	{
	public:
		explicit FEGTitleInteraction(FAutomationTestBase* InTest) : Test(InTest), Start(FPlatformTime::Seconds()) {}
		virtual bool Update() override
		{
			const double Now = FPlatformTime::Seconds();
			if (Now - Start > 210.)
			{
				return Fail(FString::Printf(TEXT("Title did not reach step %d"), Step));
			}
			auto* World = GEditor ? GEditor->PlayWorld.Get() : nullptr;
			if (Step && (!World || World->bIsTearingDown))
			{
				return Fail(TEXT("PIE closed before the interaction ended"));
			}
			if (!World || !World->HasBegunPlay() || World->bIsTearingDown)
			{
				return false;
			}
			auto* Session = World->GetSubsystem<UEGViewModelSubsystem>();
			auto* Root = Session ? Session->Layout() : nullptr;
			if (!Root || !Session->Scene())
			{
				return false;
			}
			if (Step < 10 && !Session->IsAtTitle())
			{
				return false;
			}
			if (!Ready)
			{
				Ready = Now + .9;
			}
			if (Now < Ready || FScreenshotRequest::IsScreenshotRequested())
			{
				return false;
			}
			auto* Menu = Cast<UEGMainMenu>(Root->Active(EGTags::UILayerGameMenu));
			auto* Modal = Root->Active(EGTags::UILayerModal);
			if (Step < 10 && (!Menu || World->IsPaused() || Session->Director().Phase() != EEGRunPhase::Inactive))
			{
				return Fail(TEXT("Menu vanished or a run started before confirmation"));
			}
			FString Why;
			switch (Step)
			{
				case 0:
					for (const auto Tag : TArray<FGameplayTag>{EGTags::UILayerGame, EGTags::UILayerGameMenu,
															   EGTags::UILayerModal, EGTags::UILayerOverlay})
					{
						if (!Root->Stack(Tag))
						{
							return Fail(TEXT("A CommonUI stack is not bound"));
						}
					}
					if (Root->Active(EGTags::UILayerGame) || Modal || Root->Active(EGTags::UILayerOverlay))
					{
						return Fail(TEXT("Unexpected overlay or second page over the original title"));
					}
					EGPlay::Picture(TEXT("Title"));
					break;
				case 1:
					if (!EGPlay::Click(Menu, TEXT("OpeningSettings"), Why))
					{
						return Fail(Why);
					}
					break;
				case 2:
				{
					if (!Cast<UEGSettingsModal>(Modal))
					{
						return Fail(TEXT("Settings did not activate"));
					}
					const auto* Version = Cast<UTextBlock>(Modal->GetWidgetFromName(TEXT("ActiveVersion")));
					const auto* VM = Session->Model<UEGLivePatchViewModel>();
					if (!Version || !VM || VM->Version.IsEmpty() || !VM->Version.EqualTo(Version->GetText()))
					{
						return Fail(TEXT("Failed to bind the game-instance patch model to the settings label"));
					}
					EGPlay::Picture(TEXT("Settings"));
					break;
				}
				case 3:
					if (!EGPlay::Click(Modal, TEXT("OpenUpdates"), Why))
					{
						return Fail(Why);
					}
					break;
				case 4:
					if (!Cast<UEGLivePatchModal>(Modal) || Root->Stack(EGTags::UILayerModal)->GetNumWidgets() != 2)
					{
						return Fail(TEXT("LivePatch must open above settings"));
					}
					EGPlay::Picture(TEXT("LivePatch"));
					break;
				case 5:
					if (!EGPlay::Click(Modal, TEXT("CheckNow"), Why))
					{
						return Fail(Why);
					}
					break;
				case 6:
				{
					auto* User = World->GetFirstLocalPlayerFromController();
					auto* Router = ULocalPlayer::GetSubsystem<UCommonUIActionRouterBase>(User);
					auto* Mapping = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(User);
					auto* Back = ICommonInputModule::GetSettings().GetEnhancedInputBackAction();
					if (!Cast<UCommonGameViewportClient>(World->GetGameViewport()) || !Router || !Mapping || !Back)
					{
						return Fail(FString::Printf(
							TEXT("Expected CommonUI GameViewport, router, mappings and Back. Found %s %s %s %s"),
							*GetNameSafe(World->GetGameViewport()->GetClass()), *GetNameSafe(Router),
							*GetNameSafe(Mapping), *GetNameSafe(Back)));
					}
					if (!Mapping->QueryKeysMappedToAction(Back).Contains(EKeys::Escape))
					{
						return Fail(TEXT("Default Back was not mapped to Escape for this local player"));
					}
					FString Actions;
					bool bRegistered = false;
					for (const auto& Binding : Router->GatherActiveBindings())
					{
						Actions += Binding.GetActionName().ToString() + TEXT(" on ") +
								   GetNameSafe(Binding.GetBoundWidget()) + TEXT(" ");
						bRegistered |= Binding.GetBoundWidget() == Modal;
					}
					Test->AddInfo(TEXT("Active UI actions: ") + Actions);
					if (!bRegistered)
					{
						return Fail(TEXT("Modal did not register Back with CommonUI"));
					}
					if (!EGPlay::Key(EKeys::Escape))
					{
						return Fail(TEXT("CommonUI did not receive Back"));
					}
					break;
				}
				case 7:
					if (!Cast<UEGSettingsModal>(Modal) || Root->Stack(EGTags::UILayerModal)->GetNumWidgets() != 1)
					{
						return Fail(FString::Printf(TEXT("Back should reveal settings exactly once. Top %s, size %d"),
													*GetNameSafe(Modal),
													Root->Stack(EGTags::UILayerModal)->GetNumWidgets()));
					}
					if (!EGPlay::Click(Modal, TEXT("CloseSettings"), Why))
					{
						return Fail(Why);
					}
					break;
				case 8:
					if (Modal || Root->Active(EGTags::UILayerOverlay))
					{
						return Fail(TEXT("Settings still intercepting the title"));
					}
					EGPlay::Picture(TEXT("Restored"));
					break;
				case 9:
					if (!EGPlay::Click(Menu, TEXT("OpeningStart"), Why))
					{
						return Fail(Why);
					}
					break;
				case 10:
					if (Session->Scene()->State() == EEGSceneState::Loading)
					{
						if (!bLoading)
						{
							EGPlay::Picture(TEXT("Loading"));
							bLoading = true;
						}
						return false;
					}
					if (Session->Scene()->State() != EEGSceneState::Opening || !Session->Director().RunId().IsValid() ||
						Root->Active(EGTags::UILayerGameMenu))
					{
						return Fail(TEXT("The real start button did not hand control to the orbit"));
					}
					OrbitStart = World->GetTimeSeconds();
					if (!ReadRadius(*World, DepartureRadius) || DepartureRadius <= 0.)
					{
						return Fail(TEXT("Missing opening camera or board"));
					}
					EGPlay::Picture(TEXT("Orbit"));
					break;
				case 11:
				{
					// The title frame alone cannot catch a camera intersecting the colonnade.
					// Inspect the actual player view through the sweep and the return to play.
					const double Elapsed = World->GetTimeSeconds() - OrbitStart;
					if (Session->Scene()->State() == EEGSceneState::Opening)
					{
						if (Sample < 11 && Elapsed >= Sample + .5)
						{
							double Radius = 0.;
							if (!ReadRadius(*World, Radius))
							{
								return Fail(TEXT("Lost the player camera during the orbit"));
							}
							if (Sample >= 3 && Sample <= 9 && Radius > DepartureRadius * .5)
							{
								return Fail(TEXT("The middle of the orbit crossed the courtyard colonnade"));
							}
							Test->AddInfo(FString::Printf(TEXT("Orbit elapsed=%.2f radius=%.1f"), Elapsed, Radius));
							EGPlay::Picture(FString::Printf(TEXT("Orbit_%02d"), Sample));
							++Sample;
						}
						return false;
					}
					if (Sample != 11 || Session->Scene()->State() != EEGSceneState::Board ||
						Session->Director().Phase() != EEGRunPhase::Preparation)
					{
						return Fail(TEXT("Opening did not complete the orbit and arrive at preparation"));
					}
					EGPlay::Picture(TEXT("Landing"));
					break;
				}
				default:
					Test->AddInfo(
						TEXT("TITLE=checked original, settings, patch, Escape, start, orbit, clearance, landing"));
					return true;
			}
			++Step;
			Ready = Now + .34;
			return false;
		}

	private:
		static bool ReadRadius(UWorld& World, double& Radius)
		{
			auto* Navigation = World.GetSubsystem<UEGBoardNavigationSubsystem>();
			const auto* Board = Navigation ? Navigation->Board() : nullptr;
			auto* Player = World.GetFirstPlayerController();
			if (!Player || !Board)
			{
				return false;
			}
			FVector Eye;
			FRotator Look;
			Player->GetPlayerViewPoint(Eye, Look);
			Radius = FVector::Dist2D(Eye, Board->GetActorLocation());
			return FMath::IsFinite(Radius);
		}
		bool Fail(const FString& Why)
		{
			EGPlay::Picture(TEXT("FailedTitle"));
			Test->AddError(FString::Printf(TEXT("Step %d. %s"), Step, *Why));
			return true;
		}
		FAutomationTestBase* Test;
		int32 Step = 0;
		int32 Sample = 0;
		double OrbitStart = 0.;
		double DepartureRadius = 0.;
		double Start;
		double Ready = 0.;
		bool bLoading = false;
	};
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGTitlePIE, "ElyGambit.Integration.FullFlow.Title",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FEGTitlePIE::RunTest(const FString&)
{
	if (!GEditor || !GUnrealEd || GEditor->PlayWorld || !FApp::CanEverRender())
	{
		AddError(TEXT("A graphical editor and idle PIE are required"));
		return false;
	}
	ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(EGGameData::BoardMapName().ToString()));
	ADD_LATENT_AUTOMATION_COMMAND(FEGStartInWindow());
	ADD_LATENT_AUTOMATION_COMMAND(FEGTitleInteraction(this));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}
#endif
