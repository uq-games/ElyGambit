#if WITH_DEV_AUTOMATION_TESTS
#include "EGUIPlay.h"
#include "Engine/GameViewportClient.h"
#include "ImageUtils.h"
#include "Async/Async.h"
#include "Misc/FileHelper.h"

#include "Board/EGBoardNavigationSubsystem.h"
#include "Board/EGChessBoard.h"
#include "Components/DynamicEntryBox.h"
#include "Components/Image.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/Material.h"
#include "EGViewportProjection.h"
#include "Screens/EGBoardScreens.h"
#include "InputCoreTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"

namespace EGPlay
{
	bool ClearEngraving(UUserWidget& Card, bool bCharging, FString& Why)
	{
		// The retired opaque plate sat on the description itself. Require the new
		// additive border, a gutter around the text, and a separate arrow and ring.
		auto Image = [&](FName Id) { return Cast<UImage>(Card.GetWidgetFromName(Id)); };
		auto* Frame = Image(TEXT("Highlight"));
		auto* Mark = Image(TEXT("SelectedMark"));
		auto* Ring = Image(TEXT("HoldProgress"));
		auto* Label = Card.GetWidgetFromName(TEXT("HoldLabel"));
		auto* Text = Card.GetWidgetFromName(TEXT("Engraving"));
		auto* Title = Card.GetWidgetFromName(TEXT("SignetTitleFit"));
		auto* Category = Card.GetWidgetFromName(TEXT("SignetClass"));
		auto* Surface = Frame ? Cast<UMaterialInstanceDynamic>(Frame->GetBrush().GetResourceObject()) : nullptr;
		auto* Fill = Ring ? Cast<UMaterialInstanceDynamic>(Ring->GetBrush().GetResourceObject()) : nullptr;
		if (!Surface || !Fill || !Mark || !Label || !Text || !Title || !Category ||
			Surface->GetBlendMode() != BLEND_Additive || Fill->GetBlendMode() != BLEND_Additive ||
			Surface->GetMaterial()->GetFName() != TEXT("M_UI_Cartouche") ||
			Fill->GetMaterial()->GetFName() != TEXT("M_UI_StigmaC_ProgressReveal") ||
			!Mark->GetBrush().GetResourceObject() || Mark->GetBrush().GetResourceObject()->GetFName() != TEXT("T_StigmaC_SelectedMarker"))
		{
			Why = TEXT("Old selection overlay covers engraving or additive print missing");
			return false;
		}
		auto Box = [](const UWidget& Item) {return Item.GetCachedGeometry().GetRenderBoundingRect();};
		const auto Body = Box(*Text), Border = Box(*Frame), Arrow = Box(*Mark), Circle = Box(*Ring);
		const auto Heading = Box(*Title), Subtitle = Box(*Category), Caption = Box(*Label);
		for (const FName Id : {FName(TEXT("BondLabel0")),FName(TEXT("BondLabel1")),FName(TEXT("BondLabel2")),FName(TEXT("State"))})
		{
			const auto* Row = Card.GetWidgetFromName(Id);
			if (!Row || (Row->IsVisible() && Box(*Row).Bottom + 1.f > Caption.Top))
			{
				Why = FString::Printf(TEXT("Missing or overlapping signet label %s"), *Id.ToString());
				return false;
			}
		}
		const float P = Fill->K2_GetScalarParameterValue(TEXT("Progress"));
		if (!Text->IsVisible() || !Mark->IsVisible() || !Frame->IsVisible() || !Label->IsVisible() ||
			Frame->GetRenderOpacity() <= .05f || Label->GetRenderOpacity() <= .05f ||
			Body.GetSize().X <= 0 || Body.Left - Border.Left < 12 || Border.Right - Body.Right < 12 ||
			Arrow.Left < FMath::Max(Heading.Right, Subtitle.Right) || Arrow.Bottom > Body.Top ||
			Circle.Right > FMath::Min(Heading.Left, Subtitle.Left) || Circle.Bottom >= Body.Top ||
			Caption.Top < Body.Bottom || Caption.Bottom > Border.Bottom - 10 || Body.Bottom > Border.Bottom - 20 ||
			FMath::Abs(Circle.GetSize().X - Circle.GetSize().Y) > 1.5f ||
			(bCharging ? !Ring->IsVisible() || Ring->GetRenderOpacity() < .9f || P <= 0.f || P > 1.f
				: Mark->GetRenderOpacity() < .9f || P != 0.f))
		{
			Why = FString::Printf(TEXT("Engraving overlap or state: charge=%.3f border %.1f / %.1f ring %.1f arrow %.1f label %.1f"),
				P, Body.Left - Border.Left, Border.Right - Body.Right, Heading.Left - Circle.Right, Arrow.Left - Heading.Right,
				Caption.Top - Body.Bottom);
			return false;
		}
		return true;
	}

	static void SavePixels(const FString& File, FIntVector Size, const TArray<FColor>& Pixels)
	{
		TArray64<uint8> Png;
		FImageUtils::PNGCompressImageArray(Size.X, Size.Y, Pixels, Png);
		if (Png.IsEmpty() || !FFileHelper::SaveArrayToFile(Png, *File))
		{
			UE_LOG(LogTemp, Error, TEXT("Could not save PIE capture %s"), *File);
		}
	}

	bool FImageBatch::Complete() const
	{
		for (const auto& Future : Pending)
		{
			if (!Future.IsReady()) return false;
		}
		return true;
	}

	void FImageBatch::Flush()
	{
		for (auto& Future : Pending) Future.Wait();
		Pending.Reset();
	}

	void FImageBatch::Save(FString File, FIntVector Size, TArray<FColor>&& Pixels)
	{
		// Bound uncompressed memory even with several simultaneous volleys.
		if (Pending.Num() >= 8)
		{
			Pending[0].Wait();
			Pending.RemoveAt(0);
		}
		Pending.Add(Async(EAsyncExecution::ThreadPool,
			[File = MoveTemp(File), Size, Buffer = MoveTemp(Pixels)]() { SavePixels(File, Size, Buffer); }));
	}

	void Picture(const FString& Name, FImageBatch* Batch)
	{
		FString Directory;
		if (FParse::Value(FCommandLine::Get(), TEXT("EGContractOutput="), Directory) &&
			!FScreenshotRequest::IsScreenshotRequested())
		{
			// A global screenshot request can be consumed by the editor viewport before PIE draws.
			auto* World = GEditor ? GEditor->PlayWorld.Get() : nullptr;
			auto* Viewport = World ? World->GetGameViewport() : nullptr;
			const auto Window = Viewport ? Viewport->GetWindow() : nullptr;
			FIntVector Size = FIntVector::ZeroValue;
			TArray<FColor> Pixels;
			if (!Window || !FSlateApplication::Get().TakeScreenshot(Window.ToSharedRef(), Pixels, Size) ||
				Size.X <= 0 || Size.Y <= 0 || Pixels.Num() != Size.X * Size.Y)
			{
				UE_LOG(LogTemp, Error, TEXT("Could not capture PIE window for %s"), *Name);
				return;
			}
			// Offscreen PIE includes a three-pixel non-client Slate border on some hosts.
			// Keep the original render samples and exclude only that border.
			if (Size.X == 1926 && Size.Y == 1086)
			{
				for (int32 Y = 0; Y < 1080; ++Y)
				{
					FMemory::Memmove(Pixels.GetData() + Y * 1920, Pixels.GetData() + (Y + 3) * Size.X + 3,
									 1920 * sizeof(FColor));
				}
				Size.X = 1920;
				Size.Y = 1080;
				Pixels.SetNum(Size.X * Size.Y);
			}
			if (Size.X != 1920 || Size.Y != 1080)
			{
				UE_LOG(LogTemp, Error, TEXT("PIE viewport size %dx%d"), Size.X, Size.Y);
				return;
			}
			for (FColor& Pixel : Pixels)
			{
				Pixel.A = 255;
			}
			const FString File = FPaths::Combine(Directory, Name + TEXT(".png"));
			if (Batch) Batch->Save(File, Size, MoveTemp(Pixels));
			else SavePixels(File, Size, Pixels);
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
