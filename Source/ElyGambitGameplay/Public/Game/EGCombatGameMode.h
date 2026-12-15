#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "EGCombatGameMode.generated.h"

/** Maps choose an orchestration entry point. No shop, UI, cutscene or combat state lives here. */
UCLASS()
class ELYGAMBITGAMEPLAY_API AEGCombatGameMode final : public AGameModeBase
{
    GENERATED_BODY()
public:
    AEGCombatGameMode();
    virtual void StartPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
};
