#pragma once

#include "CoreMinimal.h"

// Smooth the playback speed separately from the choice of gait. A brief gap
// in board movement slows the current stride before switching to idle.
struct FEGBoardLocomotion
{
 void Reset()
 {
  *this=FEGBoardLocomotion{};
 }

 float Sample(const FVector& Position,float DeltaSeconds,float RunThreshold,bool bAllowGait=true)
 {
  if(Position.ContainsNaN()){Reset();return 0.f;}
  if(!bHasPosition)
  {
   PreviousPosition=Position;bHasPosition=true;
   return 0.f;
  }
  if(!FMath::IsFinite(DeltaSeconds)||DeltaSeconds<=SMALL_NUMBER)
  {Reset();return 0.f;}
  const float ActualSpeed=bAllowGait?FVector::Dist2D(PreviousPosition,Position)/DeltaSeconds:0.f;
  PreviousPosition=Position;
  const float EnterOrKeep=PlaybackSpeed>=1.f?2.f:4.f;
  if(FMath::IsFinite(ActualSpeed)&&ActualSpeed>=EnterOrKeep)
  {
   constexpr float SpeedResponseSeconds=.05f;
   const float Alpha=1.f-FMath::Exp(-DeltaSeconds/SpeedResponseSeconds);
   PlaybackSpeed=FMath::Lerp(PlaybackSpeed,ActualSpeed,Alpha);
   SpeedBeforeStop=PlaybackSpeed;
   TimeStopped=0.f;
   bRunning=FMath::IsFinite(RunThreshold)&&RunThreshold>1.f&&ActualSpeed>=RunThreshold*(bRunning?.9f:1.1f);
  }
  else if(PlaybackSpeed>0.f)
  {
   constexpr float StopSeconds=.16f;
   TimeStopped+=DeltaSeconds;
   const float Remaining=FMath::Max(0.f,1.f-TimeStopped/StopSeconds);
   PlaybackSpeed=SpeedBeforeStop*FMath::Square(Remaining);
   if(PlaybackSpeed<1.f){PlaybackSpeed=0.f;bRunning=false;}
  }
  return PlaybackSpeed;
 }

 bool IsRunning() const {return bRunning;}
 bool IsMoving() const {return PlaybackSpeed>=1.f;}

private:
 FVector PreviousPosition=FVector::ZeroVector;
 float PlaybackSpeed=0.f,SpeedBeforeStop=0.f,TimeStopped=0.f;
 bool bHasPosition=false,bRunning=false;
};
