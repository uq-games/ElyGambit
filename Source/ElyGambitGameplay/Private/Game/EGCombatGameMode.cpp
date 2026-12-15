#include "Game/EGCombatGameMode.h"

#include "Board/EGBoardNavigationSubsystem.h"
#include "EGGameConfigDataAsset.h"
#include "Engine/World.h"
#include "Game/EGChessPlayerController.h"
#include "Run/EGRunDirectorSubsystem.h"

AEGCombatGameMode::AEGCombatGameMode()
{
    PlayerControllerClass=AEGChessPlayerController::StaticClass();
    DefaultPawnClass=nullptr;
    SpectatorClass=nullptr;
    bStartPlayersAsSpectators=true;
}

void AEGCombatGameMode::StartPlay()
{
    Super::StartPlay();
    UWorld* World=GetWorld();
    // Title and play share this world. The primary action starts the run exactly once.
    if (!HasAuthority() || !World->GetSubsystem<UEGBoardNavigationSubsystem>()->Board() ||
        !EGGameData::Config() || !World->GetSubsystem<UEGRunDirectorSubsystem>())
        UE_LOG(LogTemp,Error,TEXT("The campaign requires one registered board and the game catalog."));
}

void AEGCombatGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (auto* Director=GetWorld()->GetSubsystem<UEGRunDirectorSubsystem>()) Director->StopRun();
    Super::EndPlay(EndPlayReason);
}
