#pragma once

#include "CoreMinimal.h"
#include "Combat/EGCombatResolution.h"
#include "GameFramework/Actor.h"
#include "Run/EGRunTypes.h"
#include "EGCombatObject.generated.h"

class UEGBattleSubsystem;
class AEGChessUnit;

/** Simulation-owned projectiles, telegraphs and fields. Their lifetime cannot cross a round boundary. */
UCLASS(Abstract,NotBlueprintable,Transient)
class ELYGAMBITGAMEPLAY_API AEGCombatObject : public AActor
{
    GENERATED_BODY()
public:
    AEGCombatObject();
    void Initialize(TEGWriteKey<UEGBattleSubsystem>,AEGChessUnit& InOwner);
    void Advance(TEGWriteKey<UEGBattleSubsystem>,float DeltaTime);
    AEGChessUnit* Source() const;
    FGuid Round() const { return RoundId; }
    float Age() const { return Elapsed; }
    UEGBattleSubsystem* Battle() const;
    void ShowZone(FGameplayTag Cue,float Magnitude,FVector Center);
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
protected:
    virtual void Step(float DeltaTime) {}
    EEGTeam Opponents() const;
    bool bPersistAfterDeath=false;
private:
    UPROPERTY(Transient) TWeakObjectPtr<AEGChessUnit> Caster;
    FGameplayTag ActiveZone;
    FGuid RoundId;
    float Elapsed=0.f;
};

DECLARE_DELEGATE_ThreeParams(FEGOnArrival,AEGChessUnit&,AEGChessUnit*,FVector);

UCLASS()
class ELYGAMBITGAMEPLAY_API AEGCombatProjectile final : public AEGCombatObject
{
    GENERATED_BODY()
public:
    void Launch(AEGChessUnit& Target,float Seconds,const FEGDamageRequest& Request,float Radius=0.f,
        FGameplayTag Cue={},FEGOnArrival Arrived={},bool bHoming=true);
    AEGChessUnit* Target() const { return Tracking.Get(); }
    float Progress() const;
    float Duration() const { return Flight; }
    FVector Aim() const { return Destination; }
    FGameplayTag TrailCue() const { return Trail; }
protected:
    virtual void Step(float DeltaTime) override;
private:
    UPROPERTY(Transient) TWeakObjectPtr<AEGChessUnit> Tracking;
    FEGDamageRequest Damage;
    FEGOnArrival OnArrival;
    FVector Start=FVector::ZeroVector;
    FVector Destination=FVector::ZeroVector;
    FGameplayTag Trail;
    float Flight=.3f;
    float Splash=0.f;
    bool bTrack=true;
    bool bLaunched=false;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API AEGDamageField : public AEGCombatObject
{
    GENERATED_BODY()
public:
    void Configure(float Delay,float Every,int32 Count,float EffectRadius,const FEGDamageRequest& Request,
        FGameplayTag Warning={},FGameplayTag Pulse={},bool bPersist=false);
    float Radius() const { return Range; }
    int32 Remaining() const { return Pulses; }
    float TimeToPulse() const { return FMath::Max(0.f,Next-Age()); }
    FGameplayTag WarningCue() const { return Telegraph; }
protected:
    virtual void Step(float DeltaTime) override;
    virtual void ApplyPulse(AEGChessUnit& CasterUnit);
    FEGDamageRequest Damage;
    FGameplayTag Telegraph;
    FGameplayTag Impact;
    float Range=0.f;
    float Next=0.f;
    float Period=1.f;
    int32 Pulses=0;
};
