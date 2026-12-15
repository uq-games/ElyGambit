#pragma once
#include "Run/EGRunTypes.h"

struct FEGBalance;

/** Stage timing excludes opening, pause and settlement time. No animation clock is authoritative. */
struct ELYGAMBITGAMEPLAY_API FEGRunPhaseClock
{
    void Reset(EEGRunPhase Phase, const FEGCampaignStageRow& Stage, const FEGBalance& Balance);
    bool Advance(float RealSeconds);
    FEGPhaseClockView View() const;
    float Time() const { return Elapsed; }
private:
    float Elapsed = 0.f;
    float Limit = 0.f;
    float Extension = 0.f;
    float FastForward = 1.f;
    bool bSuddenDeath = false;
    bool bSignalled = false;
};
