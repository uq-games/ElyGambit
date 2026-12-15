#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Run/EGRunTypes.h"
#include "EGRunRosterSubsystem.generated.h"

/** No world, pawn or widget references. One identity survives withdrawal, promotion and map travel. */
UCLASS()
class ELYGAMBITGAMEPLAY_API UEGRunRosterSubsystem final : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    const FEGPartySnapshot& Read() const { return Party; }
    const FEGUnitRecord* Find(FGuid UnitId) const { return Party.Find(UnitId); }
    FGuid GetRunId() const { return RunId; }
    void Publish(TEGWriteKey<UEGEconomySubsystem>, FGuid NewId, FEGPartySnapshot&& Next)
    {
        RunId = NewId;
        Party = MoveTemp(Next);
    }
    virtual void Deinitialize() override
    {
        Party = {};
        RunId.Invalidate();
        Super::Deinitialize();
    }
private:
    UPROPERTY(Transient) FGuid RunId;
    UPROPERTY(Transient) FEGPartySnapshot Party;
};
