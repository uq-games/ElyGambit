#if WITH_DEV_AUTOMATION_TESTS
#include "EGUIPlay.h"

#include "Board/EGBoardNavigationSubsystem.h"
#include "Board/EGChessBoard.h"
#include "Components/DynamicEntryBox.h"
#include "EGViewportProjection.h"
#include "Screens/EGBoardScreens.h"
#include "InputCoreTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"

namespace EGPlay
{
	void Picture(const FString& Name)
	{
		FString Directory;
		if (FParse::Value(FCommandLine::Get(), TEXT("EGContractOutput="), Directory) &&
			!FScreenshotRequest::IsScreenshotRequested())
		{
			FScreenshotRequest::RequestScreenshot(FPaths::Combine(Directory, Name + TEXT(".png")), true, false);
		}
	}

	bool Click(UWidget* Button, FString& Error, FVector2D Anchor)
	{
		if (!Button || !Button->IsVisible() || !Button->GetIsEnabled() || !Button->GetCachedWidget().IsValid())
		{
			Error = FString::Printf(TEXT("Control %s missing, invisible or disabled"), *GetNameSafe(Button));
			return false;
		}
		const FVector2D Size = EGViewportProjection::WidgetLocalSize(Button);
		const FVector2D Point = EGViewportProjection::WidgetScreenPosition(Button, Anchor);
		auto& App = FSlateApplication::Get();
		const auto Target = Button->GetCachedWidget().ToSharedRef();
		const auto Window = App.FindWidgetWindow(Target);
		const auto Hit = App.LocateWindowUnderMouse(Point, App.GetInteractiveTopLevelWindows(), false, 0);
		if (!Window || Size.X <= 0 || Size.Y <= 0 || !Hit.IsValid() || !Hit.ContainsWidget(&Target.Get()))
		{
			FString Path;
			for (int32 I = 0; I < Hit.Widgets.Num(); ++I)
			{
				Path += TEXT(" ") + Hit.Widgets[I].Widget->GetTypeAsString();
			}
			Error = FString::Printf(TEXT("Slate missed %s at %s size %s. Hit%s"), *GetNameSafe(Button),
									*Point.ToString(), *Size.ToString(), *Path);
			return false;
		}
		const auto Before = App.GetCursorPos();
		App.SetCursorPos(Point);
		App.ProcessMouseMoveEvent(
			FPointerEvent(0, Point, Before, TSet<FKey>{}, EKeys::Invalid, 0, FModifierKeysState()), false);
		const bool bDown = App.ProcessMouseButtonDownEvent(
			Window->GetNativeWindow(), FPointerEvent(0, Point, Point, TSet<FKey>{EKeys::LeftMouseButton},
													 EKeys::LeftMouseButton, 0, FModifierKeysState()));
		const bool bUp = App.ProcessMouseButtonUpEvent(
			FPointerEvent(0, Point, Point, TSet<FKey>{}, EKeys::LeftMouseButton, 0, FModifierKeysState()));
		App.SetCursorPos(Before);
		if (!bDown || !bUp)
		{
			Error = FString::Printf(TEXT("Click not accepted by %s, down=%d up=%d"), *GetNameSafe(Button), bDown, bUp);
		}
		return bDown && bUp;
	}

	bool Click(UUserWidget* Owner, FName Name, FString& Error, FVector2D Anchor)
	{
		if (!Owner || !Owner->GetWidgetFromName(Name))
		{
			Error = FString::Printf(TEXT("Missing %s.%s"), *GetNameSafe(Owner), *Name.ToString());
			return false;
		}
		return Click(Owner->GetWidgetFromName(Name), Error, Anchor);
	}

	bool Key(FKey Code)
	{
		auto& App = FSlateApplication::Get();
		const bool bHandled = App.ProcessKeyDownEvent(FKeyEvent(Code, FModifierKeysState(), 0, false, 0, 0));
		App.ProcessKeyUpEvent(FKeyEvent(Code, FModifierKeysState(), 0, false, 0, 0));
		return bHandled;
	}

	UEGCardEntry* HandCard(UUserWidget* Board, FGuid Id)
	{
		auto* List = Board ? Cast<UDynamicEntryBox>(Board->GetWidgetFromName(TEXT("HandCards"))) : nullptr;
		if (List)
		{
			for (auto* Entry : List->GetAllEntries())
			{
				if (auto* Card = Cast<UEGCardEntry>(Entry); Card && Card->Request().Unit == Id)
				{
					return Card;
				}
			}
		}
		return nullptr;
	}

	UEGCardEntry* Offer(UUserWidget* Shop, int32 Index)
	{
		auto* List = Shop ? Cast<UDynamicEntryBox>(Shop->GetWidgetFromName(TEXT("ShopCards"))) : nullptr;
		if (List && List->GetAllEntries().IsValidIndex(Index))
		{
			return Cast<UEGCardEntry>(List->GetAllEntries()[Index]);
		}
		return nullptr;
	}

	FVector2D Cell(UWorld& World, FIntPoint Address)
	{
		auto* Board = World.GetSubsystem<UEGBoardNavigationSubsystem>()->Board();
		if (!Board)
		{
			return FVector2D::ZeroVector;
		}
		return EGViewportProjection::WorldScreenPosition(World.GetFirstPlayerController(), Board->CellToWorld(Address));
	}

	bool FGesture::Begin(UWidget* Source, FString& Why)
	{
		if (!Source || !Source->IsVisible() || !Source->GetCachedWidget())
		{
			Why = FString::Printf(TEXT("No visible drag source %s"), *GetNameSafe(Source));
			return false;
		}
		return Press(EGViewportProjection::WidgetScreenPosition(Source, {.5, .5}), Why, Source);
	}

	bool FGesture::Press(FVector2D Point, FString& Why, UWidget* Expected)
	{
		if (bDown || Point.IsNearlyZero())
		{
			Why = TEXT("Invalid drag origin or overlapping gesture");
			return false;
		}
		auto& App = FSlateApplication::Get();
		const auto Hit = App.LocateWindowUnderMouse(Point, App.GetInteractiveTopLevelWindows(), false, 0);
		if (!Hit.IsValid() || (Expected && !Hit.ContainsWidget(Expected->GetCachedWidget().Get())))
		{
			Why = FString::Printf(TEXT("Hit path missed drag source %s at %s"), *GetNameSafe(Expected),
								  *Point.ToString());
			return false;
		}
		Saved = App.GetCursorPos();
		Position = Point;
		App.SetCursorPos(Point);
		App.ProcessMouseMoveEvent(FPointerEvent(0, Point, Saved, TSet<FKey>{}, EKeys::Invalid, 0, FModifierKeysState()),
								  false);
		bDown = App.ProcessMouseButtonDownEvent(Hit.GetWindow()->GetNativeWindow(),
												FPointerEvent(0, Point, Point, TSet<FKey>{EKeys::LeftMouseButton},
															  EKeys::LeftMouseButton, 0, FModifierKeysState()));
		if (!bDown)
		{
			Why = FString::Printf(TEXT("Slate rejected press at %s"), *Point.ToString());
			App.SetCursorPos(Saved);
		}
		return bDown;
	}

	bool FGesture::Move(FVector2D To, FString& Why)
	{
		if (!bDown || To.IsNearlyZero())
		{
			Why = TEXT("Drag without a pointer or a target");
			return false;
		}
		auto& App = FSlateApplication::Get();
		App.SetCursorPos(To);
		App.ProcessMouseMoveEvent(
			FPointerEvent(0, To, Position, TSet<FKey>{EKeys::LeftMouseButton}, EKeys::Invalid, 0, FModifierKeysState()),
			false);
		Position = To;
		return true;
	}

	bool FGesture::Release(FString& Why)
	{
		if (!bDown)
		{
			Why = TEXT("Unexpected duplicate pointer release");
			return false;
		}
		auto& App = FSlateApplication::Get();
		const bool bHandled = App.ProcessMouseButtonUpEvent(
			FPointerEvent(0, Position, Position, TSet<FKey>{}, EKeys::LeftMouseButton, 0, FModifierKeysState()));
		bDown = false;
		App.SetCursorPos(Saved);
		if (!bHandled)
		{
			Why = FString::Printf(TEXT("No widget or viewport handled release at %s"), *Position.ToString());
		}
		return bHandled;
	}

	void FGesture::Cancel()
	{
		if (!bDown)
		{
			return;
		}
		if (FSlateApplication::Get().IsDragDropping())
		{
			FSlateApplication::Get().CancelDragDrop();
		}
		FString Ignored;
		Release(Ignored);
	}
} // namespace EGPlay
#endif
