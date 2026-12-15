#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "EGUnitAIComponent.generated.h"

class AEGChessUnit;
class UEGBattleSubsystem;

/** Decisions are stepped by the battle, so a paused world has no independent AI timers. */
UCLASS()
class ELYGAMBITGAMEPLAY_API UEGUnitAIComponent final : public UActorComponent
{
    GENERATED_BODY()
public:
    UEGUnitAIComponent();
    void Start(AEGChessUnit& Avatar);
    void Stop();
    void Decide(UEGBattleSubsystem& Battle, float DeltaTime);
    AEGChessUnit* Target() const { return Selected.Get(); }
    void ForceTarget(AEGChessUnit* Focus, float Duration);
private:
    TWeakObjectPtr<AEGChessUnit> Self;
    TWeakObjectPtr<AEGChessUnit> Selected;
    TWeakObjectPtr<AEGChessUnit> Forced;
    float ForcedSeconds = 0.f;
    float NextDecision = 0.f;
};
