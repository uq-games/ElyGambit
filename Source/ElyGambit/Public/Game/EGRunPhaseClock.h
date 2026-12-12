#pragma once

#include "CoreMinimal.h"
#include "Types/EGPhaseClock.h"

/** Results are requests: the owning GameMode performs all world and gameplay effects. */
struct FEGRunPhaseClockStep
{
 bool bNotifyPhaseClock=false;
 bool bEnterOvertime=false;
 bool bOvertimeExpired=false;
 bool bStopCombatTick=false;
};

/** Run-local timing state. Time sources and readiness are supplied by the owner. */
class ELYGAMBIT_API FEGRunPhaseClock
{
public:
 void SampleAudioTime(double Now);
 void RebaseAudioTime(double Now);
 void ResetPhases(double Now);
 void ResetBattle();
 void StartPreparation(int32 Stage, double Now);
 void RestartPreparationTime(double Now);
 void StartCombat(double Now);
 bool ConfirmCombatRunning(FGuid RoundId, double Now);
 bool StartSettlement(double Now);
 bool StopSettlement();
 bool IsSettlementActive() const { return bSettlementActive; }
 float GetSettlementElapsed(double Now) const;
 bool CanFinishSettlement(double Now, float Duration, bool bCoordinating) const;
 float GetBattleSeconds() const { return BattleSeconds; }
 bool ConsumeBattleSecondChange();
 FEGRunPhaseClockStep AdvancePreparation(int32 Stage, bool bReady);
 bool ConsumePreparationAutoStart(float Limit);
 FEGRunPhaseClockStep AdvanceCombat(bool bCampaign, bool bBoss, bool bCombatRunning,
     bool bOwnsOvertime, float NormalSeconds, float OvertimeSeconds);
 void AdvanceBattleTime(float GameDelta) { BattleSeconds+=GameDelta; }
 FEGPhaseClockView MakeView(EEGMatchPhase Phase, int32 Stage, bool bCampaign,
     bool bPreparationReady, float PreparationLimit, float NormalSeconds,
     float OvertimeSeconds, float OvertimeSpeed, float SettlementDuration, double Now) const;

private:
 double LastAudioSeconds=-1.0;
 double SettlementStartAudioSeconds=-1.0;
 float FrameRealDelta=0.f;
 float PreparationRealSeconds=0.f;
 float CombatRealSeconds=0.f;
 float BattleSeconds=0.f;
 int32 ClockStageNumber=INDEX_NONE;
 int32 LastClockSecond=INDEX_NONE;
 FGuid RunningRoundId;
 bool bPreparationAutoStartAttempted=false;
 bool bSettlementActive=false;
};
