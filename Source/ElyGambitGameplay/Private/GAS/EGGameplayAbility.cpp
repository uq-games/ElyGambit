#include "GAS/EGGameplayAbility.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Abilities/Tasks/AbilityTask_WaitDelay.h"
#include "Abilities/Tasks/AbilityTask_WaitGameplayEvent.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimInstance.h"
#include "Board/EGBoardNavigationSubsystem.h"
#include "Board/EGChessUnit.h"
#include "Combat/EGBattleSubsystem.h"
#include "Combat/EGUnitAIComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "EGGameplayTags.h"
#include "Engine/World.h"
#include "GAS/EGAttributeSet.h"
#include "GameplayTagAssetInterface.h"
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

UAnimMontage* UEGGameplayAbility::SelectClip(const FEGUnitPresentationProfile& Profile) const
{
	const auto& Rotation = bUltimate ? Profile.UltimateSequence : Profile.AttackSequence;
	if (Rotation.IsValidIndex(ActionIndex))
	{
		if (auto* ClipAsset = Rotation[ActionIndex].Montage.Get())
		{
			return ClipAsset;
		}
	}
	return (bUltimate ? Profile.SkillMontage : Profile.AttackMontage).Get();
}

float UEGGameplayAbility::ActiveWindow(const UAnimMontage& Montage, const FEGActionClip& Entry)
{
	const float Length = Montage.GetPlayLength();
	if (Entry.ActiveWindowSeconds > 0.f)
	{
		return FMath::Min(Length, Entry.ActiveWindowSeconds);
	}
	// The notify implementation is in Presentation. Only consume its native GameplayTags interface.
	float First = BIG_NUMBER;
	for (const auto& Event : Montage.Notifies)
	{
		const auto* Tags = Cast<IGameplayTagAssetInterface>(Event.Notify.Get());
		if (Tags && Tags->HasMatchingGameplayTag(EGTags::EventAnimFinish) && Event.GetTime() > 0.f)
		{
			First = FMath::Min(First, Event.GetTime());
		}
	}
	return First <= Length ? First : FMath::Min(Length, 1.35f);
}

float UEGGameplayAbility::BoundedRate(float Desired, const FEGActionClip& Entry, bool bSkill, bool bExtreme)
{
	const float Ceiling = bSkill ? 1.45f : bExtreme ? 2.25f : 2.05f;
	const float Limit = bExtreme && FMath::IsNearlyEqual(Entry.MaxPlayRate, 2.05f) ? Ceiling : Entry.MaxPlayRate;
	const float Max = FMath::Clamp(Limit, .9f, Ceiling);
	return FMath::Clamp(Desired, FMath::Clamp(Entry.MinPlayRate, .9f, Max), Max);
}

float UEGGameplayAbility::AdjustRate(const UAnimMontage* Montage, float Multiplier) const
{
	const auto* Owner = Unit();
	if (!Owner || !Montage)
	{
		return 1.f;
	}
	const auto* Director = Owner->GetWorld()->GetSubsystem<UEGRunDirectorSubsystem>();
	const float Speed = Owner->Attributes().GetAttackSpeed();
	const FEGPhaseClockView Clock = Director ? Director->Time() : FEGPhaseClockView();
	const bool bExtreme = Speed >= 1.85f || Clock.bOvertime;
	const float Window = ActiveWindow(*Montage, Timing);
	const float Desired = bSkillTiming
		? FMath::Clamp(Owner->Spec().Definition->PresentationProfile.UltimatePlaybackRate, Window / 3.16f, Window / 1.8f)
		: Window * Speed;
	const float Bounded = BoundedRate(Desired * Multiplier, Timing, bSkillTiming, bExtreme);
	// The phase clock already accelerates the world. Don't multiply the screen-space cap twice.
	const float Rate = Clock.bOvertime ? FMath::Min(Bounded, (bSkillTiming ? 1.45f : 2.25f) /
															FMath::Max(1.f, Clock.Speed)) : Bounded;
	return Rate / FMath::Max(.01f, Montage->RateScale);
}

void UEGGameplayAbility::RetuneActiveClip(float InRate)
{
	auto* Actor = Unit();
	auto* ASC = Actor ? Actor->GetAbilitySystemComponent() : nullptr;
	auto* Anim = Actor ? Actor->GetMesh()->GetAnimInstance() : nullptr;
	const auto* Current = Anim && Clip ? Anim->GetActiveInstanceForMontage(Clip) : nullptr;
	if (Current && ASC && ASC->GetAnimatingAbility() == this &&
		OwnsMontage(Clip, Current->GetInstanceID()) && FMath::IsFinite(InRate) && InRate > 0.f)
	{
		PlayRate = InRate;
		ASC->CurrentMontageSetPlayRate(PlayRate);
	}
}

void UEGGameplayAbility::RespectOvertime(const FEGPhaseClockView& Clock)
{
	// A charge or combo can cross the transition. Apply the screen-space ceiling to that
	// exact montage instance as well as casts started after the transition.
	if (!Clock.bOvertime || Clock.Speed <= 1.f || !Clip || !InRound()) return;
	const float Ceiling = bSkillTiming ? 1.45f : 2.25f;
	const float Limit = Ceiling / FMath::Max(.01f, Clock.Speed * Clip->RateScale);
	if (PlayRate > Limit) RetuneActiveClip(Limit);
}

float UEGGameplayAbility::RateFor(const UAnimMontage* Montage) const
{
	return AdjustRate(Montage, 1.f);
}

float UEGGameplayAbility::SimulatedDuration() const
{
	return bUltimate ? Param(TEXT("CastSeconds"), 1.f) : 1.f / FMath::Max(.05f, Unit()->Attributes().GetAttackSpeed());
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
	bEnding = false;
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
	Location = Focus.IsValid()
				   ? Actor->GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->Contact(*Actor, *Focus.Get())
				   : Actor->GroundPosition();
	if (Action() == EGTags::BasicAttack && Focus.IsValid())
	{
		if (!Actor->GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->InAttackRange(*Actor, *Focus.Get()))
		{
			StopCast(true);
			return;
		}
	}
	const float Before = Actor->Attributes().GetMana();
	if (!CommitAbility(Handle, Info, Activation))
	{
		StopCast(true);
		return;
	}
	if (bUltimate)
	{
		PaidCost = FMath::Max(0.f, Before - Actor->Attributes().GetMana());
	}
	if (!InRound())
	{
		StopCast(true);
		return;
	}
	Actor->GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->Stop(*Actor);
	Actor->Face(Location);
	const auto& Profile = Actor->Spec().Definition->PresentationProfile;
	const auto& Rotation = bUltimate ? Profile.UltimateSequence : Profile.AttackSequence;
	ActionIndex = NextIndex % FMath::Max(1, Rotation.Num());
	const bool bHasView = Actor->GetMesh()->GetAnimInstance() != nullptr;
	Clip = bHasView ? SelectClip(Profile) : nullptr;
	if (bHasView && !Clip)
	{
		UE_LOG(LogTemp, Error, TEXT("Missing action montage for %s (%s)"), *GetNameSafe(Actor->Spec().Definition),
			   *Action().ToString());
		StopCast(true);
		return;
	}
	// A form or seat can select a different clip from the sequential stroke.
	Timing = {};
	bRecoveryQueued = false;
	bSkillTiming = bUltimate || Action() == EGTags::AbilityFinisher;
	EarliestEnd = GetWorld()->GetTimeSeconds();
	if (Clip)
	{
		const auto& Sequence = bSkillTiming ? Profile.UltimateSequence : Profile.AttackSequence;
		if (const auto* Match = Sequence.FindByPredicate([this](const FEGActionClip& Item)
			{ return Item.Montage.Get() == Clip; }))
		{
			Timing = *Match;
		}
		if (bSkillTiming && Actor->Spec().Definition->Role == EEGUnitRole::Hero)
		{
			EarliestEnd += 1.8;
		}
		else if (!bSkillTiming)
		{
			EarliestEnd += 1.f / FMath::Max(.05f, Actor->Attributes().GetAttackSpeed());
		}
	}
	PlayRate = RateFor(Clip);
	auto* Events = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(this, EGTags::EventAnim, nullptr, false, false);
	Events->EventReceived.AddDynamic(this, &UEGGameplayAbility::ReceiveEvent);
	Events->ReadyForActivation();
	BeginCast();
	if (!InRound())
	{
		return;
	}
	FEGCombatEffects::Cue(*Actor, *Actor, ActionCue(), float(ActionIndex), Location);
	if (Clip)
	{
		auto* Montage = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
			this, NAME_None, Clip, PlayRate, StartSection(), true, 1.f, 0.f, true);
		Montage->OnCompleted.AddDynamic(this, &UEGGameplayAbility::MontageCompleted);
		Montage->OnCancelled.AddDynamic(this, &UEGGameplayAbility::MontageInterrupted);
		Montage->OnInterrupted.AddDynamic(this, &UEGGameplayAbility::MontageInterrupted);
		const float MaxWait = FMath::Max(float(EarliestEnd - GetWorld()->GetTimeSeconds()),
											Clip->GetPlayLength() / .9f) + 2.f;
		auto* Timeout = UAbilityTask_WaitDelay::WaitDelay(this, MaxWait);
		Timeout->OnFinish.AddDynamic(this, &UEGGameplayAbility::Watchdog);
		Timeout->ReadyForActivation();
		Montage->ReadyForActivation();
		if (IsActive() && Actor->GetMesh()->GetAnimInstance())
		{
			if (auto* Current = Actor->GetMesh()->GetAnimInstance()->GetActiveInstanceForMontage(Clip))
			{
				MontageInstanceId = Current->GetInstanceID();
				auto* Director = GetWorld()->GetSubsystem<UEGRunDirectorSubsystem>();
				if (Director && !Director->Time().bOvertime)
				{
					ClockHandle = Director->OnClockChanged.AddUObject(this, &ThisClass::RespectOvertime);
				}
			}
		}
		return;
	}
	// A simulation with no rig still uses the identical GAS event/commit/cancellation path.
	const float Duration = FMath::Max(.05f, SimulatedDuration());
	const float Fraction = FMath::Clamp(Param(bUltimate ? TEXT("CastPoint") : TEXT("AttackPoint"), .36f), .01f, .95f);
	auto* Impact = UAbilityTask_WaitDelay::WaitDelay(this, Duration * Fraction);
	Impact->OnFinish.AddDynamic(this, &UEGGameplayAbility::SimulatedImpact);
	Impact->ReadyForActivation();
	auto* Recovery = UAbilityTask_WaitDelay::WaitDelay(this, Duration);
	Recovery->OnFinish.AddDynamic(this, &UEGGameplayAbility::MontageCompleted);
	Recovery->ReadyForActivation();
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
	return IsActive() && !bEnding && Clip && Montage == Clip && Instance != INDEX_NONE && MontageInstanceId == Instance;
}

void UEGGameplayAbility::ReceiveEvent(FGameplayEventData Event)
{
	auto* Actor = Unit();
	if (!InRound() || bEnding || Event.Instigator.Get() != Actor || Event.Target.Get() != Actor)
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
	if (bRecoveryQueued || bEnding)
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
	if (IsActive() && !bEnding)
	{
		EndAbility(GetCurrentAbilitySpecHandle(), GetCurrentActorInfo(), GetCurrentActivationInfo(), false, bCancel);
	}
}

void UEGGameplayAbility::EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
									FGameplayAbilityActivationInfo Activation, bool bReplicate, bool bCancelled)
{
	if (bEnding || !IsActive())
	{
		return;
	}
	bEnding = true;
	if (ClockHandle.IsValid())
	{
		if (auto* Director = GetWorld() ? GetWorld()->GetSubsystem<UEGRunDirectorSubsystem>() : nullptr)
		{
			Director->OnClockChanged.Remove(ClockHandle);
		}
		ClockHandle.Reset();
	}
	if (!bCancelled && bReleased && Clip && Info)
	{
		auto* Instance = Info->GetAnimInstance();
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
	ActiveRound.Invalidate();
	Focus.Reset();
	Clip = nullptr;
	Super::EndAbility(Handle, Info, Activation, bReplicate, bCancelled);
}
