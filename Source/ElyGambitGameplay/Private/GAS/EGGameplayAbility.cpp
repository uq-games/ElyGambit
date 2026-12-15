#include "GAS/EGGameplayAbility.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Abilities/Tasks/AbilityTask_WaitDelay.h"
#include "Abilities/Tasks/AbilityTask_WaitGameplayEvent.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimInstance.h"
#include "Board/EGBoardNavigationSubsystem.h"
#include "Board/EGChessUnit.h"
#include "Combat/EGBattleSubsystem.h"
#include "Combat/EGUnitAIComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "EGGameplayTags.h"
#include "Engine/World.h"
#include "GAS/EGAttributeSet.h"
#include "GAS/EGCombatEffects.h"

UEGGameplayAbility::UEGGameplayAbility()
{
    SetAssetTags(FGameplayTagContainer(EGTags::BasicAttack));
    ActivationOwnedTags.AddTag(EGTags::StateActingCast);
    ActivationBlockedTags.AddTag(EGTags::Acting);
    ActivationBlockedTags.AddTag(EGTags::StateReviving);
    ActivationBlockedTags.AddTag(EGTags::ControlStun);
    ActivationBlockedTags.AddTag(EGTags::ControlFreeze);
    ActivationBlockedTags.AddTag(EGTags::StateDisarmed);
    ActivationBlockedTags.AddTag(EGTags::StateCombatLocked);
}

void UEGGameplayAbility::ConfigureUltimate()
{
    bUltimate=true;
    SetAssetTags(FGameplayTagContainer(EGTags::Ultimate));
    CostGameplayEffectClass=UGE_EGUltimateCost::StaticClass();
    ActivationOwnedTags.AddTag(EGTags::Casting);
    ActivationBlockedTags.RemoveTag(EGTags::StateDisarmed);
    ActivationBlockedTags.AddTag(EGTags::ControlSilence);
    ActivationBlockedTags.AddTag(EGTags::StateControlTaunt);
}

UGA_Ultimate::UGA_Ultimate()
{
    ConfigureUltimate();
}

FGameplayTag UEGGameplayAbility::Action() const
{
    return bUltimate ? EGTags::Ultimate : EGTags::BasicAttack;
}

bool UEGGameplayAbility::CanActivateAbility(FGameplayAbilitySpecHandle Handle,const FGameplayAbilityActorInfo* Info,
    const FGameplayTagContainer* SourceTags,const FGameplayTagContainer* TargetTags,FGameplayTagContainer* Failures) const
{
    const auto* Actor=Info ? Cast<AEGChessUnit>(Info->AvatarActor.Get()) : nullptr;
    if (!Actor || !Actor->CanAct() || !CanStart(*Actor)) return false;
    const auto* Service=Actor->GetWorld()->GetSubsystem<UEGBattleSubsystem>();
    return Service && Service->Running() && !Service->Suspended() && Actor->Round()==Service->RoundId() &&
        Super::CanActivateAbility(Handle,Info,SourceTags,TargetTags,Failures);
}

bool UEGGameplayAbility::CanStart(const AEGChessUnit& Actor) const
{
    return bUltimate || Actor.Attributes().GetAttackSpeed()>0.f;
}

bool UEGGameplayAbility::CheckCost(FGameplayAbilitySpecHandle Handle,const FGameplayAbilityActorInfo* Info,
    FGameplayTagContainer* Failures) const
{
    if (!bUltimate) return Super::CheckCost(Handle,Info,Failures);
    const auto* Actor=Info ? Cast<AEGChessUnit>(Info->AvatarActor.Get()) : nullptr;
    return Actor && Actor->Attributes().GetMaxMana()>0.f &&
        Actor->Attributes().GetMana()>=Actor->Attributes().GetMaxMana();
}

void UEGGameplayAbility::ApplyCost(FGameplayAbilitySpecHandle Handle,const FGameplayAbilityActorInfo* Info,
    FGameplayAbilityActivationInfo Activation) const
{
    if (!bUltimate)
    {
        Super::ApplyCost(Handle,Info,Activation);
        return;
    }
    if (auto* Actor=Cast<AEGChessUnit>(Info->AvatarActor.Get()))
        FEGCombatEffects::Mana(*Actor,*Actor,-Actor->Attributes().GetMaxMana(),UGE_EGUltimateCost::StaticClass());
}

AEGChessUnit* UEGGameplayAbility::SelectTarget(AEGChessUnit& Actor) const
{
    if (bUltimate && Actor.Spec().Definition->TargetPolicy==EEGTargetPolicy::InjuredAlly)
    {
        AEGChessUnit* Best=&Actor;
        float Ratio=1.f;
        for (auto* FriendUnit:Battle()->Team(Actor.Team()))
        {
            const float Health=FriendUnit->Attributes().GetHealth()/FriendUnit->Attributes().GetMaxHealth();
            if (FriendUnit->CanBeTargeted() && Health<Ratio) {Ratio=Health; Best=FriendUnit;}
        }
        return Best;
    }
    auto* Selected=Actor.Brain()->Target();
    if (IsValid(Selected) && Selected->Round()==Actor.Round() && Selected->CanBeTargeted()) return Selected;
    return Battle()->Nearest(Actor,OpposingTeam());
}

UAnimMontage* UEGGameplayAbility::SelectClip(const FEGUnitPresentationProfile& Profile) const
{
    const auto& Rotation=bUltimate ? Profile.UltimateSequence : Profile.AttackSequence;
    if (Rotation.IsValidIndex(ActionIndex))
        if (auto* ClipAsset=Rotation[ActionIndex].Montage.Get()) return ClipAsset;
    return (bUltimate ? Profile.SkillMontage : Profile.AttackMontage).Get();
}

float UEGGameplayAbility::RateFor(const UAnimMontage* Montage) const
{
    const auto* Owner=Unit();
    if (!Owner || !Montage) return 1.f;
    const auto& View=Owner->Spec().Definition->PresentationProfile;
    if (bUltimate) return FMath::Max(.1f,View.UltimatePlaybackRate);
    const float Seconds=Montage->GetPlayLength()/FMath::Max(.01f,Montage->RateScale);
    return FMath::Clamp(Seconds*Owner->Attributes().GetAttackSpeed(),.1f,5.f);
}

float UEGGameplayAbility::SimulatedDuration() const
{
    return bUltimate ? Param(TEXT("CastSeconds"),1.f) : 1.f/FMath::Max(.05f,Unit()->Attributes().GetAttackSpeed());
}

FGameplayTag UEGGameplayAbility::SimulatedEvent() const { return EGTags::EventAnimHit; }

FGameplayTag UEGGameplayAbility::ActionCue() const
{
    return bUltimate ? CueFor(TEXT("Ultimate"),EGTags::GameplayCueCombatUltimate)
                     : CueFor(TEXT("Basic"),EGTags::GameplayCueCombatAttack);
}

void UEGGameplayAbility::ActivateAbility(FGameplayAbilitySpecHandle Handle,const FGameplayAbilityActorInfo* Info,
    FGameplayAbilityActivationInfo Activation,const FGameplayEventData* Trigger)
{
    auto* Actor=Unit();
    bReleased=false;
    bEnding=false;
    PaidCost=0.f;
    PlayRate=1.f;
    Clip=nullptr;
    MontageInstanceId=INDEX_NONE;
    ActiveRound=Actor ? Actor->Round() : FGuid();
    if (!InRound()) {StopCast(true);return;}
    Focus=SelectTarget(*Actor);
    if (!Focus.IsValid() && NeedsTarget()) {StopCast(true);return;}
    Location=Focus.IsValid() ? Actor->GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->Contact(*Actor,*Focus.Get()) : Actor->GroundPosition();
    if (Action()==EGTags::BasicAttack && Focus.IsValid())
    {
        const float Reach=FMath::Max(Actor->Attributes().GetAttackRange(),Actor->Radius()+Focus->Radius()+12.f);
        if (FVector::Dist2D(Actor->GroundPosition(),Location)>Reach+1.f) {StopCast(true);return;}
    }
    const float Before=Actor->Attributes().GetMana();
    if (!CommitAbility(Handle,Info,Activation)) {StopCast(true);return;}
    if (bUltimate) PaidCost=FMath::Max(0.f,Before-Actor->Attributes().GetMana());
    if (!InRound()) {StopCast(true);return;}
    Actor->GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->Stop(*Actor);
    Actor->Face(Location);
    const auto& Profile=Actor->Spec().Definition->PresentationProfile;
    const auto& Rotation=bUltimate ? Profile.UltimateSequence : Profile.AttackSequence;
    ActionIndex=NextIndex%FMath::Max(1,Rotation.Num());
    const bool bHasView=Actor->GetMesh()->GetAnimInstance()!=nullptr;
    Clip=bHasView ? SelectClip(Profile) : nullptr;
    if (bHasView && !Clip)
    {
        UE_LOG(LogTemp,Error,TEXT("Missing action montage for %s (%s)"),*GetNameSafe(Actor->Spec().Definition),*Action().ToString());
        StopCast(true);
        return;
    }
    PlayRate=RateFor(Clip);
    auto* Events=UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(this,EGTags::EventAnim,nullptr,false,false);
    Events->EventReceived.AddDynamic(this,&UEGGameplayAbility::ReceiveEvent);
    Events->ReadyForActivation();
    BeginCast();
    if (!InRound()) return;
    FEGCombatEffects::Cue(*Actor,*Actor,ActionCue(),float(ActionIndex),Location);
    if (Clip)
    {
        auto* Montage=UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(this,NAME_None,
            Clip,PlayRate,StartSection(),true,1.f,0.f,true);
        Montage->OnCompleted.AddDynamic(this,&UEGGameplayAbility::MontageCompleted);
        Montage->OnCancelled.AddDynamic(this,&UEGGameplayAbility::MontageInterrupted);
        Montage->OnInterrupted.AddDynamic(this,&UEGGameplayAbility::MontageInterrupted);
        const float MaxWait=Clip->GetPlayLength()/FMath::Max(.01f,Clip->RateScale*PlayRate)+2.f;
        auto* Timeout=UAbilityTask_WaitDelay::WaitDelay(this,MaxWait);
        Timeout->OnFinish.AddDynamic(this,&UEGGameplayAbility::Watchdog);
        Timeout->ReadyForActivation();
        Montage->ReadyForActivation();
        if (IsActive() && Actor->GetMesh()->GetAnimInstance())
            if (auto* Current=Actor->GetMesh()->GetAnimInstance()->GetActiveInstanceForMontage(Clip))
                MontageInstanceId=Current->GetInstanceID();
        return;
    }
    // A simulation with no rig still uses the identical GAS event/commit/cancellation path.
    const float Duration=FMath::Max(.05f,SimulatedDuration());
    const float Fraction=FMath::Clamp(Param(bUltimate ? TEXT("CastPoint") : TEXT("AttackPoint"),.36f),.01f,.95f);
    auto* Impact=UAbilityTask_WaitDelay::WaitDelay(this,Duration*Fraction);
    Impact->OnFinish.AddDynamic(this,&UEGGameplayAbility::SimulatedImpact);
    Impact->ReadyForActivation();
    auto* Recovery=UAbilityTask_WaitDelay::WaitDelay(this,Duration);
    Recovery->OnFinish.AddDynamic(this,&UEGGameplayAbility::MontageCompleted);
    Recovery->ReadyForActivation();
}

void UEGGameplayAbility::SimulatedImpact()
{
    if (!Clip && InRound()) FEGCombatEffects::Signal(*Unit(),*Unit(),SimulatedEvent(),1.f,this);
}

bool UEGGameplayAbility::OwnsMontage(const UAnimSequenceBase* Montage,int32 Instance) const
{
    return IsActive() && !bEnding && Clip && Montage==Clip && Instance!=INDEX_NONE && MontageInstanceId==Instance;
}

void UEGGameplayAbility::ReceiveEvent(FGameplayEventData Event)
{
    auto* Actor=Unit();
    if (!InRound() || bEnding || Event.Instigator.Get()!=Actor || Event.Target.Get()!=Actor) return;
    if (Clip)
    {
        auto* ASC=Actor->GetAbilitySystemComponent();
        if (Event.OptionalObject.Get()!=Clip || ASC->GetAnimatingAbility()!=this || !IsValid(Event.OptionalObject2.Get())) return;
    }
    else if (Event.OptionalObject.Get()!=this) return;
    if (Event.EventTag==EGTags::EventCharge) {OnAdditionalEvent(Event);return;}
    if (Event.EventTag==EGTags::EventAnimFinish)
    {
        if (bReleased) OnAdditionalEvent(Event);
        return;
    }
    if (Event.EventTag!=EGTags::EventAnimHit && Event.EventTag!=EGTags::EventAnimLaunch) return;
    if (bReleased) {OnAdditionalEvent(Event);return;}
    auto* Victim=Focus.Get();
    if (Victim && (Victim->Round()!=ActiveRound || !Victim->CanBeTargeted())) Victim=nullptr;
    if (!Victim && NeedsTarget()) {StopCast(true);return;}
    if (!CanRelease(*Actor,Victim)) {StopCast(true);return;}
    bReleased=true;
    ++NextIndex;
    Battle()->CommitAction(TEGWriteKey<UEGGameplayAbility>(),*Actor,Action(),PaidCost);
    if (InRound()) Release(*Actor,Victim);
}

void UEGGameplayAbility::MontageCompleted()
{
    if (InRound() && Clip && !bReleased)
        UE_LOG(LogTemp,Error,TEXT("Gameplay montage completed without an impact event: %s"),*GetNameSafe(Clip));
    StopCast(!bReleased);
}

void UEGGameplayAbility::MontageInterrupted() { StopCast(true); }
void UEGGameplayAbility::Watchdog() { StopCast(true); }

void UEGGameplayAbility::StopCast(bool bCancel)
{
    if (IsActive() && !bEnding)
        EndAbility(GetCurrentAbilitySpecHandle(),GetCurrentActorInfo(),GetCurrentActivationInfo(),false,bCancel);
}

void UEGGameplayAbility::EndAbility(FGameplayAbilitySpecHandle Handle,const FGameplayAbilityActorInfo* Info,
    FGameplayAbilityActivationInfo Activation,bool bReplicate,bool bCancelled)
{
    if (bEnding || !IsActive()) return;
    bEnding=true;
    if (bCancelled && !bReleased && PaidCost>0.f && InRound())
        FEGCombatEffects::Mana(*Unit(),*Unit(),PaidCost,UGE_EGUltimateRefund::StaticClass());
    PaidCost=0.f;
    FinishCast(bCancelled);
    ActiveRound.Invalidate();
    Focus.Reset();
    Clip=nullptr;
    Super::EndAbility(Handle,Info,Activation,bReplicate,bCancelled);
}

UGA_ProtectedUltimate::UGA_ProtectedUltimate()
{
    ActivationOwnedTags.AddTag(EGTags::StateProtectedCast);
    ActivationOwnedTags.AddTag(EGTags::StateHiddenCast);
}
