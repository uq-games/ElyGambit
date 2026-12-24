#if WITH_DEV_AUTOMATION_TESTS
#include "EGUIPlay.h"

#include "EGGameConfigDataAsset.h"
#include "EGGameplayTags.h"
#include "EGLivePatchProvider.h"
#include "Engine/Texture2D.h"
#include "Layout/EGRootLayoutWidget.h"
#include "Layout/EGViewModelSubsystem.h"
#include "Misc/FileHelper.h"
#include "Run/EGEconomySubsystem.h"
#include "Run/EGRunDirectorSubsystem.h"
#include "Screens/EGBoardScreens.h"
#include "Screens/EGMenuScreens.h"

namespace
{
	// A real loopback publisher owns the HTTP responses. No test code writes the client's active state.
	class FTitlePatchFlow final : public IAutomationLatentCommand
	{
	public:
		FTitlePatchFlow(FAutomationTestBase* InTest, FString InOutput, bool bInOffline)
			: Test(InTest), Output(MoveTemp(InOutput)), bOffline(bInOffline) {}

		virtual bool Update() override
		{
			const double Now = FPlatformTime::Seconds();
			if (Now - Last > 100.)
			{
				return Fail(TEXT("Timed out waiting for scene, release or input"));
			}
			auto* World = GEditor ? GEditor->PlayWorld.Get() : nullptr;
			if (!World || !World->HasBegunPlay() || World->bIsTearingDown || Now < Last + .45 ||
				GFrameCounter < Frame + 4 || FScreenshotRequest::IsScreenshotRequested())
			{
				return false;
			}
			auto* UI = World->GetSubsystem<UEGViewModelSubsystem>();
			auto* Layout = UI ? UI->Layout() : nullptr;
			auto* Provider = UI ? UI->Patch() : nullptr;
			auto* Economy = World->GetSubsystem<UEGEconomySubsystem>();
			if (!Provider || !Layout || !Economy)
			{
				return false;
			}
			auto* Menu = Cast<UEGMainMenu>(Layout->Active(EGTags::UILayerGameMenu));
			auto* Modal = Layout->Active(EGTags::UILayerModal);
			auto* Game = Cast<UEGBoardHUD>(Layout->Active(EGTags::UILayerGame));
			const auto Status = Provider->ReadPatchStatus();
			const bool bOnBoard = Game && UI->Director().Phase() == EEGRunPhase::Preparation;
			const int32 Gold = Economy->Wallet().Gold;
			FString Why;
			auto Advance = [&]()
			{
				Test->AddInfo(FString::Printf(TEXT("Preview step %d  active=%d  pending=%d  wallet=%d  picture=%d"),
					Step, Status.Active.Revision, Status.Pending ? Status.Pending->Revision : 0, Gold, Status.TitlePicture.IsValid()));
				++Step;
				Last = FPlatformTime::Seconds();
				Frame = GFrameCounter;
				return false;
			};
			auto Signal = [&](const TCHAR* Name)
			{
				return FFileHelper::SaveStringToFile(TEXT("ready"), *(Output / Name))
					? Advance() : Fail(TEXT("Could not signal publisher"));
			};
			auto Click = [&](UUserWidget* Screen, FName Button)
			{
				return EGPlay::Click(Screen, Button, Why) ? Advance() : Fail(Why);
			};
			if (bOffline)
			{
				if (!Menu || !UI->IsAtTitle() || Status.State == EEGManifestState::Polling) return false;
				if (!Status.TitlePicture.IsValid() || Status.Active.Revision != 4 ||
					Status.Active.StartingGold.Get(-1) != 8 || Status.Pending)
					return Fail(TEXT("Previously confirmed picture and rules did not survive offline restart"));
				EGPlay::Picture(TEXT("Offline"));
				Test->AddInfo(TEXT("PREVIEW=offline title and gold restored together"));
				return true;
			}
			switch (Step)
			{
				case 0:
					if (!Menu || !UI->IsAtTitle() || Status.State == EEGManifestState::Polling) return false;
					if (Status.TitlePicture.IsValid() || Status.Active.Revision || Status.Pending || Modal)
						return Fail(TEXT("Not a fresh preview profile"));
					EGPlay::Picture(TEXT("Courtyard"));
					return Advance();
				case 1:
				case 10:
					if (!Menu || Modal) return false;
					return Click(Menu, TEXT("OpeningStart"));
				case 2:
				case 11:
					if (!bOnBoard || UI->Director().Stage() != 1) return false;
					if (Gold != (Step == 2 ? 6 : 8)) return Fail(TEXT("Wrong actual opening wallet"));
					EGPlay::Picture(Step == 2 ? TEXT("Board6") : TEXT("Board8"));
					return Signal(Step == 2 ? TEXT("broken.ready") : TEXT("reuse.ready"));
				case 3:
					if (Status.State != EEGManifestState::Rejected) return false;
					if (Status.Active.Revision || Status.Pending || Status.TitlePicture.IsValid() || Gold != 6)
						return Fail(TEXT("A corrupt image affected the offer or wallet"));
					return Signal(TEXT("repair.ready"));
				case 4:
				case 12:
					if (!Status.Pending || Status.State == EEGManifestState::Polling) return false;
					if (!bOnBoard || !Status.OfferedPicture.IsValid() || Status.bCanConfirm ||
						Status.Pending->Revision != (Step == 4 ? 1 : 2) || Status.Active.Revision != (Step == 4 ? 0 : 1) ||
						Gold != (Step == 4 ? 6 : 8) || Provider->ConfirmManifest(Status.Pending->Revision) ||
						Provider->CaptureRunConfig().Revision != Status.Active.Revision)
						return Fail(TEXT("Mid-run stage was not isolated"));
					return Click(Game, TEXT("PauseGame"));
				case 5:
				case 13:
					if (!Cast<UEGPauseMenu>(Modal) || !World->IsPaused()) return false;
					return Click(Modal, TEXT("ToTitle"));
				case 6:
				case 14:
				case 18:
				case 22:
				{
					if (!Menu || !UI->IsAtTitle() || !Cast<UEGLivePatchModal>(Modal) || !Status.bCanConfirm) return false;
					const int32 Expected = Step == 6 ? 1 : Step == 14 ? 2 : Step == 18 ? 3 : 4;
					if (!Status.Pending || Status.Pending->Revision != Expected ||
						Status.OfferedPicture.IsValid() != (Expected != 3) ||
						Provider->ConfirmManifest(Expected - 1)) return Fail(TEXT("Stale or incorrect offer"));
					if (Step == 6) EGPlay::Picture(TEXT("Offer"));
					return Advance();
				}
				case 7:
				case 15:
				case 19:
				case 23:
					if (!Status.bCanConfirm || !Modal) return false;
					return Click(Modal, TEXT("AcceptPatch"));
				case 8:
				case 16:
				case 20:
				case 24:
				{
					const int32 Expected = Step == 8 ? 1 : Step == 16 ? 2 : Step == 20 ? 3 : 4;
					if (Status.State == EEGManifestState::Polling) return false;
					if (Status.Pending || Status.Active.Revision != Expected ||
						Status.TitlePicture.IsValid() != (Expected != 3) ||
						Status.Active.StartingGold.Get(-1) != (Expected == 1 || Expected == 4 ? 8 : 6))
						return Fail(TEXT("The confirmed release was torn or not applied"));
					return Modal ? Click(Modal, TEXT("ClosePatch")) : Advance();
				}
				case 9:
					if (!Menu || Modal) return false;
					EGPlay::Picture(TEXT("Starfall"));
					return Advance();
				case 17: return Signal(TEXT("restore.ready"));
				case 21:
					if (!Menu || Modal) return false;
					EGPlay::Picture(TEXT("Restored"));
					return Signal(TEXT("again.ready"));
				default:
					Test->AddInfo(TEXT("PREVIEW=confirmed 6->8, isolation twice, cached artwork, restoration, reapply"));
					return true;
			}
		}

	private:
		bool Fail(const FString& Why)
		{
			EGPlay::Picture(TEXT("Failure"));
			Test->AddError(FString::Printf(TEXT("Starfall step %d: %s"), Step, *Why));
			return true;
		}
		FAutomationTestBase* Test;
		FString Output;
		bool bOffline;
		int32 Step = 0;
		double Last = FPlatformTime::Seconds();
		uint64 Frame = GFrameCounter;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGTitlePatchPIE, "ElyGambit.Integration.Updates.Starfall",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGTitlePatchPIE::RunTest(const FString&)
{
	FString Output;
	if (!GEditor || !GUnrealEd || GEditor->PlayWorld || !FApp::CanEverRender() ||
		!FParse::Param(FCommandLine::Get(), TEXT("EGTitlePreview")) ||
		!FParse::Value(FCommandLine::Get(), TEXT("EGContractOutput="), Output) ||
		!FPaths::IsUnderDirectory(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()),
								  FPaths::ConvertRelativePathToFull(FPaths::GetPath(Output))))
	{
		AddError(TEXT("Use Scripts/LivePatch/test_title_pie.py for an isolated graphical preview."));
		return false;
	}
	const bool bOffline = FParse::Param(FCommandLine::Get(), TEXT("EGTestOffline"));
	ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(EGGameData::BoardMapName().ToString()));
	ADD_LATENT_AUTOMATION_COMMAND(FEGStartInWindow());
	ADD_LATENT_AUTOMATION_COMMAND(FTitlePatchFlow(this, Output, bOffline));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}
#endif
