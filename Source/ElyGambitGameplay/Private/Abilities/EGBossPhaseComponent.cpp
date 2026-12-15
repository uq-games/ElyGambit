#include "Abilities/EGBossPhaseComponent.h"

#include "AbilitySystemComponent.h"
#include "Board/EGBoardNavigationSubsystem.h"
#include "Board/EGChessBoard.h"
#include "Board/EGChessUnit.h"
#include "Combat/EGBattleSubsystem.h"
#include "EGGameConfigDataAsset.h"
#include "EGGameplayTags.h"
#include "Engine/World.h"
#include "GAS/EGAttributeSet.h"
#include "GAS/EGCombatEffects.h"
#include "Run/EGRunDirectorSubsystem.h"

bool AEGCorruptionBarrier::Raise(float HitPoints,float Seconds,float HalfDepth)
{
    if (!Source() || HitPoints<=0.f || Seconds<=0.f || Capacity>0.f) return false;
    auto* Nav=GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>();
    if (!Nav->RegisterDivider(*this,*Source(),HalfDepth)) return false;
    Capacity=Current=HitPoints;
    Lifetime=Seconds;
    return true;
}

float AEGCorruptionBarrier::Absorb(float Amount)
{
    const float Loss=FMath::Clamp(Amount,0.f,Current);
    Current-=Loss;
    return Loss;
}

void AEGCorruptionBarrier::Step(float DeltaTime)
{
    if (Remaining()>0.f) return;
    if (auto* Machine=Source()->FindComponentByClass<UEGBossPhaseComponent>())
        Machine->Expired(TEGWriteKey<AEGCorruptionBarrier>(),*this);
}

void AEGCorruptionBarrier::Lower()
{
    if (auto* Nav=GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()) Nav->RemoveDivider(*this);
    Destroy();
}

void AEGCorruptionBarrier::EndPlay(const EEndPlayReason::Type Reason)
{
    if (auto* Nav=GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()) Nav->RemoveDivider(*this);
    Super::EndPlay(Reason);
}

UEGBattleSubsystem* UEGBossPhaseComponent::Battle() const
{
    return GetWorld() ? GetWorld()->GetSubsystem<UEGBattleSubsystem>() : nullptr;
}

bool UEGBossPhaseComponent::Current() const
{
    return Phase!=EEGBossLife::Inactive && Unit.IsValid() && Unit->IsFighting() &&
        Unit->Round()==Round && Battle() && Battle()->Running() && Battle()->RoundId()==Round;
}

void UEGBossPhaseComponent::Start(TEGWriteKey<UGA_Boss_Phases>,const UEGAbilitySet& Rules)
{
    Unit=Cast<AEGChessUnit>(GetOwner());
    if (!Unit.IsValid() || !Unit->IsFighting() || Phase!=EEGBossLife::Inactive) return;
    Tuning=&Rules;
    Round=Unit->Round();
    Phase=EEGBossLife::First;
    auto* Run=GetWorld()->GetSubsystem<UEGRunDirectorSubsystem>();
    Selection.Initialize(Run->Seed()^Battle()->Stage());
    const auto& Balance=EGGameData::Balance();
    const auto& Boss=EGGameData::Config()->Boss;
    const int32 Corruption=Run->Corruption();
    const int32 Steps=FMath::Max(0,Corruption-Balance.HighCorruption)/FMath::Max(1,Boss.HighHealthStepSize);
    const float Ratio=Corruption<Balance.LowCorruption ? Boss.LowHealthMultiplier :
        Corruption<=Balance.HighCorruption ? Boss.MediumHealthMultiplier :
        FMath::Clamp(Boss.HighHealthBaseMultiplier+Steps*Boss.HighHealthStepMultiplier,
            Boss.LowHealthMultiplier,Boss.MaximumHealthMultiplier);
    FirstHealth=Unit->Spec().Stats.MaxHealth*Ratio*Boss.FirstLifeHealthMultiplier;
    SecondHealth=Unit->Spec().Stats.MaxHealth*Ratio*Boss.SecondLifeHealthMultiplier;
    RefillLife(FirstHealth);
    Ticket=Battle()->Interceptors().Register(*this,900,*Unit.Get());
    Battle()->OnSimulationStep.AddUObject(this,&UEGBossPhaseComponent::TickFight);
}

void UEGBossPhaseComponent::RefillLife(float Health)
{
    auto& Actor=*Unit.Get();
    FEGCombatEffects::Apply(Actor,Actor,UGE_EGHealthBonus::StaticClass(),EGTags::StateBossLife,
        Health-Actor.Spec().Stats.MaxHealth,UGameplayEffect::INFINITE_DURATION);
    FEGCombatEffects::Replenish(Actor);
}

void UEGBossPhaseComponent::Trigger(FName Key,float Value)
{
    if (Current()) FEGCombatEffects::Cue(*Unit.Get(),*Unit.Get(),Tuning->Cues.FindRef(Key),Value,
        Divider.IsValid() ? Divider->GetActorLocation() : Unit->GroundPosition());
}

void UEGBossPhaseComponent::Stop()
{
    if (Phase==EEGBossLife::Inactive) return;
    Phase=EEGBossLife::Inactive;
    if (auto* Service=Battle())
    {
        Service->OnSimulationStep.RemoveAll(this);
        Service->Interceptors().Remove(Ticket);
    }
    if (Divider.IsValid()) Divider->Lower();
    if (Pulse.IsValid()) Pulse->Destroy();
    Divider.Reset();
    Pulse.Reset();
    Tuning=nullptr;
    Round.Invalidate();
}

void UEGBossPhaseComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    Stop();
    Super::EndPlay(Reason);
}

void UEGBossPhaseComponent::InterceptDamage(AEGChessUnit& From,AEGChessUnit& To,FEGDamageEvaluation& Hit)
{
    if (!Current() || Unit.Get()!=&To) return;
    if (bPending) {Hit.Damage=0.f;return;}
    auto& R=Hit.Receipt;
    if (Phase==EEGBossLife::Second)
    {
        if (To.GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateBossWeakness))
        {
            const float Factor=Tuning->Value(TEXT("BreakDamageMultiplier"));
            Hit.Damage*=Factor;
            Hit.ProtectionFactor*=Factor;
        }
        return;
    }
    if (Phase==EEGBossLife::Barrier)
    {
        if (Divider.IsValid())
        {
            const float Capacity=Divider->Health();
            R.BarrierLoss=Divider->Absorb(Hit.Damage*FMath::Max(1.f,Hit.ShieldFactor));
            R.bShieldBroken=Capacity>0.f && Divider->Health()<=0.f;
            bPending=R.bShieldBroken;
        }
        Hit.Damage=0.f;
        R.bPrevented=true;
        return;
    }
    const float Shield=R.Cause==EGTags::DamageExecution ? 0.f : To.Attributes().GetShield()/Hit.ShieldFactor;
    const float Total=To.Attributes().GetHealth()+Shield;
    if (Hit.Damage<Total) return;
    Hit.Damage=FMath::Max(0.f,Total-1.f);
    R.bPrevented=true;
    bPending=true;
}

void UEGBossPhaseComponent::AfterDamage(AEGChessUnit& From,AEGChessUnit& To,const FEGCombatResolution& Hit)
{
    if (!Current()) return;
    if (Unit.Get()==&To && bPending && Hit.bPrevented)
    {
        if (Phase==EEGBossLife::First) EnterBarrier();
        else if (Phase==EEGBossLife::Barrier && Hit.bShieldBroken) BeginSecond(true);
        return;
    }
    if (Phase==EEGBossLife::Second && Unit.Get()==&From && Hit.bBasic && Hit.Hit() && To.IsFighting()) Mark(To);
}

void UEGBossPhaseComponent::EnterBarrier()
{
    Phase=EEGBossLife::Barrier;
    if (Pulse.IsValid()) Pulse->Destroy();
    auto& Actor=*Unit.Get();
    const auto* Board=GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->Board();
    FEGCombatEffects::State(Actor,Actor,EGTags::StateCombatLocked,UGameplayEffect::INFINITE_DURATION);
    FEGCombatEffects::State(Actor,Actor,EGTags::StateBossBarrier,UGameplayEffect::INFINITE_DURATION);
    const double Offset=Board->CellDepth*Tuning->Value(TEXT("BarrierOffsetCells"))*
        (Actor.Team()==EEGTeam::Enemies ? 1. : -1.);
    const FVector Center=Board->GetActorTransform().TransformPosition(FVector(0,Offset,0));
    Divider=Battle()->SpawnObject<AEGCorruptionBarrier>(Actor,Center);
    if (!Divider.IsValid() || !Divider->Raise(FirstHealth*EGGameData::Config()->Boss.BarrierHealthRatio,
        Tuning->Value(TEXT("BarrierDurationSeconds")),Tuning->Value(TEXT("BarrierHalfDepth"))))
    {
        UE_LOG(LogTemp,Error,TEXT("Could not initialize the encounter divider"));
        BeginSecond(false);
        return;
    }
    bPending=false;
    Trigger(TEXT("Barrier"),Divider->Health());
}

void UEGBossPhaseComponent::Expired(TEGWriteKey<AEGCorruptionBarrier>,const AEGCorruptionBarrier& Expected)
{
    if (Current() && Divider.Get()==&Expected) BeginSecond(Expected.Health()<=0.f);
}

void UEGBossPhaseComponent::BeginSecond(bool bBroken)
{
    if (Phase!=EEGBossLife::Barrier || !Current()) return;
    auto& Actor=*Unit.Get();
    Phase=EEGBossLife::Second;
    Trigger(bBroken ? TEXT("Break") : TEXT("Rage"));
    if (Divider.IsValid()) Divider->Lower();
    Divider.Reset();
    RefillLife(SecondHealth);
    FEGCombatEffects::Mana(Actor,Actor,-Actor.Attributes().GetMana());
    FEGCombatEffects::State(Actor,Actor,EGTags::StateBossPhase2,UGameplayEffect::INFINITE_DURATION);
    FEGCombatEffects::Revoke(Actor,Actor,EGTags::StateBossBarrier);
    FEGCombatEffects::Revoke(Actor,Actor,EGTags::StateCombatLocked);
    SpreadDue=Battle()->Elapsed()+Tuning->Value(TEXT("FirstSpreadDelaySeconds"));
    MimicDue=Available=Battle()->Elapsed();
    bPending=false;
    Trigger(TEXT("Phase2"),SecondHealth);
    if (bBroken)
    {
        const float Seconds=Tuning->Value(TEXT("BreakWeaknessSeconds"));
        FEGCombatEffects::State(Actor,Actor,EGTags::StateBossWeakness,Seconds);
        FEGCombatEffects::Signal(Actor,Actor,EGTags::EventCombatBarrierBreak);
        Trigger(TEXT("Weakness"),Seconds);
    }
    else
    {
        const float Factor=Tuning->Value(TEXT("BarrierFailureHealthRatio"));
        for (auto* Other:Battle()->Team(Actor.Team()==EEGTeam::Allies ? EEGTeam::Enemies : EEGTeam::Allies))
        {
            if (!Current() || !Other->CanBeTargeted()) continue;
            FEGCombatEffects::Damage(Actor,*Other,FEGDamageRequest(EGTags::DamageTypeEnvironment,
                0.f,Other->Attributes().GetMaxHealth()*Factor));
        }
    }
}

void UEGBossPhaseComponent::Mark(AEGChessUnit& Target)
{
    auto& Actor=*Unit.Get();
    const int32 Threshold=FMath::Max(1,FMath::RoundToInt(Tuning->Value(TEXT("MarkHitThreshold"))));
    FEGCombatEffects::State(Actor,Target,EGTags::StateBossMark,UGameplayEffect::INFINITE_DURATION,true);
    if (FEGCombatEffects::Matching(Actor,Target,EGTags::StateBossMark).Num()<Threshold) return;
    FEGCombatEffects::Revoke(Actor,Target,EGTags::StateBossMark);
    const auto* Grid=GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->Board();
    const float Radius=Grid->CellWidth*Tuning->Value(TEXT("MarkRadiusCells"));
    const float Factor=Tuning->Value(TEXT("MarkDamageMultiplier"));
    FEGCombatEffects::Cue(Actor,Target,Tuning->Cues.FindRef(TEXT("Seed")),Radius,Target.GroundPosition());
    for (auto* Other:Battle()->Within(Target.Team(),Target.GroundPosition(),Radius))
        FEGCombatEffects::Damage(Actor,*Other,FEGDamageRequest(EGTags::DamageTypePeriodic,Factor));
}

bool UEGBossPhaseComponent::Ready(FGameplayTag Ability) const
{
    if (!Current() || Phase!=EEGBossLife::Second || Battle()->Suspended() || Battle()->Elapsed()<Available)
        return false;
    const bool bMimic=bSpreadResolved && Battle()->Elapsed()>=MimicDue;
    if (Ability==EGTags::AbilityMimic) return bMimic;
    return !bMimic && Ability==EGTags::AbilitySpread && Battle()->Elapsed()>=SpreadDue;
}

void UEGBossPhaseComponent::Completed(FGameplayTag Ability)
{
    if (!Current() || Phase!=EEGBossLife::Second) return;
    const float Now=Battle()->Elapsed();
    Available=Now+Tuning->Value(TEXT("SpecialSkillGapSeconds"));
    if (Ability==EGTags::AbilitySpread)
    {
        bSpreadResolved=true;
        SpreadDue=Now+Tuning->Value(TEXT("SpreadIntervalSeconds"));
    }
    if (Ability==EGTags::AbilityMimic) MimicDue=Now+Tuning->Value(TEXT("MimicIntervalSeconds"));
}

const UEGHeroDataAsset* UEGBossPhaseComponent::ChooseEcho()
{
    if (!Current()) return nullptr;
    TArray<const UEGHeroDataAsset*> Options;
    for (auto* Candidate:Battle()->Team(Unit->Team()==EEGTeam::Allies ? EEGTeam::Enemies : EEGTeam::Allies))
    {
        const auto& Spec=Candidate->Spec();
        if (Spec.OwnerId.IsValid() || Spec.Definition->Role!=EEGUnitRole::Hero ||
            Spec.Definition->Echo.Target==EEGEchoTarget::Disabled) continue;
        Options.AddUnique(Spec.Definition.Get());
    }
    if (Options.Num()>1) Options.Remove(Echo.Get());
    Echo=Options.IsEmpty() ? nullptr : Options[Selection.RandHelper(Options.Num())];
    return Echo.Get();
}

void UEGBossPhaseComponent::TickFight(float DeltaTime)
{
    if (!Current()) return;
    auto& Actor=*Unit.Get();
    const float Overtime=Battle()->Elapsed()-EGGameData::Balance().BossNormalRealSeconds;
    const int32 Level=Overtime<0.f ? 0 : 1+FMath::FloorToInt(Overtime/FMath::Max(.1f,Tuning->Value(TEXT("RageInterval"))));
    if (Level>Rage)
    {
        Rage=Level;
        FEGCombatEffects::Apply(Actor,Actor,UGE_EGPowerScale::StaticClass(),EGTags::StateBossEnraged,
            Rage*Tuning->Value(TEXT("RageBonus")),UGameplayEffect::INFINITE_DURATION);
        Trigger(TEXT("Rage"),float(Rage));
    }
    if (Phase!=EEGBossLife::Second || !Actor.CanAct()) return;
    auto* ASC=Actor.GetAbilitySystemComponent();
    if (ASC->HasMatchingGameplayTag(EGTags::Acting)) return;
    for (const auto Tag:TArray<FGameplayTag>{EGTags::AbilityMimic,EGTags::AbilitySpread})
        if (Ready(Tag) && ASC->TryActivateAbilitiesByTag(FGameplayTagContainer(Tag),false)) return;
}
