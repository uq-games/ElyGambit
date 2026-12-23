#if WITH_DEV_AUTOMATION_TESTS

#include "EGUIPlay.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "EGGameConfigDataAsset.h"
#include "EGGameplayTags.h"
#include "Layout/EGRootLayoutWidget.h"
#include "Layout/EGViewModelSubsystem.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Presentation/EGPresentationWorldSubsystem.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "ProfilingDebugging/TraceAuxiliary.h"
#include "Run/EGRunDirectorSubsystem.h"
#include "Screens/EGBoardScreens.h"
#include "Screens/EGMenuScreens.h"

namespace
{
	// Exercise the first modal draw in an unmodified game viewport. No screenshot encoding on this path.
	class FEGPauseProbe final : public IAutomationLatentCommand
	{
	public:
		explicit FEGPauseProbe(FAutomationTestBase* InTest) : Test(InTest) {}
		~FEGPauseProbe() override
		{
			if (bTracing) FTraceAuxiliary::Stop();
		}

		bool Update() override
		{
			const double Now = FPlatformTime::Seconds();
			if (Now - Started > 220.) return Fail(TEXT("Timeout opening pause screen"));
			auto* World = GEditor ? GEditor->PlayWorld.Get() : nullptr;
			if (!World || !World->HasBegunPlay() || World->bIsTearingDown) return false;
			auto* UI = World->GetSubsystem<UEGViewModelSubsystem>();
			auto* Layout = UI ? UI->Layout() : nullptr;
			if (!Layout || !UI->Scene()) return false;
			FString Why;
			if (Step == 0)
			{
				auto* Menu = Layout->Active(EGTags::UILayerGameMenu);
				if (!UI->IsAtTitle() || !Menu || Menu->GetCachedGeometry().GetLocalSize().X <= 0.) return false;
				if (!EGPlay::Click(Menu, TEXT("OpeningStart"), Why)) return Fail(Why);
				++Step;
				return false;
			}
			if (Step == 1)
			{
				auto* Loading = Cast<UEGOpeningLoadingOverlay>(Layout->Active(EGTags::UILayerOverlay));
				if (!Loading || Loading->GetCachedGeometry().GetLocalSize().X <= 0.) return false;
				if (!EGPlay::Click(Loading, TEXT("SkipScene"), Why)) return Fail(Why);
				++Step;
				return false;
			}
			auto* HUD = Cast<UEGBoardHUD>(Layout->Active(EGTags::UILayerGame));
			auto* Modal = Layout->Active(EGTags::UILayerModal);
			auto& Flow = UI->Director();
			if (Step == 2)
			{
				if (!HUD || Layout->Active(EGTags::UILayerOverlay) || !Flow.CanEditBoard()) return false;
				if (FParse::Param(FCommandLine::Get(), TEXT("EGPauseTrace")))
				{
					FString Folder;
					FTraceAuxiliary::FOptions Opt;
					Opt.bExcludeTail = true;
					if (!FParse::Value(FCommandLine::Get(), TEXT("EGContractOutput="), Folder) ||
						FTraceAuxiliary::IsConnected() ||
						!FTraceAuxiliary::Start(FTraceAuxiliary::EConnectionType::File, *(Folder / TEXT("Pause.utrace")),
											   TEXT("cpu,frame,bookmark,gpu,loadtime"), &Opt))
						return Fail(TEXT("Isolated pause trace unavailable"));
					bTracing = true;
				}
				Ready = Now + 1.2;
				++Step;
				return false;
			}

			if (!HUD || Flow.Phase() != EEGRunPhase::Preparation) return Fail(TEXT("Lost preparation"));
			const auto* PC = World->GetFirstPlayerController();
			const auto* Camera = PC ? PC->PlayerCameraManager.Get() : nullptr;
			if (!Camera) return Fail(TEXT("Missing active camera"));
			if (Step == 4 && (!World->bIsCameraMoveableWhenPaused ||
							  !Camera->GetCameraLocation().Equals(Position, .01) ||
							  !Camera->GetCameraRotation().Equals(Heading, .01)))
				return Fail(TEXT("Pause changed camera pose or lost the view history policy"));
			if (Step == 4 && (!World->IsPaused() || Flow.CanEditBoard() ||
							  !FMath::IsNearlyEqual(Frozen, Flow.Time().Remaining, .001f)))
				return Fail(TEXT("Pause leaked gameplay time or board input"));
			if (Now < Ready) return false;

			if (Step == 3)
			{
				TRACE_CPUPROFILER_EVENT_SCOPE(EG_Pause_Click);
				if (Modal || World->IsPaused() || !Flow.CanEditBoard()) return Fail(TEXT("Not resumed"));
				if (Actions && bInitialCameraFlag != World->bIsCameraMoveableWhenPaused)
					return Fail(TEXT("Paused camera flag was not restored"));
				if (Actions == 4)
				{
					Test->AddInfo(TEXT("PAUSE=checked first draw and four real pause-resume cycles"));
					return true;
				}
				UE_LOG(LogTemp, Display, TEXT("EG pause open #%d frame=%llu"), Actions, GFrameCounter);
				Position = Camera->GetCameraLocation();
				Heading = Camera->GetCameraRotation();
				bInitialCameraFlag = World->bIsCameraMoveableWhenPaused;
				Frozen = Flow.Time().Remaining;
				if (!EGPlay::Click(HUD, TEXT("PauseGame"), Why)) return Fail(Why);
				Ready = Now + 1.25;
				Step = 4;
				return false;
			}
			TRACE_CPUPROFILER_EVENT_SCOPE(EG_Pause_Resume);
			if (!Cast<UEGPauseMenu>(Modal) || !EGPlay::Click(Modal, TEXT("Resume"), Why)) return Fail(Why);
			++Actions;
			Step = 3;
			Ready = Now + .65;
			return false;
		}

	private:
		bool Fail(const FString& Reason)
		{
			Test->AddError(Reason);
			return true;
		}
		FAutomationTestBase* Test = nullptr;
		double Started = FPlatformTime::Seconds(), Ready = 0.;
		float Frozen = 0.f;
		int32 Step = 0, Actions = 0;
		FVector Position = FVector::ZeroVector;
		FRotator Heading = FRotator::ZeroRotator;
		bool bInitialCameraFlag = false;
		bool bTracing = false;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGPausePIE, "ElyGambit.Integration.FullFlow.Pause",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FEGPausePIE::RunTest(const FString&)
{
	if (!GEditor || !GUnrealEd || GEditor->PlayWorld || !FApp::CanEverRender())
	{
		AddError(TEXT("A graphical editor and idle PIE are required"));
		return false;
	}
	ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(EGGameData::BoardMapName().ToString()));
	ADD_LATENT_AUTOMATION_COMMAND(FEGStartInWindow());
	ADD_LATENT_AUTOMATION_COMMAND(FEGPauseProbe(this));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}
#endif
