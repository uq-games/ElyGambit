#pragma once

#include "CoreMinimal.h"
#include "GameplayCueNotify_Burst.h"
#include "GameplayCueNotify_Looping.h"
#include "Subsystems/WorldSubsystem.h"
#include "EGCombatCue.generated.h"

class UNiagaraSystem;
class UNiagaraComponent;

UENUM(BlueprintType)
enum class EEGEffectOrigin : uint8 { Contact, Floor, Caster, Body, Attachment };

USTRUCT(BlueprintType)
struct ELYGAMBITPRESENTATION_API FEGCueAppearance
{
    GENERATED_BODY()
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) TObjectPtr<UNiagaraSystem> System;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) EEGEffectOrigin Origin=EEGEffectOrigin::Contact;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta=(ClampMin=".01")) float Scale=1.f;
    /** World radius for which this system was authored. Zero means no radius scaling. */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta=(ClampMin="0")) float ReferenceRadius=0.f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) float Height=0.f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta=(ClampMin=".01")) float Lifetime=1.5f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) bool bFollow=false;
};

DECLARE_MULTICAST_DELEGATE_TwoParams(FEGVisualEvent,FGameplayTag,UNiagaraComponent*);

/** One handle per spawn. An effect never controls the lifetime or geometry of its gameplay source. */
UCLASS()
class ELYGAMBITPRESENTATION_API UEGCueWorldSubsystem final : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    UNiagaraComponent* Spawn(AActor& Target,FGameplayTag Cue,const FEGCueAppearance& Appearance,
        const FGameplayCueParameters& Parameters,bool bContinuous);
    virtual void Tick(float DeltaSeconds) override;
    virtual TStatId GetStatId() const override;
    virtual void Deinitialize() override;
    void ClearRound();
    FEGVisualEvent OnSpawn;
private:
    struct FPlayback
    {
        TWeakObjectPtr<UNiagaraComponent> Effect;
        TWeakObjectPtr<USceneComponent> Anchor;
        FGuid Round;
        float Remaining=0.f;
        bool bLinked=false;
        bool bFrozen=false;
    };
    TArray<FPlayback> Playback;
};

UCLASS(Blueprintable)
class ELYGAMBITPRESENTATION_API UEGCombatBurst : public UGameplayCueNotify_Burst
{
    GENERATED_BODY()
public:
    UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="Visual") FEGCueAppearance Appearance;
    virtual bool OnExecute_Implementation(AActor* Target,const FGameplayCueParameters& Parameters) const override;
};

UCLASS(Blueprintable)
class ELYGAMBITPRESENTATION_API AEGCombatZone : public AGameplayCueNotify_Looping
{
    GENERATED_BODY()
public:
    AEGCombatZone();
    UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="Visual") FEGCueAppearance Appearance;
    virtual bool WhileActive_Implementation(AActor* Target,const FGameplayCueParameters& Parameters) override;
    virtual bool OnRemove_Implementation(AActor* Target,const FGameplayCueParameters& Parameters) override;
    virtual bool Recycle() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    void Stop();
    UPROPERTY(Transient) TObjectPtr<UNiagaraComponent> Active;
};
