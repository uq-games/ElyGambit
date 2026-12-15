#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AbilitySystemInterface.h"
#include "GameplayTagContainer.h"
#include "EGSettlementDirector.generated.h"

class AEGChessBoard;
class ALevelSequenceActor;
class FEGAvatarRig;
class UAbilitySystemComponent;
class UEGHeroDataAsset;
class UEGAudioSubsystem;
class ULevelSequencePlayer;
class USkeletalMeshComponent;
class UAnimSequence;
struct FEGRoundReceipt;

UENUM(BlueprintType)
enum class EEGSettlementState : uint8 { Waiting, Challenge, InFlight, Impact, Recover, Complete };

/** Two cosmetic chess masters. A receipt is immutable, the scene cannot change its result. */
UCLASS(Transient)
class ELYGAMBITPRESENTATION_API AEGSettlementDirector final : public AActor, public IAbilitySystemInterface
{
    GENERATED_BODY()
public:
    AEGSettlementDirector();
    virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override {return Effects;}
    virtual void EndPlay(EEndPlayReason::Type Reason) override;
    virtual void Tick(float Seconds) override;
    bool SetStage(const AEGChessBoard& Board);
    void Reveal();
    USkeletalMeshComponent* StationBody(bool bPlayer) const;
    void Expose(bool bPlayer,bool bArrivalEffect);
    bool Play(const FEGRoundReceipt& Result);
    void Stop();
    bool Skip();
    EEGSettlementState State() const {return Current;}
    void Address(UAnimSequence* Animation);
    FVector Focus() const;
    FVector Facing() const;
    int32 Impacts() const {return HitCount;}
private:
    struct FMaster
    {
        TSharedPtr<FEGAvatarRig> Rig;
        TWeakObjectPtr<USkeletalMeshComponent> Body;
        TWeakObjectPtr<UEGHeroDataAsset> Form;
        float Height() const;
        void Update(bool bAttacking);
        void PlayClip(UAnimSequence* Clip);
    };
    bool Bind(FMaster& Out,USkeletalMeshComponent& Mesh,UEGHeroDataAsset* Form,FVector Point,FVector Aim);
    void Launch();
    void Strike();
    void ReleasePlayer();
    UFUNCTION() void Complete();
    void Effect(FGameplayTag Tag,const FVector& Point,USceneComponent* Anchor=nullptr);
    UPROPERTY(VisibleAnywhere) TObjectPtr<USkeletalMeshComponent> PlayerBody;
    UPROPERTY(VisibleAnywhere) TObjectPtr<USkeletalMeshComponent> OpponentBody;
    UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Projectile;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UAbilitySystemComponent> Effects;
    UPROPERTY(Transient) TObjectPtr<ULevelSequencePlayer> Sequence;
    UPROPERTY(Transient) TObjectPtr<ALevelSequenceActor> SequenceActor;
    FMaster Friendly;
    FMaster Hostile;
    TWeakObjectPtr<UEGAudioSubsystem> Audio;
    EEGSettlementState Current=EEGSettlementState::Waiting;
    double ShootAt=0.;
    double ImpactAt=0.;
    double RecoverAt=0.;
    FVector From=FVector::ZeroVector;
    FVector To=FVector::ZeroVector;
    FGuid Round;
    bool bPlayerWon=false;
    int32 HitCount=0;
};
