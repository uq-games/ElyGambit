#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "Run/EGRunTypes.h"
#include "EGAvatarComponent.generated.h"

class AEGChessUnit;
class FEGAvatarRig;
class UEGHeroDataAsset;
class UAnimMontage;
class UEGAudioSubsystem;
struct FGameplayEventData;
struct FAbilityEndedData;

/** Observes a unit across preparation, battle and settlement. The unit owns the only ASC and body. */
UCLASS(Transient)
class ELYGAMBITPRESENTATION_API UEGAvatarComponent final : public UActorComponent
{
    GENERATED_BODY()
public:
    UEGAvatarComponent();
    static UEGAvatarComponent* Observe(AEGChessUnit& Owner);
    bool Refresh();
    bool Ready() const;
    int32 VisibleParts() const;
    void React();
    virtual void TickComponent(float Seconds,ELevelTick Type,FActorComponentTickFunction* Tick) override;
    virtual void EndPlay(EEndPlayReason::Type Reason) override;
private:
    void HandleChange(AEGChessUnit& Actor);
    void OnAnimEvent(FGameplayTag Event,const FGameplayEventData* Data);
    void OnAction(AEGChessUnit& Owner,FGameplayTag Action);
    void OnEnded(const FAbilityEndedData& End);
    void OnDepart(AEGChessUnit& Actor);
    void BoardCue(FGameplayTag Cue);
    void UpdateParts(float Seconds);
    UEGAudioSubsystem* Sound() const;
    FDelegateHandle EventHandle;
    TSharedPtr<FEGAvatarRig> Rig;
    UPROPERTY(Transient) TObjectPtr<UEGHeroDataAsset> Definition;
    UPROPERTY(Transient) TObjectPtr<UAnimMontage> Entrance;
    TWeakObjectPtr<AEGChessUnit> Model;
    FIntPoint Cell=FIntPoint(INDEX_NONE,INDEX_NONE);
    EEGUnitMode PreviousMode=EEGUnitMode::Preparation;
    int32 Level=0;
    float DeathElapsed=0.f;
    float MotionTime=0.f;
    float RestZ=0.f;
    bool bWasDead=false;
};
