#include "GAS/EGGameplayAbility.h"

#include "Abilities/Tasks/AbilityTask_WaitDelay.h"
#include "Abilities/Tasks/AbilityTask_WaitGameplayEvent.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimInstance.h"
#include "Board/EGBoardNavigationSubsystem.h"
#include "Board/EGChessUnit.h"
#include "Combat/EGBattleSubsystem.h"
#include "Combat/EGUnitAIComponent.h"
#include "EGGameplayTags.h"
#include "Engine/World.h"
#include "GAS/EGAttributeSet.h"
#include "GameplayAbilitySpec.h"
#include "Run/EGRunDirectorSubsystem.h"
#include "GAS/EGCombatEffects.h"

UEGGameplayAbility::UEGGameplayAbility()
{
	SetAssetTags(FGameplayTagContainer(EGTags::BasicAttack));
	ActivationOwnedTags.AddTag(EGTags::StateActingCast);
	ActivationBlockedTags.AddTag(EGTags::Acting);
	ActivationBlockedTags.AddTag(EGTags::StateReviving);
	ActivationBlockedTags.AddTag(EGTags::ControlStun);
	ActivationBlockedTags.AddTag(EGTags::ControlFreeze);
	ActivationBlockedTags.AddTag(EGTags::StateDisarmed);
	ActivationBlockedTags.AddTag(EGTags::StateCombatLocked);
}

void UEGGameplayAbility::ConfigureUltimate()
{
	bUltimate = true;
	SetAssetTags(FGameplayTagContainer(EGTags::Ultimate));
	CostGameplayEffectClass = UGE_EGUltimateCost::StaticClass();
	ActivationOwnedTags.AddTag(EGTags::Casting);
	ActivationBlockedTags.RemoveTag(EGTags::StateDisarmed);
	ActivationBlockedTags.AddTag(EGTags::ControlSilence);
	ActivationBlockedTags.AddTag(EGTags::StateControlTaunt);
}

UGA_Ultimate::UGA_Ultimate()
{
	ConfigureUltimate();
}

FGameplayTag UEGGameplayAbility::Action() const
{
	return bUltimate ? EGTags::Ultimate : EGTags::BasicAttack;
}

bool UEGGameplayAbility::CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
											const FGameplayTagContainer* SourceTags,
											const FGameplayTagContainer* TargetTags,
											FGameplayTagContainer* Failures) const
{
	const auto* Actor = Info ? Cast<AEGChessUnit>(Info->AvatarActor.Get()) : nullptr;
	if (!Actor || !Actor->CanAct() || !CanStart(*Actor))
	{
		return false;
	}
	const auto* Service = Actor->GetWorld()->GetSubsystem<UEGBattleSubsystem>();
	return Service && Service->Running() && !Service->Suspended() && Actor->Round() == Service->RoundId() &&
		   Super::CanActivateAbility(Handle, Info, SourceTags, TargetTags, Failures);
}

bool UEGGameplayAbility::CanStart(const AEGChessUnit& Actor) const
{
	return bUltimate || Actor.Attributes().GetAttackSpeed() > 0.f;
}

bool UEGGameplayAbility::CheckCost(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
								   FGameplayTagContainer* Failures) const
{
	if (!bUltimate)
	{
		return Super::CheckCost(Handle, Info, Failures);
	}
	const auto* Actor = Info ? Cast<AEGChessUnit>(Info->AvatarActor.Get()) : nullptr;
	return Actor && Actor->Attributes().GetMaxMana() > 0.f &&
		   Actor->Attributes().GetMana() >= Actor->Attributes().GetMaxMana();
}

void UEGGameplayAbility::CommitExecute(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
									   FGameplayAbilityActivationInfo Activation)
{
	if (!bUltimate)
	{
		Super::CommitExecute(Handle, Info, Activation);
		return;
	}

	// ApplyCost can synchronously dispatch a mana-change listener. Keep the
	// ability and its spec alive until the debit is known. GAS then runs any
	// queued cancellation, and finally broadcasts the commitment.
	FScopedTargetListLock Payment(*Info->AbilitySystemComponent.Get(), *this);
	const auto& Attributes = Unit()->Attributes();
	const float Before = Attributes.GetMana();
	Super::CommitExecute(Handle, Info, Activation);
	PaidCost = FMath::Max(0.f, Before - Attributes.GetMana());
}

void UEGGameplayAbility::ApplyCost(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
								   FGameplayAbilityActivationInfo Activation) const
{
	if (!bUltimate)
	{
		Super::ApplyCost(Handle, Info, Activation);
		return;
	}
	if (auto* Actor = Cast<AEGChessUnit>(Info->AvatarActor.Get()))
	{
		FEGCombatEffects::Mana(*Actor, *Actor, -Actor->Attributes().GetMaxMana(), UGE_EGUltimateCost::StaticClass());
	}
}

AEGChessUnit* UEGGameplayAbility::SelectTarget(AEGChessUnit& Actor) const
{
	if (bUltimate && Actor.Spec().Definition->TargetPolicy == EEGTargetPolicy::InjuredAlly)
	{
		AEGChessUnit* Best = &Actor;
		float Ratio = 1.f;
		for (auto* FriendUnit : Battle()->Team(Actor.Team()))
		{
			const float Health = FriendUnit->Attributes().GetHealth() / FriendUnit->Attributes().GetMaxHealth();
			if (FriendUnit->CanBeTargeted() && Health < Ratio)
			{
				Ratio = Health;
				Best = FriendUnit;
			}
		}
		return Best;
	}
	auto* Selected = Actor.Brain()->Target();
	if (IsValid(Selected) && Selected->Round() == Actor.Round() && Selected->CanBeTargeted())
	{
		return Selected;
	}
	return Battle()->Nearest(Actor, OpposingTeam());
}

FGameplayTag UEGGameplayAbility::SimulatedEvent() const
{
	return EGTags::EventAnimHit;
}

FGameplayTag UEGGameplayAbility::ActionCue() const
{
	return bUltimate ? CueFor(TEXT("Ultimate"), EGTags::GameplayCueCombatUltimate)
					 : CueFor(TEXT("Basic"), EGTags::GameplayCueCombatAttack);
}

void UEGGameplayAbility::ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
										 FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Trigger)
{
	auto* Actor = Unit();
	bReleased = false;
	PaidCost = 0.f;
	PlayRate = 1.f;
	Clip = nullptr;
	MontageInstanceId = INDEX_NONE;
	ActiveRound = Actor ? Actor->Round() : FGuid();
	if (!InRound())
	{
		StopCast(true);
		return;
	}
	Focus = SelectTarget(*Actor);
	if (!Focus.IsValid() && NeedsTarget())
	{
		StopCast(true);
		return;
	}
	auto* Navigation = Actor->GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>();
	auto* Selected = Focus.Get();
	if (Selected && Action() == EGTags::BasicAttack && !Navigation->InAttackRange(*Actor, *Selected))
	{
		StopCast(true);
		return;
	}
	Location = Selected ? Navigation->Contact(*Actor, *Selected) : Actor->GroundPosition();
	if (!CommitAbility(Handle, Info, Activation) || !InRound())
	{
		StopCast(true);
		return;
	}
	Navigation->Stop(*Actor);
	Actor->Face(Location);
	if (!PrepareClip(*Actor))
	{
		StopCast(true);
		return;
	}

	auto* Events = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(this, EGTags::EventAnim, nullptr, false, false);
	Events->EventReceived.AddDynamic(this, &UEGGameplayAbility::ReceiveEvent);
	Events->ReadyForActivation();
	BeginCast();
	if (!InRound())
	{
		return;
	}
	FEGCombatEffects::Cue(*Actor, *Actor, ActionCue(), float(ActionIndex), Location);
	if (!InRound())
	{
		return;
	}
	if (Clip)
	{
		StartMontage(*Actor);
	}
	else
	{
		StartSimulation();
	}
}

void UEGGameplayAbility::SimulatedImpact()
{
	if (!Clip && InRound())
	{
		FEGCombatEffects::Signal(*Unit(), *Unit(), SimulatedEvent(), 1.f, this);
	}
}

bool UEGGameplayAbility::OwnsMontage(const UAnimSequenceBase* Montage, int32 Instance) const
{
	return IsActive() && !IsFinishing() && Clip && Montage == Clip && Instance != INDEX_NONE &&
		   MontageInstanceId == Instance;
}

void UEGGameplayAbility::ReceiveEvent(FGameplayEventData Event)
{
	auto* Actor = Unit();
	if (!InRound() || IsFinishing() || Event.Instigator.Get() != Actor || Event.Target.Get() != Actor)
	{
		return;
	}
	if (Clip)
	{
		auto* ASC = Actor->GetAbilitySystemComponent();
		if (Event.OptionalObject.Get() != Clip || ASC->GetAnimatingAbility() != this ||
			!IsValid(Event.OptionalObject2.Get()))
		{
			return;
		}
	}
	else if (Event.OptionalObject.Get() != this)
	{
		return;
	}
	if (Event.EventTag == EGTags::EventCharge)
	{
		OnAdditionalEvent(Event);
		return;
	}
	if (Event.EventTag == EGTags::EventAnimFinish)
	{
		if (bReleased && !bRecoveryQueued)
		{
			OnAdditionalEvent(Event);
			if (InRound() && Clip)
			{
				RequestRecovery();
			}
		}
		return;
	}
	if (Event.EventTag != EGTags::EventAnimHit && Event.EventTag != EGTags::EventAnimLaunch)
	{
		return;
	}
	if (bReleased)
	{
		OnAdditionalEvent(Event);
		return;
	}
	auto* Victim = Focus.Get();
	if (Victim && (Victim->Round() != ActiveRound || !Victim->CanBeTargeted()))
	{
		Victim = nullptr;
	}
	if (!Victim && NeedsTarget())
	{
		StopCast(true);
		return;
	}
	if (!CanRelease(*Actor, Victim))
	{
		StopCast(true);
		return;
	}
	bReleased = true;
	++NextIndex;
	Battle()->CommitAction(TEGWriteKey<UEGGameplayAbility>(), *Actor, Action(), PaidCost);
	if (InRound())
	{
		Release(*Actor, Victim);
	}
}

void UEGGameplayAbility::MontageCompleted()
{
	if (InRound() && Clip && !bReleased)
	{
		UE_LOG(LogTemp, Error, TEXT("Gameplay montage completed without an impact event: %s"), *GetNameSafe(Clip));
	}
	if (Clip && bReleased && InRound())
	{
		RequestRecovery();
		return;
	}
	StopCast(!bReleased);
}

void UEGGameplayAbility::RequestRecovery()
{
	if (bRecoveryQueued || IsFinishing())
	{
		return;
	}
	bRecoveryQueued = true;
	// Slow attackers may play their natural follow-through, without granting extra attacks.
	const float Remaining = float(EarliestEnd - GetWorld()->GetTimeSeconds());
	if (Remaining > KINDA_SMALL_NUMBER)
	{
		auto* Wait = UAbilityTask_WaitDelay::WaitDelay(this, Remaining);
		Wait->OnFinish.AddDynamic(this, &ThisClass::RecoveryElapsed);
		Wait->ReadyForActivation();
		return;
	}
	RecoveryElapsed();
}

void UEGGameplayAbility::RecoveryElapsed()
{
	StopCast(!InRound() || !bReleased);
}

void UEGGameplayAbility::MontageInterrupted()
{
	StopCast(true);
}
void UEGGameplayAbility::Watchdog()
{
	StopCast(true);
}

void UEGGameplayAbility::StopCast(bool bCancel)
{
	if (IsActive() && !IsFinishing())
	{
		EndAbility(GetCurrentAbilitySpecHandle(), GetCurrentActorInfo(), GetCurrentActivationInfo(), false, bCancel);
	}
}

void UEGGameplayAbility::CleanupActivation(const FGameplayAbilityActorInfo& Info, bool bCancelled)
{
	if (ClockHandle.IsValid())
	{
		if (auto* Director = GetWorld() ? GetWorld()->GetSubsystem<UEGRunDirectorSubsystem>() : nullptr)
		{
			Director->OnClockChanged.Remove(ClockHandle);
		}
		ClockHandle.Reset();
	}
	if (!bCancelled && bReleased && Clip)
	{
		auto* Instance = Info.GetAnimInstance();
		auto* Current = Instance ? Instance->GetActiveInstanceForMontage(Clip) : nullptr;
		if (Current && Current->GetInstanceID() == MontageInstanceId)
		{
			// Guard reentrancy above: stopping a live clip can synchronously report an interrupt.
			Instance->Montage_Stop(FMath::Clamp(Timing.BlendOutOnFinish, 0.f, .4f), Clip);
		}
	}
	if (bCancelled && !bReleased && PaidCost > 0.f && InRound())
	{
		FEGCombatEffects::Mana(*Unit(), *Unit(), PaidCost, UGE_EGUltimateRefund::StaticClass());
	}
	PaidCost = 0.f;
	FinishCast(bCancelled);
	Focus.Reset();
	Clip = nullptr;
	MontageInstanceId = INDEX_NONE;
}
