#pragma once

#include "CoreMinimal.h"
#include "Combat/EGCombatObject.h"
#include "GAS/EGGameplayAbility.h"
#include "GA_Human.generated.h"

/** A charge traverses a fixed lane. Damage is resolved once per crossed actor, even on a long frame. */
UCLASS()
class ELYGAMBITGAMEPLAY_API AEGCrystalArrow final : public AEGCombatObject
{
    GENERATED_BODY()
public:
    void Shoot(FVector To,const UEGAbilitySet& Tuning);
private:
    virtual void Step(float DeltaTime) override;
    FVector Direction=FVector::ForwardVector;
    float Speed=0.f,Width=0.f,Lifetime=0.f,Scale=0.f;
    TSet<FGuid> Hit;
};

/** The last two contacts may outlive a completed attack. They never outlive the form. */
UCLASS()
class ELYGAMBITGAMEPLAY_API AEGOriginStrike final : public AEGCombatObject
{
    GENERATED_BODY()
public:
    void Begin(AEGChessUnit& Main,const UEGAbilitySet& Tuning,float Rate);
private:
    virtual void Step(float DeltaTime) override;
    void Impact(float Fraction);
    struct FContact
    {
        TWeakObjectPtr<AEGChessUnit> Target;
        float Scale=0.f;
        bool bPrimary=false;
    };
    TArray<FContact> Contacts;
    float Period=0.f;
    int32 Count=0;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API AEGStarSeaField final : public AEGCombatObject
{
    GENERATED_BODY()
public:
    void Begin(float Seconds,FGameplayTag FieldCue);
    float Remaining() const { return FMath::Max(0.f,Duration-Age()); }
private:
    virtual void Step(float DeltaTime) override;
    float Duration=0.f;
    bool bRequested=false;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Human_CrystalMirror final : public UEGPassiveAbility
{
    GENERATED_BODY()
public:
    static UGA_Human_CrystalMirror* Get(const AEGChessUnit& Actor);
    void Refill();
    void ReturnToBow();
    void BeginOrigin();
    bool InOrigin() const;
    int32 Index() const;
    void Advance();
private:
    virtual void BeginPassive() override;
    virtual void EndPassive() override;
    int32 Interval() const;
    int32 Counter=0;
    UPROPERTY(Transient) TWeakObjectPtr<AEGStarSeaField> StarSea;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Human_BowCharge final : public UGA_BasicAttack
{
    GENERATED_BODY()
    virtual bool CanStart(const AEGChessUnit& Actor) const override;
    virtual UAnimMontage* SelectClip(const FEGUnitPresentationProfile& Profile) const override;
    virtual float RateFor(const UAnimMontage* Montage) const override;
    virtual FName StartSection() const override;
    virtual void OnAdditionalEvent(const FGameplayEventData& Event) override;
    virtual void BeginCast() override;
    virtual void Release(AEGChessUnit& Actor,AEGChessUnit* Victim) override;
    int32 Slot=0;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Human_OriginTransform final : public UGA_ProtectedUltimate
{
    GENERATED_BODY()
    virtual bool CanStart(const AEGChessUnit& Actor) const override;
    virtual bool NeedsTarget() const override { return false; }
    virtual UAnimMontage* SelectClip(const FEGUnitPresentationProfile& Profile) const override;
    virtual void BeginCast() override;
    virtual void Release(AEGChessUnit& Actor,AEGChessUnit* Victim) override;
    virtual void FinishCast(bool bCancelled) override;
    FGuid PresentationToken;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Human_Finisher final : public UEGGameplayAbility
{
    GENERATED_BODY()
public:
    UGA_Human_Finisher();
    virtual FGameplayTag Action() const override;
private:
    virtual bool NeedsTarget() const override { return false; }
    virtual UAnimMontage* SelectClip(const FEGUnitPresentationProfile& Profile) const override;
    virtual float RateFor(const UAnimMontage* Montage) const override;
    virtual FGameplayTag ActionCue() const override;
    virtual void Release(AEGChessUnit& Actor,AEGChessUnit* Victim) override;
    virtual void FinishCast(bool bCancelled) override;
};
