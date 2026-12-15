#include "Presentation/EGCombatCue.h"

#include "Board/EGChessUnit.h"
#include "Combat/EGBattleSubsystem.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "Misc/App.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"

namespace
{
FVector Ground(AActor* Actor)
{
    if (const auto* Unit=Cast<AEGChessUnit>(Actor)) return Unit->GroundPosition();
    return Actor->GetActorLocation();
}
}

UNiagaraComponent* UEGCueWorldSubsystem::Spawn(AActor& Target,FGameplayTag Cue,const FEGCueAppearance& Look,
    const FGameplayCueParameters& Params,bool bContinuous)
{
    auto* World=GetWorld();
    if (!Look.System || !World || World->bIsTearingDown || !World->IsGameWorld() || !FApp::CanEverRender()) return nullptr;
    auto* Instigator=Params.Instigator.IsValid() ? Params.Instigator.Get() : &Target;
    auto* Anchor=Params.TargetAttachComponent.Get();
    FVector Point=Params.Location;
    switch (Look.Origin)
    {
    case EEGEffectOrigin::Caster:
        Anchor=Instigator->GetRootComponent();
        Point=Ground(Instigator);
        break;
    case EEGEffectOrigin::Floor:
        Point.Z=Ground(&Target).Z;
        break;
    case EEGEffectOrigin::Body:
        Anchor=Target.GetRootComponent();
        Point=Ground(&Target);
        break;
    case EEGEffectOrigin::Attachment:
        if (!IsValid(Anchor)) Anchor=Target.GetRootComponent();
        Point=Anchor->GetComponentLocation();
        break;
    default:
        break;
    }
    Point.Z+=Look.Height;
    if (Point.ContainsNaN()) return nullptr;
    const auto Scale=Look.Scale*(Look.ReferenceRadius>0.f ?
        FMath::Clamp(FMath::Abs(Params.RawMagnitude)/Look.ReferenceRadius,.1f,8.f) : 1.f);
    const FRotator Aim=Anchor && Look.Origin==EEGEffectOrigin::Attachment ?
        Anchor->GetComponentRotation():Instigator->GetActorRotation();
    auto* System=UNiagaraFunctionLibrary::SpawnSystemAtLocation(World,Look.System,Point,Aim,FVector(Scale),
        true,false,ENCPoolMethod::None,false);
    if (!System) return nullptr;
    const bool bAttach=Look.bFollow && IsValid(Anchor) && Anchor->IsRegistered();
    if (bAttach) System->AttachToComponent(Anchor,FAttachmentTransformRules::KeepWorldTransform);
    System->Activate(true);
    FPlayback& Entry=Playback.AddDefaulted_GetRef();
    Entry.Effect=System;
    Entry.Anchor=Anchor;
    Entry.bLinked=bAttach;
    const auto* Unit=Cast<AEGChessUnit>(&Target);
    Entry.Round=Unit ? Unit->Round() : FGuid();
    Entry.Remaining=bContinuous ? -1.f : FMath::Max(.05f,Look.Lifetime);
    OnSpawn.Broadcast(Cue,System);
    return System;
}

void UEGCueWorldSubsystem::Tick(float DeltaSeconds)
{
    if (Playback.IsEmpty()) return;
    auto* Battle=GetWorld()->GetSubsystem<UEGBattleSubsystem>();
    const bool bSuspended=Battle && Battle->Suspended();
    for (int32 I=Playback.Num()-1;I>=0;--I)
    {
        FPlayback& Entry=Playback[I];
        auto* System=Entry.Effect.Get();
        if (!System) { Playback.RemoveAtSwap(I); continue; }
        if (bSuspended!=Entry.bFrozen)
        {
            Entry.bFrozen=bSuspended;
            System->SetPaused(bSuspended);
        }
        const bool bExpired=!bSuspended && Entry.Remaining>=0.f && (Entry.Remaining-=DeltaSeconds)<=0.f;
        if (bExpired || (Entry.bLinked && !Entry.Anchor.IsValid()) ||
            (Entry.Round.IsValid() && (!Battle || Entry.Round!=Battle->RoundId())))
        {
            Playback.RemoveAtSwap(I);
            System->DeactivateImmediate();
        }
    }
}

void UEGCueWorldSubsystem::ClearRound()
{
    auto Old=MoveTemp(Playback);
    for (const auto& Entry:Old) if (auto* System=Entry.Effect.Get()) System->DeactivateImmediate();
}

void UEGCueWorldSubsystem::Deinitialize()
{
    OnSpawn.Clear();
    ClearRound();
    Super::Deinitialize();
}

TStatId UEGCueWorldSubsystem::GetStatId() const {RETURN_QUICK_DECLARE_CYCLE_STAT(UEGCueWorldSubsystem,STATGROUP_Tickables);}

bool UEGCombatBurst::OnExecute_Implementation(AActor* Target,const FGameplayCueParameters& Parameters) const
{
    if (!IsValid(Target) || !Target->GetWorld()) return false;
    if (auto* View=Target->GetWorld()->GetSubsystem<UEGCueWorldSubsystem>())
        return View->Spawn(*Target,GameplayCueTag,Appearance,Parameters,false)!=nullptr;
    return false;
}

AEGCombatZone::AEGCombatZone()
{
    bAutoDestroyOnRemove=true;
    bUniqueInstancePerInstigator=true;
    bUniqueInstancePerSourceObject=true;
    bReplicates=false;
}

bool AEGCombatZone::WhileActive_Implementation(AActor* Target,const FGameplayCueParameters& Parameters)
{
    if (!IsValid(Target) || !GetWorld()) return false;
    Stop();
    if (auto* View=GetWorld()->GetSubsystem<UEGCueWorldSubsystem>())
        Active=View->Spawn(*Target,GameplayCueTag,Appearance,Parameters,true);
    return IsValid(Active);
}

void AEGCombatZone::Stop()
{
    if (IsValid(Active)) Active->DeactivateImmediate();
    Active=nullptr;
}

bool AEGCombatZone::OnRemove_Implementation(AActor* Target,const FGameplayCueParameters& Parameters)
{
    Stop();
    return Super::OnRemove_Implementation(Target,Parameters);
}

bool AEGCombatZone::Recycle()
{
    Stop();
    return Super::Recycle();
}

void AEGCombatZone::EndPlay(const EEndPlayReason::Type Reason)
{
    Stop();
    Super::EndPlay(Reason);
}
