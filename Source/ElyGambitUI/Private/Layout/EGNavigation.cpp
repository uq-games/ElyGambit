#include "Layout/EGViewModelSubsystem.h"
#include "ViewModels/EGCombatFeedbackViewModel.h"

#include "Blueprint/WidgetBlueprintLibrary.h"
#include "EGGameplayTags.h"
#include "Engine/World.h"
#include "Game/EGChessPlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Layout/EGRootLayoutWidget.h"
#include "Layout/EGScreen.h"
#include "Screens/EGBoardScreens.h"
#include "Screens/EGMenuScreens.h"
#include "ViewModels/EGCombatViewModels.h"
#include "Run/EGRunDirectorSubsystem.h"
#include "Run/EGStigmataSubsystem.h"
#include "ViewModels/EGMenuViewModels.h"
#include "ViewModels/EGStigmataViewModel.h"
#include "ViewModels/EGBoardViewModels.h"

bool UEGViewModelSubsystem::IsAtTitle() const
{
	const auto* Boundary = Cast<IEGTitleBoundary>(SceneObject.Get());
	return !bClosing && !bTravelling && Boundary && Boundary->IsAtTitle();
}

void UEGViewModelSubsystem::PlayUI(FName Bank) const
{
	if (!bClosing)
	{
		if (auto* Service = Audio())
		{
			Service->PlayUI(Bank);
		}
	}
}

UEGScreen* UEGViewModelSubsystem::Show(FName Name)
{
	if (bClosing || bTravelling || !Root)
	{
		return nullptr;
	}
	auto* Class = WidgetClass(Name);
	auto* NewScreen = Class && Class->IsChildOf(UEGScreen::StaticClass()) ? Root->Push(Name, Class) : nullptr;
	if (!NewScreen)
	{
		UE_LOG(LogTemp, Error, TEXT("The screen '%s' could not be activated."), *Name.ToString());
		return nullptr;
	}
	RefreshInput();
	return NewScreen;
}

void UEGViewModelSubsystem::RefreshInput()
{
	if (!Root || !Player())
	{
		return;
	}
	const auto* Menu = Root->Active(EGTags::UILayerGameMenu);
	const bool bPlayable =
		Scene() && Scene()->State() == EEGSceneState::Board &&
		(Director().Phase() == EEGRunPhase::Preparation || Director().Phase() == EEGRunPhase::Combat);
	const bool bActive = bPlayable && !bTravelling && !bClosing && !GetWorld()->IsPaused() &&
						 !Root->Active(EGTags::UILayerModal) && (!Menu || Menu->AllowsBoardInput());
	Player()->SetBoardInput(bActive);
}

void UEGViewModelSubsystem::RestorePauseView()
{
	if (bPauseOwned && GetWorld())
	{
		GetWorld()->bIsCameraMoveableWhenPaused = bPreviousPausedCamera;
	}
	bPauseOwned = false;
}

void UEGViewModelSubsystem::ResumeOwnedPause()
{
	if (!bPauseOwned)
	{
		return;
	}
	RestorePauseView();
	if (GetWorld() && !GetWorld()->bIsTearingDown && GetWorld()->IsPaused())
	{
		UGameplayStatics::SetGamePaused(GetWorld(), false);
	}
}

void UEGViewModelSubsystem::Back()
{
	if (!Root || bClosing || bTravelling)
	{
		return;
	}
	if (Player() && Player()->IsDragging())
	{
		UWidgetBlueprintLibrary::CancelDragDrop();
		Player()->CancelDrag();
		PlayUI(TEXT("Cancel"));
		return;
	}
	if (auto* Modal = Root->Active(EGTags::UILayerModal))
	{
		if (!Modal->CanDismiss())
		{
			return;
		}
		const bool bResume = Modal->Id() == TEXT("PauseMenu");
		Modal->DeactivateWidget();
		if (bResume)
		{
			ResumeOwnedPause();
		}
	}
	else if (auto* Menu = Root->Active(EGTags::UILayerGameMenu))
	{
		if (!Menu->CanDismiss())
		{
			return;
		}
		Menu->DeactivateWidget();
	}
	else if (auto* View = Scene(); View && View->IsBlocking())
	{
		View->Skip();
	}
	else if (auto* HUD = Cast<UEGBoardHUD>(Root->Active(EGTags::UILayerGame)); HUD && HUD->ClosePressure())
	{
		PlayUI(TEXT("Cancel"));
	}
	else if (auto* Match = Model<UEGMatchViewModel>(); Match && Match->MapVisible != ESlateVisibility::Collapsed)
	{
		Match->ToggleStages();
	}
	else
	{
		Pause();
	}
	RefreshInput();
}

void UEGViewModelSubsystem::Pause()
{
	if (!Root || Root->Active(EGTags::UILayerModal) || bPauseOwned || !Scene() ||
		Scene()->State() != EEGSceneState::Board || GetWorld()->IsPaused() ||
		(Director().Phase() != EEGRunPhase::Preparation && Director().Phase() != EEGRunPhase::Combat))
	{
		return;
	}
	if (Player())
	{
		Player()->CancelDrag();
	}
	bPauseOwned = UGameplayStatics::SetGamePaused(GetWorld(), true);
	if (bPauseOwned)
	{
		// Keep temporal render targets in their normal read/write cycle. Switching to
		// read-only histories for one modal causes an extra transient heap on DX12.
		// This flag does not tick the controller or grant any board input.
		bPreviousPausedCamera = GetWorld()->bIsCameraMoveableWhenPaused;
		GetWorld()->bIsCameraMoveableWhenPaused = true;
		if (!Show(TEXT("PauseMenu")))
		{
			ResumeOwnedPause();
		}
	}
}

void UEGViewModelSubsystem::OpenSettings()
{
	if (IsAtTitle() || bPauseOwned)
	{
		Show(TEXT("SettingsModal"));
	}
}

void UEGViewModelSubsystem::OpenUpdates()
{
	if (IsAtTitle())
	{
		Show(TEXT("LivePatchModal"));
	}
}

void UEGViewModelSubsystem::Restart()
{
	if (Scene() && Scene()->State() == EEGSceneState::Board && Director().Phase() == EEGRunPhase::Finished)
	{
		Director().Restart(FMath::Rand());
	}
}

void UEGViewModelSubsystem::RetryFinal()
{
	if (Scene() && Scene()->State() == EEGSceneState::Board && Director().CanRetryFinal())
	{
		Director().RetryFinal();
	}
}

void UEGViewModelSubsystem::MainMenu()
{
	if (bClosing || bTravelling || !Scene() || IsAtTitle())
	{
		return;
	}
	if (Scene()->ReturnToTitle())
	{
		bTravelling = true;
		RestorePauseView();
		if (Player())
		{
			Player()->SetBoardInput(false);
		}
	}
}

void UEGViewModelSubsystem::QuitGame()
{
	if (!bClosing && !bTravelling && Player() && (IsAtTitle() || bPauseOwned))
	{
		UKismetSystemLibrary::QuitGame(GetWorld(), Player(), EQuitPreference::Quit, false);
	}
}

void UEGViewModelSubsystem::SceneChanged()
{
	bRequestSync = true;
	if (Player() && Scene() && Scene()->IsBlocking())
	{
		Player()->SetBoardInput(false);
	}
}

void UEGViewModelSubsystem::PhaseChanged(EEGRunPhase Previous, EEGRunPhase Next)
{
	if (!bClosing && Previous == EEGRunPhase::Reward && Next == EEGRunPhase::Preparation)
	{
		Model<UEGStigmataViewModel>()->RecordImprint();
	}
	bRequestSync = true;
	if (Next != EEGRunPhase::Combat && Next != EEGRunPhase::Settlement)
	{
		if (auto* Indicators = Model<UEGCombatFeedbackViewModel>())
		{
			Indicators->Reset();
		}
	}
	if (Player() && Next != EEGRunPhase::Preparation && Next != EEGRunPhase::Combat)
	{
		Player()->SetBoardInput(false);
	}
	if (Root && UWidgetBlueprintLibrary::IsDragDropping())
	{
		UWidgetBlueprintLibrary::CancelDragDrop();
	}
}

void UEGViewModelSubsystem::OnPatchChanged()
{
	if (bClosing)
	{
		return;
	}
	const auto* PatchModel = Model<UEGLivePatchViewModel>();
	if (Root && PatchModel)
	{
		if (auto* Menu = Cast<UEGMainMenu>(Root->Active(EGTags::UILayerGameMenu)))
		{
			Menu->SetTitlePicture(PatchModel->TitlePicture());
		}
	}
	if (PatchModel && PatchModel->bCanApply && PatchModel->OfferedRevision() > ShownPatch)
	{
		bRequestSync = true;
		bShowOffer = true;
	}
}

void UEGViewModelSubsystem::ClearMenus()
{
	Root->Clear(EGTags::UILayerModal);
	Root->Clear(EGTags::UILayerGameMenu);
	ResumeOwnedPause();
}

void UEGViewModelSubsystem::RemoveSceneOverlay()
{
	if (const auto* Top = Root->Active(EGTags::UILayerOverlay);
		Top && (Top->Id() == TEXT("OpeningLoadingOverlay") || Top->Id() == TEXT("CinematicOverlay")))
	{
		Root->Clear(EGTags::UILayerOverlay);
	}
}

void UEGViewModelSubsystem::Synchronize()
{
	auto* View = Scene();
	if (!Root || !View || bClosing)
	{
		return;
	}
	bRequestSync = false;
	const auto Next = View->State();
	const auto Phase = Director().Phase();
	const bool bSceneChange = Next != Displayed;
	const bool bNewPhase = Phase != ShownPhase;
	const bool bCut = Next == EEGSceneState::Transformation || Next == EEGSceneState::Finale;
	bHasTitle |= Next == EEGSceneState::Menu;
	const bool bWaitingForStream = Displayed == EEGSceneState::Opening && Next == EEGSceneState::Loading;
	if (bSceneChange && Next != EEGSceneState::Board && !bWaitingForStream)
	{
		ClearMenus();
		Root->Clear(EGTags::UILayerOverlay);
		if (Next != EEGSceneState::Transformation && Next != EEGSceneState::Showdown)
		{
			Root->Clear(EGTags::UILayerGame);
		}
	}
	Model<UEGSceneViewModel>()->Update(bHasTitle);
	if (Next == EEGSceneState::Menu)
	{
		if (bSceneChange)
		{
			Show(TEXT("MainMenu"));
			Model<UEGLivePatchViewModel>()->Read();
		}
		if (bShowOffer)
		{
			bShowOffer = false;
			const auto* PatchModel = Model<UEGLivePatchViewModel>();
			if (PatchModel->bCanApply && PatchModel->OfferedRevision() > ShownPatch)
			{
				ShownPatch = PatchModel->OfferedRevision();
				OpenUpdates();
			}
		}
	}
	else if (Next == EEGSceneState::Opening || Next == EEGSceneState::Loading || Next == EEGSceneState::Failed ||
			 Next == EEGSceneState::Dormant)
	{
		if (auto* Loading = Show(TEXT("OpeningLoadingOverlay")))
		{
			Loading->SetRenderOpacity(1.f);
		}
	}
	else if (Next == EEGSceneState::Showdown && bSceneChange)
	{
		Model<UEGMatchViewModel>()->Read();
		Model<UEGBossStatusViewModel>()->Read();
		if (auto* HUD = Cast<UEGBoardHUD>(Root->Active(EGTags::UILayerGame)))
		{
			HUD->EnterSettlement(true);
		}
		if (Director().Settlement().bEmptyBoard)
		{
			BannerAge = 0.f;
			Model<UEGMatchViewModel>()->Notice(FText::FromString(TEXT("阵前无将　无人应战，本轮判负")), 1.85f);
			if (auto* Banner = Show(TEXT("EncounterNotice")))
			{
				Banner->SetRenderOpacity(0.f);
			}
		}
	}
	else if (bCut)
	{
		Show(TEXT("CinematicOverlay"));
	}
	else if (Next == EEGSceneState::Board)
	{
		const bool bFade = Displayed == EEGSceneState::Opening || Displayed == EEGSceneState::Loading;
		if (!bFade)
		{
			RemoveSceneOverlay();
		}
		RefreshBoard();
		if (bNewPhase)
		{
			ClearMenus();
			if (!bFade)
			{
				Root->Clear(EGTags::UILayerOverlay);
			}
		}
		if (Phase == EEGRunPhase::Preparation || Phase == EEGRunPhase::Combat)
		{
			if (auto* HUD = Cast<UEGBoardHUD>(Show(TEXT("BoardHUD"))))
			{
				HUD->EnterSettlement(false);
			}
		}
		else
		{
			Root->Clear(EGTags::UILayerGame);
			if (Phase == EEGRunPhase::Reward)
			{
				Show(Stigmata().Offer().bRoutes ? TEXT("EndgameRouteModal") : TEXT("StigmataChoiceModal"));
			}
			if (Phase == EEGRunPhase::Finished)
			{
				Show(Director().Won() ? TEXT("VictoryModal") : TEXT("FailureModal"));
			}
		}
	}
	Displayed = Next;
	ShownPhase = Phase;
	RefreshInput();
}
