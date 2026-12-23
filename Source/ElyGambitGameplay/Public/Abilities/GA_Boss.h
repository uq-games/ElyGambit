#pragma once

#include "CoreMinimal.h"
#include "GAS/EGGameplayAbility.h"
#include "GA_Boss.generated.h"

class UEGBossPhaseComponent;

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Boss_Phases final : public UEGPassiveAbility
{
	GENERATED_BODY()
	virtual void BeginPassive() override;
	virtual void EndPassive() override;
	UPROPERTY(Transient)
	TObjectPtr<UEGBossPhaseComponent> Machine;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Boss_Pulse final : public UGA_Ultimate
{
	GENERATED_BODY()
	virtual bool CanStart(const AEGChessUnit& Actor) const override;
	virtual void Release(AEGChessUnit& Actor, AEGChessUnit* Victim) override;
};

/** Timed telegraphs are cancellable gameplay tasks and use their original ground target. */
UCLASS(Abstract)
class ELYGAMBITGAMEPLAY_API UGA_Boss_Invocation : public UEGLocalAbility
{
	GENERATED_BODY()
public:
	UGA_Boss_Invocation();
	virtual bool CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
									const FGameplayTagContainer* SourceTags = nullptr,
									const FGameplayTagContainer* TargetTags = nullptr,
									FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;
	virtual void ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
								 FGameplayAbilityActivationInfo ActivationInfo,
								 const FGameplayEventData* Trigger) override;
	virtual void EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
							FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility,
							bool bWasCancelled) override;

protected:
	virtual float Warn(UEGBossPhaseComponent& Phase) { return 0.f; }
	virtual void Resolve(UEGBossPhaseComponent& Phase) {}
	FVector Center = FVector::ZeroVector;
	float Radius = 0.f;
	FGameplayTag Action;
	FGameplayTag ActiveZone;
	// Visual recipients only. Resolve always recomputes the authoritative live target set.
	TArray<TWeakObjectPtr<AEGChessUnit>> WarningRecipients;

private:
	UFUNCTION()
	void Impact();
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Boss_Spread final : public UGA_Boss_Invocation
{
	GENERATED_BODY()
public:
	UGA_Boss_Spread();

private:
	virtual float Warn(UEGBossPhaseComponent& Phase) override;
	virtual void Resolve(UEGBossPhaseComponent& Phase) override;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Boss_Mimic final : public UGA_Boss_Invocation
{
	GENERATED_BODY()
public:
	UGA_Boss_Mimic();

private:
	virtual float Warn(UEGBossPhaseComponent& Phase) override;
	virtual void Resolve(UEGBossPhaseComponent& Phase) override;
	FEGEchoPattern Pattern;
	float MarkerRadius = 0.f;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Elite_Copy final : public UEGPassiveAbility
{
	GENERATED_BODY()
	virtual void BeginPassive() override;
	void OnAction(AEGChessUnit& Actor, FGameplayTag Tag);
	virtual void AfterDamage(AEGChessUnit& From, AEGChessUnit& To, const FEGCombatResolution& Hit) override;
};
