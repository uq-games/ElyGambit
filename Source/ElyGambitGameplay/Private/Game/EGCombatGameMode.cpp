#include "Game/EGCombatGameMode.h"

#include "Board/EGBoardNavigationSubsystem.h"
#include "EGGameConfigDataAsset.h"
#include "Engine/World.h"
#include "Game/EGChessPlayerController.h"
#include "Misc/CommandLine.h"
#include "Run/EGRunDirectorSubsystem.h"

AEGMenuGameMode::AEGMenuGameMode()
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
    const auto* Campaign=EGGameData::Campaign();
    auto* Director=World->GetSubsystem<UEGRunDirectorSubsystem>();
    int32 Seed=FMath::Rand();
#if !UE_BUILD_SHIPPING
    FParse::Value(FCommandLine::Get(),TEXT("EGBalanceSeed="),Seed);
#endif
    if (!HasAuthority() || !World->GetSubsystem<UEGBoardNavigationSubsystem>()->Board() ||
        !Campaign || !Director || !Director->BeginRun(*Campaign,Seed))
    {
        UE_LOG(LogTemp,Error,TEXT("The combat map requires one registered board and a valid local campaign."));
        return;
    }
    UE_LOG(LogTemp,Log,TEXT("Campaign %s started. Seed %d"),*Director->RunId().ToString(),Seed);
}

void AEGCombatGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (auto* Director=GetWorld()->GetSubsystem<UEGRunDirectorSubsystem>()) Director->StopRun();
    Super::EndPlay(EndPlayReason);
}
