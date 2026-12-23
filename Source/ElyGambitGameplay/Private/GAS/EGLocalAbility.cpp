#include "GAS/EGGameplayAbility.h"

#include "AbilitySystemComponent.h"
#include "Board/EGChessUnit.h"
#include "Combat/EGBattleSubsystem.h"
#include "EGGameplayTags.h"
#include "Engine/World.h"
#include "TimerManager.h"

UEGLocalAbility::UEGLocalAbility()
{
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalOnly;
	ReplicationPolicy = EGameplayAbilityReplicationPolicy::ReplicateNo;
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	bRetriggerInstancedAbility = false;
	ActivationRequiredTags.AddTag(EGTags::Combat);
	ActivationBlockedTags.AddTag(EGTags::Dead);
}

AEGChessUnit* UEGLocalAbility::Unit() const
{
	return Cast<AEGChessUnit>(GetAvatarActorFromActorInfo());
}

UEGBattleSubsystem* UEGLocalAbility::Battle() const
{
	auto* Owner = Unit();
	auto* World = Owner ? Owner->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UEGBattleSubsystem>() : nullptr;
}

const UEGAbilitySet* UEGLocalAbility::Parameters() const
{
	return Cast<UEGAbilitySet>(GetCurrentSourceObject());
}

float UEGLocalAbility::Param(FName Key, float Fallback) const
{
	const auto* Tuning = Parameters();
	return Tuning ? Tuning->Value(Key, Fallback) : Fallback;
}

float UEGLocalAbility::TierParam(FName Key, float Fallback) const
{
	const auto* Tuning = Parameters();
	return Tuning && Unit() ? Tuning->TierValue(Key, Unit()->Tier(), Fallback) : Fallback;
}

FGameplayTag UEGLocalAbility::CueFor(FName Key, FGameplayTag Fallback) const
{
	const auto* Tuning = Parameters();
	FGameplayTag Tag = Tuning ? Tuning->Cues.FindRef(Key) : FGameplayTag();
	return Tag.IsValid() ? Tag : Fallback;
}

EEGTeam UEGLocalAbility::OpposingTeam() const
{
	return Unit() && Unit()->Team() == EEGTeam::Enemies ? EEGTeam::Allies : EEGTeam::Enemies;
}

bool UEGLocalAbility::InRound() const
{
	auto* Owner = Unit();
	auto* Service = Battle();
	return IsActive() && Service && Service->Running() && Owner && Owner->IsFighting() && ActiveRound.IsValid() &&
		   Owner->Round() == ActiveRound && Service->RoundId() == ActiveRound;
}

void UEGLocalAbility::EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
								 FGameplayAbilityActivationInfo Activation, bool bReplicate, bool bCancelled)
{
	if (bCleaningUp || !IsEndAbilityValid(Handle, Info))
	{
		return;
	}

	// GAS queues a virtual EndAbility when its target list is locked. Defer
	// our cleanup too, so a queued call never sees a half-ended activation.
	if (ScopeLockCount == 0)
	{
		TGuardValue<bool> Guard(bCleaningUp, true);
		CleanupActivation(*Info, bCancelled);
		ActiveRound.Invalidate();
	}
	Super::EndAbility(Handle, Info, Activation, bReplicate, bCancelled);
}

UEGPassiveAbility::UEGPassiveAbility()
{
	SetAssetTags(FGameplayTagContainer(EGTags::AbilityPassive));
}

void UEGPassiveAbility::ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
										FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Trigger)
{
	ActiveRound = Unit() ? Unit()->Round() : FGuid();
	if (!InRound() || !CommitAbility(Handle, Info, Activation))
	{
		EndAbility(Handle, Info, Activation, false, true);
		return;
	}
	if (InRound())
	{
		BeginPassive();
	}
}

void UEGPassiveAbility::Listen(int32 Priority, EEGDamageScope Scope, FGameplayTag Filter)
{
	if (!InRound())
	{
		return;
	}
	auto& Pipeline = Battle()->Interceptors();
	if (Ticket)
	{
		Pipeline.Remove(Ticket);
	}
	Ticket = Pipeline.Register(*this, Priority, *Unit(), Scope, Filter);
}

bool UEGPassiveAbility::AwardGold(FName Origin, int32 Amount)
{
	return InRound() && Battle()->Earn(TEGWriteKey<UEGPassiveAbility>(), *Unit(), Origin, Amount);
}

void UEGPassiveAbility::Track(AEGChessUnit& Target, FActiveGameplayEffectHandle Handle)
{
	if (!Handle.IsValid())
	{
		return;
	}
	OwnedEffects.RemoveAll(
		[](const auto& Pair)
		{ return !Pair.Key.IsValid() || !Pair.Key->GetAbilitySystemComponent()->GetActiveGameplayEffect(Pair.Value); });
	OwnedEffects.Emplace(&Target, Handle);
}

void UEGPassiveAbility::CleanupActivation(const FGameplayAbilityActorInfo&, bool)
{
	if (auto* Service = Battle())
	{
		Service->Interceptors().Remove(Ticket);
		Service->OnSimulationStep.RemoveAll(this);
		Service->OnEntered.RemoveAll(this);
		Service->OnEliminated.RemoveAll(this);
		Service->OnAction.RemoveAll(this);
		Service->OnCombatResolved.RemoveAll(this);
		Service->OnResolved.RemoveAll(this);
	}
	Ticket = 0;
	if (auto* World = GetWorld())
	{
		World->GetTimerManager().ClearAllTimersForObject(this);
	}
	EndPassive();
	auto Previous = MoveTemp(OwnedEffects);
	for (const auto& Pair : Previous)
	{
		if (auto* Target = Pair.Key.Get(); Target && Target->Round() == ActiveRound)
		{
			Target->GetAbilitySystemComponent()->RemoveActiveGameplayEffect(Pair.Value);
		}
	}
}
