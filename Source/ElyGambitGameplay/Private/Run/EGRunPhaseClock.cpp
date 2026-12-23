#include "Run/EGRunPhaseClock.h"
#include "EGBalance.h"

void FEGRunPhaseClock::Reset(EEGRunPhase Phase, const FEGCampaignStageRow& Stage, const FEGBalance& Balance)
{
	*this = FEGRunPhaseClock();
	if (Phase == EEGRunPhase::Preparation)
	{
		Limit = Stage.PreparationSeconds > 0 ? float(Stage.PreparationSeconds) : Balance.PreparationRealSeconds;
	}
	else if (Phase == EEGRunPhase::Combat)
	{
		bSuddenDeath = Stage.Encounter == EEGEncounterType::Boss;
		Limit = bSuddenDeath ? Balance.BossNormalRealSeconds : Stage.Seconds;
		Extension = bSuddenDeath ? 0.f : Balance.OvertimeRealSeconds;
		FastForward = bSuddenDeath ? 1.f : Balance.OvertimeSpeed;
	}
}

bool FEGRunPhaseClock::Advance(float RealSeconds)
{
	if (RealSeconds <= 0.f || !FMath::IsFinite(RealSeconds))
	{
		return false;
	}
	Elapsed += RealSeconds;
	if (Limit <= 0.f || bSignalled || bSuddenDeath || Elapsed < Limit + Extension)
	{
		return false;
	}
	bSignalled = true;
	return true;
}

FEGPhaseClockView FEGRunPhaseClock::View() const
{
	FEGPhaseClockView Result;
	Result.bOvertime = (Extension > 0.f || bSuddenDeath) && Elapsed >= Limit;
	Result.Speed = Result.bOvertime ? FastForward : 1.f;
	Result.bHasCountdown = Limit > 0.f && !(bSuddenDeath && Result.bOvertime);
	const float Duration = Result.bOvertime ? Extension : Limit;
	Result.Remaining = FMath::Max(0.f, Limit + (Result.bOvertime ? Extension : 0.f) - Elapsed);
	Result.Normalized = Duration > 0.f ? FMath::Clamp(Result.Remaining / Duration, 0.f, 1.f) : 0.f;
	return Result;
}
