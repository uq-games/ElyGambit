#include "Game/EGRunPhaseClock.h"

void FEGRunPhaseClock::SampleAudioTime(double Now)
{
 FrameRealDelta=LastAudioSeconds>=0.0?static_cast<float>(FMath::Max(0.0,Now-LastAudioSeconds)):0.f;
 LastAudioSeconds=Now;
}

void FEGRunPhaseClock::RebaseAudioTime(double Now)
{
 LastAudioSeconds=Now;
}

void FEGRunPhaseClock::ResetPhases(double Now)
{
 StopSettlement();
 PreparationRealSeconds=0.f;
 CombatRealSeconds=0.f;
 RebaseAudioTime(Now);
 ClockStageNumber=INDEX_NONE;
 bPreparationAutoStartAttempted=false;
 RunningRoundId.Invalidate();
}

void FEGRunPhaseClock::ResetBattle()
{
 BattleSeconds=0.f;
 LastClockSecond=INDEX_NONE;
}

void FEGRunPhaseClock::StartPreparation(int32 Stage, double Now)
{
 RebaseAudioTime(Now);
 ClockStageNumber=Stage;
 PreparationRealSeconds=0.f;
 bPreparationAutoStartAttempted=false;
}

void FEGRunPhaseClock::RestartPreparationTime(double Now)
{
 RebaseAudioTime(Now);
 PreparationRealSeconds=0.f;
}

void FEGRunPhaseClock::StartCombat(double Now)
{
 CombatRealSeconds=0.f;
 ResetBattle();
 RebaseAudioTime(Now);
 RunningRoundId.Invalidate();
}

bool FEGRunPhaseClock::ConfirmCombatRunning(FGuid RoundId, double Now)
{
 if(!RoundId.IsValid()||RunningRoundId==RoundId)return false;
 RebaseAudioTime(Now);
 RunningRoundId=RoundId;
 return true;
}

bool FEGRunPhaseClock::StartSettlement(double Now)
{
 if(bSettlementActive||Now<0.0)return false;
 bSettlementActive=true;
 SettlementStartAudioSeconds=Now;
 return true;
}

bool FEGRunPhaseClock::StopSettlement()
{
 const bool bWasActive=bSettlementActive;
 bSettlementActive=false;
 SettlementStartAudioSeconds=-1.0;
 return bWasActive;
}

float FEGRunPhaseClock::GetSettlementElapsed(double Now) const
{
 if(!bSettlementActive||SettlementStartAudioSeconds<0.0||Now<0.0)return 0.f;
 return static_cast<float>(FMath::Max(0.0,Now-SettlementStartAudioSeconds));
}

bool FEGRunPhaseClock::CanFinishSettlement(double Now, float Duration, bool bCoordinating) const
{
 return !bCoordinating&&bSettlementActive&&GetSettlementElapsed(Now)>=Duration;
}

bool FEGRunPhaseClock::ConsumeBattleSecondChange()
{
 const int32 Second=FMath::FloorToInt(BattleSeconds);
 if(Second==LastClockSecond)return false;
 LastClockSecond=Second;
 return true;
}

FEGRunPhaseClockStep FEGRunPhaseClock::AdvancePreparation(int32 Stage, bool bReady)
{
 FEGRunPhaseClockStep Step;
 if(ClockStageNumber!=Stage)
 {
  ClockStageNumber=Stage;
  PreparationRealSeconds=0.f;
  bPreparationAutoStartAttempted=false;
 }
 if(!bReady)return Step;
 PreparationRealSeconds+=FrameRealDelta;
 Step.bNotifyPhaseClock=true;
 return Step;
}

bool FEGRunPhaseClock::ConsumePreparationAutoStart(float Limit)
{
 if(PreparationRealSeconds<FMath::Max(.01f,Limit)||bPreparationAutoStartAttempted)return false;
 bPreparationAutoStartAttempted=true;
 return true;
}

FEGRunPhaseClockStep FEGRunPhaseClock::AdvanceCombat(bool bCampaign, bool bBoss, bool bCombatRunning,
 bool bOwnsOvertime, float NormalSeconds, float OvertimeSeconds)
{
 FEGRunPhaseClockStep Step;
 if(bCampaign)
 {
  Step.bNotifyPhaseClock=true;
  if(!bCombatRunning){Step.bStopCombatTick=true;return Step;}
  CombatRealSeconds+=FrameRealDelta;
  const float Normal=FMath::Max(.01f,NormalSeconds);
  Step.bEnterOvertime=!bBoss&&CombatRealSeconds>=Normal&&!bOwnsOvertime;
  Step.bOvertimeExpired=!bBoss&&CombatRealSeconds>=Normal+FMath::Max(.01f,OvertimeSeconds);
  if(FrameRealDelta<=0.f){Step.bStopCombatTick=true;return Step;}
 }
 return Step;
}

FEGPhaseClockView FEGRunPhaseClock::MakeView(EEGMatchPhase Phase, int32 Stage, bool bCampaign,
 bool bPreparationReady, float PreparationLimit, float NormalSeconds, float OvertimeSeconds,
 float OvertimeSpeed, float SettlementDuration, double Now) const
{
 FEGPhaseClockView View;
 if(!bCampaign)return View;
 View.Phase=Phase;
 if(Phase==EEGMatchPhase::Preparation)
 {
  const float Duration=FMath::Max(.01f,PreparationLimit);
  View.bHasCountdown=bPreparationReady;
  View.RemainingRealSeconds=FMath::Max(0.f,Duration-(ClockStageNumber==Stage?PreparationRealSeconds:0.f));
  View.Normalized=View.RemainingRealSeconds/Duration;
 }
 else if(Phase==EEGMatchPhase::Combat)
 {
  if(Stage==7)
  {
   View.Speed=1.f;View.bOvertime=BattleSeconds>=60.f;
   View.bHasCountdown=!View.bOvertime;
   View.RemainingRealSeconds=FMath::Max(0.f,60.f-BattleSeconds);
   View.Normalized=View.bOvertime?1.f:View.RemainingRealSeconds/60.f;
   return View;
  }
  const float Normal=FMath::Max(.01f,NormalSeconds);
  View.bOvertime=CombatRealSeconds>=Normal;
  View.Speed=View.bOvertime?FMath::Max(.01f,OvertimeSpeed):1.f;
  const float Duration=View.bOvertime?FMath::Max(.01f,OvertimeSeconds):Normal;
  const float Elapsed=View.bOvertime?CombatRealSeconds-Normal:CombatRealSeconds;
  View.bHasCountdown=true;
  View.RemainingRealSeconds=FMath::Max(0.f,Duration-Elapsed);
  View.Normalized=FMath::Clamp(View.RemainingRealSeconds/Duration,0.f,1.f);
 }
 else if(Phase==EEGMatchPhase::Settlement)
 {
  View.bHasCountdown=bSettlementActive;
  View.RemainingRealSeconds=FMath::Max(0.f,SettlementDuration-GetSettlementElapsed(Now));
  View.Normalized=FMath::Clamp(View.RemainingRealSeconds/SettlementDuration,0.f,1.f);
 }
 return View;
}
