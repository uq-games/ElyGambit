#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Combat/EGCombatDamageInterceptor.h"
#include "Combat/EGCombatObject.h"
#include "EGBossPhaseComponent.generated.h"

class UEGAbilitySet;
class UGA_Boss_Phases;

UENUM(BlueprintType)
enum class EEGBossLife : uint8 { Inactive, First, Barrier, Second };

/** A destructible world object. Its own surface is the melee contact point during this interval. */
UCLASS()
class ELYGAMBITGAMEPLAY_API AEGCorruptionBarrier final : public AEGCombatObject
{
    GENERATED_BODY()
public:
    bool Raise(float HitPoints,float Seconds,float HalfDepth);
    float Absorb(float Amount);
    float Health() const { return Current; }
    float MaxHealth() const { return Capacity; }
    float Remaining() const { return FMath::Max(0.f,Lifetime-Age()); }
    void Lower();
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    virtual void Step(float DeltaTime) override;
    float Capacity=0.f;
    float Current=0.f;
    float Lifetime=0.f;
};

/** Gameplay only. State publication follows resolution so a nested proc cannot skip a life. */
UCLASS()
class ELYGAMBITGAMEPLAY_API UEGBossPhaseComponent final : public UActorComponent, public IEGCombatDamageInterceptor
{
    GENERATED_BODY()
public:
    void Start(TEGWriteKey<UGA_Boss_Phases>,const UEGAbilitySet& Rules);
    void Stop();
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    EEGBossLife Life() const { return Phase; }
    float OpeningHealth() const { return FirstHealth; }
    AEGCorruptionBarrier* Wall() const { return Divider.Get(); }
    virtual void InterceptDamage(AEGChessUnit& From,AEGChessUnit& To,FEGDamageEvaluation& Hit) override;
    virtual void AfterDamage(AEGChessUnit& From,AEGChessUnit& To,const FEGCombatResolution& Hit) override;
    void Expired(TEGWriteKey<AEGCorruptionBarrier>,const AEGCorruptionBarrier& Expected);
    void RememberPulse(AEGDamageField& Field) { Pulse=&Field; }
    bool PulsePending() const { return Pulse.IsValid(); }
    bool Ready(FGameplayTag Ability) const;
    void Completed(FGameplayTag Ability);
    const UEGHeroDataAsset* ChooseEcho();
    const UEGHeroDataAsset* LastEcho() const { return Echo.Get(); }
private:
    void TickFight(float DeltaTime);
    bool Current() const;
    void EnterBarrier();
    void BeginSecond(bool bBroken);
    void RefillLife(float Health);
    void Mark(AEGChessUnit& Target);
    void Trigger(FName Key,float Value=0.f);
    UEGBattleSubsystem* Battle() const;
    UPROPERTY(Transient) TWeakObjectPtr<AEGChessUnit> Unit;
    UPROPERTY(Transient) TWeakObjectPtr<AEGCorruptionBarrier> Divider;
    UPROPERTY(Transient) TWeakObjectPtr<AEGDamageField> Pulse;
    UPROPERTY(Transient) TWeakObjectPtr<const UEGHeroDataAsset> Echo;
    UPROPERTY(Transient) TObjectPtr<const UEGAbilitySet> Tuning;
    EEGBossLife Phase=EEGBossLife::Inactive;
    FGuid Round;
    uint64 Ticket=0;
    int32 Rage=0;
    float FirstHealth=0.f,SecondHealth=0.f;
    float SpreadDue=0.f,MimicDue=0.f,Available=0.f;
    bool bPending=false;
    bool bSpreadResolved=false;
    FRandomStream Selection;
};
