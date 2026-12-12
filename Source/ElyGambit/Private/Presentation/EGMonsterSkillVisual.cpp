#include "Presentation/EGMonsterSkillVisual.h"
#include "Skills/EGMonsterSkillBehavior.h"
#include "Character/EGChessUnit.h"
#include "Components/EGBattleContextComponent.h"
#include "Components/EGHeroSkillComponent.h"
#include "Components/EGGameAudioComponent.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

AEGMonsterSkillVisual::AEGMonsterSkillVisual()
{
 PrimaryActorTick.bCanEverTick=true;bReplicates=false;SetActorEnableCollision(false);
 static ConstructorHelpers::FObjectFinderOptional<USoundBase> Shield(TEXT("/Game/Assets/FXs/UltraFXWarrior/Demo/Resource/Sounds/SoundCue/SC_Block.SC_Block"));
 static ConstructorHelpers::FObjectFinderOptional<USoundBase> Heal(TEXT("/Game/Assets/FXs/UltraFXWarrior/Demo/Resource/Sounds/SoundCue/SC_Heal.SC_Heal"));
 static ConstructorHelpers::FObjectFinderOptional<USoundBase> Speed(TEXT("/Game/Assets/FXs/UltraFXWarrior/Demo/Resource/Sounds/SoundWave/SW_Whoosh.SW_Whoosh"));
 ShieldSound=Shield.Get();HealSound=Heal.Get();SpeedSound=Speed.Get();
}
AEGMonsterSkillVisual* AEGMonsterSkillVisual::Attach(UEGMonsterSkillBehavior* InBehavior,AEGChessUnit* InSource,UEGBattleContextComponent* InBattle,FGuid InRound)
{
 if(!IsValid(InBehavior)||!IsValid(InSource)||!IsValid(InBattle)||!InBattle->IsBattleActive()||
    !InRound.IsValid()||InBattle->GetRoundId()!=InRound||!InSource->GetWorld()||InSource->GetNetMode()==NM_DedicatedServer)return nullptr;
 FActorSpawnParameters Params;Params.Owner=InSource;Params.ObjectFlags|=RF_Transient;
 auto* Visual=InSource->GetWorld()->SpawnActor<AEGMonsterSkillVisual>(Params);if(!Visual)return nullptr;
 Visual->Behavior=InBehavior;Visual->Source=InSource;Visual->Battle=InBattle;Visual->Round=InRound;
 Visual->EffectDelegate=InBehavior->OnMonsterEffect.AddUObject(Visual,&ThisClass::HandleEffect);
 return Visual;
}
void AEGMonsterSkillVisual::HandleEffect(EEGMonsterEffectCue Cue,AEGChessUnit* EventSource,AEGChessUnit* Target,FGuid EventRound,FGuid Action,float Seconds)
{
 if(!IsValid(EventSource)||EventSource!=Source.Get()||!IEGCombatant::Execute_IsAlive(EventSource)||!IsValid(Target)||!IEGCombatant::Execute_IsAlive(Target)||!Battle.IsValid()||
    !Battle->IsCombatRunning()||EventRound!=Round||Battle->GetRoundId()!=Round||!Action.IsValid()||
    !FMath::IsFinite(Seconds)||Seconds<0.f)return;
 AEGMonsterEffectCueVisual::Spawn(EventSource,Target,Battle.Get(),Round,Cue);
 // Team-wide effects produce one target event per recipient, but one sound per cast.
 if(LastSoundAction==Action)return;LastSoundAction=Action;
 USoundBase* Sound=Cue==EEGMonsterEffectCue::Shield?ShieldSound.Get():Cue==EEGMonsterEffectCue::Heal?HealSound.Get():SpeedSound.Get();
 if(!IsValid(Sound))return;
 const auto* Settings=UEGGameAudioComponent::FindFor(this);const float Volume=Settings?Settings->GetUISoundVolume():1.f;
 // Keep ownership of the only playing cue so pause and teardown cannot leave
 // an earlier, overlapping component playing after its source is removed.
 if(LastAudio.IsValid())LastAudio->Stop();
 LastAudio=UGameplayStatics::SpawnSoundAtLocation(this,Sound,EventSource->GetActorLocation(),FRotator::ZeroRotator,.18f*Volume);
}
void AEGMonsterSkillVisual::Tick(float DeltaSeconds)
{
 Super::Tick(DeltaSeconds);
 if(!Source.IsValid()||!IEGCombatant::Execute_IsAlive(Source.Get())||!Battle.IsValid()||!Battle->IsBattleActive()||
    Battle->GetRoundId()!=Round||!Behavior.IsValid()||!Source->GetHeroSkill()||Source->GetHeroSkill()->GetBehavior()!=Behavior.Get())
 {Destroy();return;}
 if(LastAudio.IsValid())LastAudio->SetPaused(!Battle->IsCombatRunning());
}
void AEGMonsterSkillVisual::EndPlay(const EEndPlayReason::Type Reason)
{
 if(Behavior.IsValid())Behavior->OnMonsterEffect.Remove(EffectDelegate);
 EffectDelegate.Reset();Behavior.Reset();if(LastAudio.IsValid())LastAudio->Stop();LastAudio.Reset();
 Source.Reset();Battle.Reset();Round.Invalidate();Super::EndPlay(Reason);
}

namespace
{
constexpr float SupportCueLifetime = 0.9f;
}

AEGMonsterEffectCueVisual::AEGMonsterEffectCueVisual()
{
 PrimaryActorTick.bCanEverTick = true;
 SetReplicates(false);
 SetActorEnableCollision(false);

 Effect = CreateDefaultSubobject<UNiagaraComponent>(TEXT("Effect"));
 SetRootComponent(Effect);
 Effect->SetAutoActivate(false);

 static ConstructorHelpers::FObjectFinderOptional<UNiagaraSystem> Shield(
  TEXT("/Game/Assets/FXs/Shared/MonsterSupport20261210/NS_MonsterShield.NS_MonsterShield"));
 static ConstructorHelpers::FObjectFinderOptional<UNiagaraSystem> Heal(
  TEXT("/Game/Assets/FXs/Shared/MonsterSupport20261210/NS_MonsterHeal.NS_MonsterHeal"));
 static ConstructorHelpers::FObjectFinderOptional<UNiagaraSystem> Speed(
  TEXT("/Game/Assets/FXs/Shared/MonsterSupport20261210/NS_MonsterTeamSpeed.NS_MonsterTeamSpeed"));
 ShieldEffect = Shield.Get();
 HealEffect = Heal.Get();
 SpeedEffect = Speed.Get();
}

UNiagaraSystem* AEGMonsterEffectCueVisual::GetCueSystem(EEGMonsterEffectCue Cue) const
{
 switch (Cue)
 {
 case EEGMonsterEffectCue::Shield: return ShieldEffect;
 case EEGMonsterEffectCue::Heal: return HealEffect;
 case EEGMonsterEffectCue::TeamSpeed: return SpeedEffect;
 }
 return nullptr;
}

AEGMonsterEffectCueVisual* AEGMonsterEffectCueVisual::Spawn(AEGChessUnit* InSource, AEGChessUnit* InTarget,
 UEGBattleContextComponent* InBattle, FGuid InRound, EEGMonsterEffectCue Cue, UNiagaraSystem* OverrideSystem)
{
 if (!IsValid(InSource) || !IsValid(InTarget) || !IsValid(InBattle) || !InBattle->IsCombatRunning() ||
     InBattle->GetRoundId() != InRound || !InSource->GetWorld() || InSource->GetNetMode() == NM_DedicatedServer)
 {
  return nullptr;
 }

 UNiagaraSystem* System = OverrideSystem ? OverrideSystem : GetDefault<AEGMonsterEffectCueVisual>()->GetCueSystem(Cue);
 if (!IsValid(System))
 {
  return nullptr;
 }

 FActorSpawnParameters Params;
 Params.Owner = InSource;
 Params.ObjectFlags |= RF_Transient;
 AEGMonsterEffectCueVisual* Visual = InSource->GetWorld()->SpawnActor<AEGMonsterEffectCueVisual>(
  InTarget->GetActorLocation(), FRotator::ZeroRotator, Params);
 if (!Visual)
 {
  return nullptr;
 }

 Visual->Source = InSource;
 Visual->Target = InTarget;
 Visual->Battle = InBattle;
 Visual->Round = InRound;
 Visual->UpdateTargetAnchor();
 Visual->Effect->SetAsset(System);
 Visual->Effect->Activate();
 return Visual;
}

void AEGMonsterEffectCueVisual::Tick(float DeltaSeconds)
{
 Super::Tick(DeltaSeconds);
 if (!Source.IsValid() || !IEGCombatant::Execute_IsAlive(Source.Get()) ||
     !Target.IsValid() || !IEGCombatant::Execute_IsAlive(Target.Get()) ||
     !Battle.IsValid() || !Battle->IsBattleActive() || Battle->GetRoundId() != Round)
 {
  Destroy();
  return;
 }

 const bool bPaused = !Battle->IsCombatRunning();
 if (Effect->IsPaused() != bPaused)
 {
  Effect->SetPaused(bPaused);
 }
 if (bPaused)
 {
  return;
 }

 Age += FMath::Max(0.f, DeltaSeconds);
 if (Age >= SupportCueLifetime)
 {
  Destroy();
  return;
 }
 UpdateTargetAnchor();
}

void AEGMonsterEffectCueVisual::UpdateTargetAnchor()
{
 const FVector TargetLocation = Target->GetActorLocation();
 const UCapsuleComponent* Capsule = Target->GetCapsuleComponent();
 const float Height = Capsule ? Capsule->GetScaledCapsuleHalfHeight() : 88.f;
 const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
 const FVector ToCamera = Camera ? (Camera->GetCameraLocation() - TargetLocation).GetSafeNormal() : FVector::ForwardVector;
 const FVector CameraRight = FVector::CrossProduct(FVector::UpVector, ToCamera).GetSafeNormal();
 const FVector Right = CameraRight.IsNearlyZero() ? FVector::RightVector : CameraRight;
 // Offset the glyph from the recipient so overlapping models leave the symbol readable.
 SetActorLocation(TargetLocation + Right * (Height + 70.f) + FVector(0, 0, Height * .8f));
}
