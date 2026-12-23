#pragma once
#if WITH_DEV_AUTOMATION_TESTS

#include "CoreMinimal.h"
#include "Async/Future.h"
#include "Blueprint/UserWidget.h"
#include "Editor.h"
#include "Editor/UnrealEdEngine.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Input/Events.h"
#include "Misc/AutomationTest.h"
#include "PlayInEditorDataTypes.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Tests/AutomationEditorCommon.h"
#include "UnrealClient.h"
#include "UnrealEdGlobals.h"
#include "Widgets/SWindow.h"

class FEGStartInWindow final : public IAutomationLatentCommand
{
public:
	virtual bool Update() override
	{
		auto* Settings =
			DuplicateObject<ULevelEditorPlaySettings>(GetDefault<ULevelEditorPlaySettings>(), GetTransientPackage());
		Settings->NewWindowWidth = 1920;
		Settings->NewWindowHeight = 1080;
		FRequestPlaySessionParams Request;
		Request.EditorPlaySettings = Settings;
		TSharedRef<SWindow> Window = SNew(SWindow)
										 .ScreenPosition(FVector2D(0, 0))
										 .ClientSize(FVector2D(1920, 1080))
										 .AutoCenter(EAutoCenter::None)
										 .CreateTitleBar(false)
										 .UseOSWindowBorder(false)
										 .SizingRule(ESizingRule::FixedSize)
										 .SaneWindowPlacement(false)
										 .AdjustInitialSizeAndPositionForDPIScale(false);
		FSlateApplication::Get().AddWindow(Window);
		Request.CustomPIEWindow = Window;
		if (!GUnrealEd->CheckForPlayerStart())
		{
			FAutomationEditorCommonUtils::SetPlaySessionStartToActiveViewport(Request);
		}
		GUnrealEd->RequestPlaySession(Request);
		return true;
	}
};

class UEGCardEntry;

namespace EGPlay
{
	// For short-lived effects. Only owned CPU pixel data crosses to a worker.
	class FImageBatch
	{
	public:
		~FImageBatch() { Flush(); }
		void Save(FString File, FIntVector Size, TArray<FColor>&& Pixels);
		bool Complete() const;
		void Flush();

	private:
		TArray<TFuture<void>> Pending;
	};
	// Editor only. Queue the next complete Slate frame of this particular PIE
	// window. Tick Pump every game frame until it reports all PNGs on disk.
	class FWindowCaptures
	{
	public:
		// Six five-frame series for one offer. The longer Echoes test reserves
		// a separate 28-series budget until combat and settlement have both retired.
		explicit FWindowCaptures(int32 InBudget = 30) : FrameBudget(InBudget)
		{
			check(InBudget > 0 && InBudget <= 140);
		}
		FWindowCaptures(const FWindowCaptures&) = delete;
		FWindowCaptures& operator=(const FWindowCaptures&) = delete;
		~FWindowCaptures();
		void CaptureNext(const FString& Name);
		// During timed observations, defer PNG compression until the next quiet phase.
		bool Pump(bool bBufferFrames = false);

	private:
		struct FState;
		TSharedPtr<FState, ESPMode::ThreadSafe> State;
		FDelegateHandle Listener;
		const int32 FrameBudget;
		FImageBatch Writer;
		int32 Outstanding = 0;
	};
	void Picture(const FString& Name, FImageBatch* Batch = nullptr);
	bool ClearEngraving(UUserWidget& Card, bool bCharging, FString& Why);
	bool Click(UUserWidget* Owner, FName WidgetName, FString& Error, FVector2D Anchor = FVector2D(.5, .5));
	bool Click(UWidget* Button, FString& Error, FVector2D Anchor = FVector2D(.5, .5));
	bool Key(FKey Code);
	UEGCardEntry* HandCard(UUserWidget* Board, FGuid Id);
	UEGCardEntry* Offer(UUserWidget* Shop, int32 Index);
	FVector2D Cell(UWorld& World, FIntPoint Address);

	/** Uses real Slate hit paths. Move events and release are separated by rendered PIE frames. */
	struct FGesture
	{
		bool Press(FVector2D Point, FString& Why, UWidget* Expected = nullptr);
		bool Begin(UWidget* Source, FString& Why);
		bool Move(FVector2D To, FString& Why);
		bool Release(FString& Why);
		void Cancel();
		bool Active() const { return bDown; }

	private:
		FVector2D Saved = FVector2D::ZeroVector;
		FVector2D Position = FVector2D::ZeroVector;
		bool bDown = false;
	};
} // namespace EGPlay
#endif
