#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ViewModels/EGDisplayOptions.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGVideoTrial, "ElyGambit.Contract.UI.DisplayTrial",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGVideoTrial::RunTest(const FString&)
{
	FEGDisplayOptions Menu;
	const FIntPoint Desktop(1920,1080);
	const FEGDisplayChoice Initial{{1600,900}, EWindowMode::Windowed};
	const TArray<FIntPoint> Modes{{800,600}, {1920,1080}, {1280,720}, {1280,720}, {2560,1440}};
	Menu.Open(Initial, Desktop, Modes);
	TestFalse(TEXT("No trial without a change"), Menu.Preview(0.));
	TestTrue(TEXT("Size wraps with desktop margins"), Menu.StepSize() && Menu.Selection().Size == FIntPoint(1280,720));
	TestTrue(TEXT("Trial starts at 15"), Menu.Preview(10.) && Menu.SecondsLeft(10.) == 15);
	TestFalse(TEXT("Cannot restart timer"), Menu.Preview(11.));
	TestFalse(TEXT("No mode change mid-trial"), Menu.StepMode());
	TestFalse(TEXT("No size change mid-trial"), Menu.StepSize());
	TestFalse(TEXT("Viewport did not reach the request"), Menu.Accept(15., Initial));
	TestTrue(TEXT("Cannot confirm a different mode"),
			 !Menu.Accept(19., {Menu.Selection().Size, EWindowMode::Fullscreen}));
	TestEqual(TEXT("Last visible second"), Menu.SecondsLeft(24.7), 1);
	TestFalse(TEXT("Deadline exclusive"), Menu.Accept(25., Menu.Selection()));
	TestEqual(TEXT("Timeout"), Menu.SecondsLeft(26.), 0);
	Menu.Discard();
	TestTrue(TEXT("Original restored on expiry"), Menu.Selection() == Initial && !Menu.IsTesting() && !Menu.HasChanges());
	TestTrue(TEXT("Borderless locked to desktop"), Menu.StepMode() &&
			 Menu.Selection() == FEGDisplayChoice{Desktop, EWindowMode::WindowedFullscreen} && !Menu.StepSize());
	TestTrue(TEXT("Switch to supported fullscreen"), Menu.StepMode() && Menu.Selection().Mode == EWindowMode::Fullscreen);
	TestTrue(TEXT("Only supported unique sizes"), Menu.StepSize() && Menu.Selection().Size == FIntPoint(1280,720) &&
			 Menu.StepSize() && Menu.Selection().Size == Desktop);
	TestTrue(TEXT("Switch back to prior window"), Menu.StepMode() && !Menu.HasChanges());
	TestTrue(TEXT("Accept exact viewport"), Menu.StepSize() && Menu.Preview(70.) && Menu.Accept(84.9, Menu.Selection()));
	const auto Chosen = Menu.Selection();
	TestFalse(TEXT("One confirmation"), Menu.Accept(84.95, Chosen));
	TestTrue(TEXT("Cancel next preview"), Menu.StepMode() && Menu.Preview(90.));
	Menu.Discard();
	TestTrue(TEXT("Revert uses latest confirmation"), Menu.Selection() == Chosen && Menu.Original() == Chosen);
	Menu.Open(Initial, Desktop, {});
	TestTrue(TEXT("Skip unavailable exclusive mode"), Menu.StepMode() && Menu.StepMode() && Menu.Selection() == Initial);
	return true;
}
#endif
