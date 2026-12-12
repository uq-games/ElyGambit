#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Game/EGMatchManager.h"
#include "EGMatchCheckpointProbe.generated.h"

/** Exercises synchronous observers while the coordinator publishes a restore. */
UCLASS(Transient, NotBlueprintable)
class UEGMatchCheckpointProbe : public UObject
{
 GENERATED_BODY()
public:
 UPROPERTY(Transient) TObjectPtr<UEGMatchManager> Match;
 FGuid Token;
 bool bSawReward=false;
 bool bAbortSucceeded=false;
 bool bCommitSucceeded=false;
 int32 CorruptionApplied=INDEX_NONE;

 UFUNCTION() void OnPhaseChanged(EEGMatchPhase Phase)
 {
  if(Phase!=EEGMatchPhase::Reward||!Match)return;
  bSawReward=true;
  CorruptionApplied=Match->AddCorruption(200);
  Match->RecordStigmataGoldEarned(TEXT("Reverie"),100);
  Match->RecordStigmataRefreshSavings(TEXT("Reverie"),100);
  bAbortSucceeded=Match->AbortEndgameCheckpointRestore(Token);
  bCommitSucceeded=Match->CommitEndgameCheckpointRestore(Token);
 }
};
