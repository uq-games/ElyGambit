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
#include "Run/EGRunDirectorSubsystem.h"
#include "Run/EGStigmataSubsystem.h"
#include "ViewModels/EGMenuViewModels.h"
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

void UEGViewModelSubsystem::ResumeOwnedPause()
{
	if (!bPauseOwned)
	{
		return;
	}
	bPauseOwned = false;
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
	if (bPauseOwned && !Show(TEXT("PauseMenu")))
	{
		ResumeOwnedPause();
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
		bPauseOwned = false;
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
	bRequestSync = true;
	if (Next != EEGRunPhase::Combat)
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
	const bool bCut =
		Next == EEGSceneState::Transformation || Next == EEGSceneState::Finale || Next == EEGSceneState::Opening;
	bHasTitle |= Next == EEGSceneState::Menu;
	if (bSceneChange && Next != EEGSceneState::Board)
	{
		ClearMenus();
		Root->Clear(EGTags::UILayerOverlay);
		if (Next != EEGSceneState::Transformation)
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
	else if (Next == EEGSceneState::Loading || Next == EEGSceneState::Failed || Next == EEGSceneState::Dormant)
	{
		Show(TEXT("OpeningLoadingOverlay"));
	}
	else if (bCut)
	{
		Show(TEXT("CinematicOverlay"));
	}
	else if (Next == EEGSceneState::Board)
	{
		RemoveSceneOverlay();
		RefreshBoard();
		if (bNewPhase)
		{
			ClearMenus();
			Root->Clear(EGTags::UILayerOverlay);
		}
		if (Phase == EEGRunPhase::Preparation || Phase == EEGRunPhase::Combat)
		{
			Show(TEXT("BoardHUD"));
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
