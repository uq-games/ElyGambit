#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "Combat/EGCombatDamageInterceptor.h"
#include "Run/EGRunTypes.h"
#include "EGGameplayAbility.generated.h"

class AEGChessUnit;
class UEGBattleSubsystem;
class UAnimMontage;

/** The spec's source object is the actual authored ability set, also for independently granted rewards. */
UCLASS(Abstract)
class ELYGAMBITGAMEPLAY_API UEGLocalAbility : public UGameplayAbility
{
	GENERATED_BODY()
public:
	UEGLocalAbility();
	virtual void EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
							FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility,
							bool bWasCancelled) override final;
	AEGChessUnit* Unit() const;
	UEGBattleSubsystem* Battle() const;
	const UEGAbilitySet* Parameters() const;
	float Param(FName Key, float Fallback = 0.f) const;
	float TierParam(FName Key, float Fallback = 0.f) const;
	FGameplayTag CueFor(FName Key, FGameplayTag Fallback = {}) const;
	EEGTeam OpposingTeam() const;
	bool InRound() const;
	FGuid Round() const { return ActiveRound; }

protected:
	/** Invoked once on an unlocked ability, while the round and actor info are still available. */
	virtual void CleanupActivation(const FGameplayAbilityActorInfo& Info, bool bCancelled) {}
	bool IsFinishing() const { return bCleaningUp || bIsAbilityEnding; }
	FGuid ActiveRound;

private:
	bool bCleaningUp = false;
};

/** Event-driven abilities hold no actor ownership. The ability lease removes hooks even on a forced end. */
UCLASS(Abstract)
class ELYGAMBITGAMEPLAY_API UEGPassiveAbility : public UEGLocalAbility, public IEGCombatDamageInterceptor
{
	GENERATED_BODY()
public:
	UEGPassiveAbility();
	virtual void ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
								 FGameplayAbilityActivationInfo ActivationInfo,
								 const FGameplayEventData* Trigger) override;

protected:
	virtual void CleanupActivation(const FGameplayAbilityActorInfo& Info, bool bCancelled) override;
	virtual void BeginPassive() {}
	virtual void EndPassive() {}
	void Listen(int32 Priority, EEGDamageScope Scope = EEGDamageScope::Any, FGameplayTag Filter = {});
	void Track(AEGChessUnit& Target, FActiveGameplayEffectHandle Handle);
	bool AwardGold(FName Origin, int32 Amount);

private:
	uint64 Ticket = 0;
	TArray<TPair<TWeakObjectPtr<AEGChessUnit>, FActiveGameplayEffectHandle>> OwnedEffects;
};

/**
 * One activation owns one cast and one impact commitment. A montage notify carries the montage
 * identity. Worlds without a skeletal view drive the same event task using the simulation timeline.
 */
UCLASS(Abstract)
class ELYGAMBITGAMEPLAY_API UEGGameplayAbility : public UEGLocalAbility
{
	GENERATED_BODY()
public:
	UEGGameplayAbility();
	virtual bool CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
									const FGameplayTagContainer* SourceTags = nullptr,
									const FGameplayTagContainer* TargetTags = nullptr,
									FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;
	virtual bool CheckCost(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
						   FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;
	virtual void CommitExecute(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
							   FGameplayAbilityActivationInfo Activation) override;
	virtual void ApplyCost(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
						   FGameplayAbilityActivationInfo ActivationInfo) const override;
	virtual void ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
								 FGameplayAbilityActivationInfo ActivationInfo,
								 const FGameplayEventData* Trigger) override;

	AEGChessUnit* Target() const { return Focus.Get(); }
	int32 Stroke() const { return ActionIndex; }
	bool HasCommittedImpact() const { return bReleased; }
	bool IsUltimate() const { return bUltimate; }
	virtual FGameplayTag Action() const;
	/** Pure timing policy, shared by live playback and the catalog audit. */
	static float ActiveWindow(const UAnimMontage& Montage, const FEGActionClip& Entry);
	static float BoundedRate(float Desired, const FEGActionClip& Entry, bool bSkill, bool bExtreme);
	float PlaybackRate() const { return PlayRate; }
	FVector AimPoint() const { return Location; }
	UAnimMontage* ActiveClip() const { return Clip; }
	/** Queued notifies may arrive during natural blend-out after Montage_IsActive becomes false. */
	bool OwnsMontage(const UAnimSequenceBase* Montage, int32 Instance) const;

protected:
	virtual void CleanupActivation(const FGameplayAbilityActorInfo& Info, bool bCancelled) override;
	void ConfigureUltimate();
	virtual bool CanStart(const AEGChessUnit& Actor) const;
	virtual AEGChessUnit* SelectTarget(AEGChessUnit& Actor) const;
	virtual void BeginCast() {}
	virtual bool CanRelease(const AEGChessUnit& Actor, const AEGChessUnit* Victim) const { return true; }
	virtual void Release(AEGChessUnit& Actor, AEGChessUnit* Victim) {}
	virtual void FinishCast(bool bCancelled) {}
	virtual void OnAdditionalEvent(const FGameplayEventData& Event) {}
	virtual UAnimMontage* SelectClip(const FEGUnitPresentationProfile& Profile) const;
	float AdjustRate(const UAnimMontage* Montage, float Multiplier) const;
	void RetuneActiveClip(float InRate);
	virtual float RateFor(const UAnimMontage* Montage) const;
	virtual FName StartSection() const { return NAME_None; }
	virtual float SimulatedDuration() const;
	virtual FGameplayTag SimulatedEvent() const;
	virtual FGameplayTag ActionCue() const;
	virtual bool NeedsTarget() const { return true; }
	void StopCast(bool bCancel);
	UPROPERTY(Transient)
	TWeakObjectPtr<AEGChessUnit> Focus;
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> Clip;
	FVector Location = FVector::ZeroVector;
	int32 ActionIndex = 0;

private:
	UFUNCTION()
	void ReceiveEvent(FGameplayEventData Event);
	UFUNCTION()
	void SimulatedImpact();
	UFUNCTION()
	void MontageCompleted();
	UFUNCTION()
	void MontageInterrupted();
	UFUNCTION()
	void Watchdog();
	UFUNCTION()
	void RecoveryElapsed();
	bool PrepareClip(AEGChessUnit& Actor);
	void StartMontage(AEGChessUnit& Actor);
	void StartSimulation();
	void RequestRecovery();
	void RespectOvertime(const struct FEGPhaseClockView& Clock);
	FDelegateHandle ClockHandle;
	FEGActionClip Timing;
	double EarliestEnd = 0.;
	bool bRecoveryQueued = false;
	bool bSkillTiming = false;
	int32 MontageInstanceId = INDEX_NONE;
	int32 NextIndex = 0;
	float PaidCost = 0.f;
	float PlayRate = 1.f;
	bool bUltimate = false;
	bool bReleased = false;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_BasicAttack : public UEGGameplayAbility
{
	GENERATED_BODY()
protected:
	virtual void Release(AEGChessUnit& Actor, AEGChessUnit* Victim) override;
	virtual float BasicMultiplier() const;
	virtual FGameplayTag ActionCue() const override;
	virtual FGameplayTag SimulatedEvent() const override;
};

UCLASS(Abstract)
class ELYGAMBITGAMEPLAY_API UGA_Ultimate : public UEGGameplayAbility
{
	GENERATED_BODY()
public:
	UGA_Ultimate();
};
