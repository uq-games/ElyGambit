#include "GAS/EGGameplayAbility.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Abilities/Tasks/AbilityTask_WaitDelay.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Board/EGChessUnit.h"
#include "Components/SkeletalMeshComponent.h"
#include "EGGameplayTags.h"
#include "Engine/World.h"
#include "GAS/EGAttributeSet.h"
#include "GameplayTagAssetInterface.h"
#include "Run/EGRunDirectorSubsystem.h"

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
							  ? FMath::Clamp(Owner->Spec().Definition->PresentationProfile.UltimatePlaybackRate,
											 Window / 3.16f, Window / 1.8f)
							  : Window * Speed;
	const float Bounded = BoundedRate(Desired * Multiplier, Timing, bSkillTiming, bExtreme);
	// The phase clock already accelerates the world. Don't multiply the screen-space cap twice.
	const float Rate =
		Clock.bOvertime ? FMath::Min(Bounded, (bSkillTiming ? 1.45f : 2.25f) / FMath::Max(1.f, Clock.Speed)) : Bounded;
	return Rate / FMath::Max(.01f, Montage->RateScale);
}

void UEGGameplayAbility::RetuneActiveClip(float InRate)
{
	auto* Actor = Unit();
	auto* ASC = Actor ? Actor->GetAbilitySystemComponent() : nullptr;
	auto* Anim = Actor ? Actor->GetMesh()->GetAnimInstance() : nullptr;
	const auto* Current = Anim && Clip ? Anim->GetActiveInstanceForMontage(Clip) : nullptr;
	if (Current && ASC && ASC->GetAnimatingAbility() == this && OwnsMontage(Clip, Current->GetInstanceID()) &&
		FMath::IsFinite(InRate) && InRate > 0.f)
	{
		PlayRate = InRate;
		ASC->CurrentMontageSetPlayRate(PlayRate);
	}
}

void UEGGameplayAbility::RespectOvertime(const FEGPhaseClockView& Clock)
{
	// A charge or combo can cross the transition. Apply the screen-space ceiling to that
	// exact montage instance as well as casts started after the transition.
	if (!Clock.bOvertime || Clock.Speed <= 1.f || !Clip || !InRound())
	{
		return;
	}
	const float Ceiling = bSkillTiming ? 1.45f : 2.25f;
	const float Limit = Ceiling / FMath::Max(.01f, Clock.Speed * Clip->RateScale);
	if (PlayRate > Limit)
	{
		RetuneActiveClip(Limit);
	}
}

float UEGGameplayAbility::RateFor(const UAnimMontage* Montage) const
{
	return AdjustRate(Montage, 1.f);
}

float UEGGameplayAbility::SimulatedDuration() const
{
	return bUltimate ? Param(TEXT("CastSeconds"), 1.f) : 1.f / FMath::Max(.05f, Unit()->Attributes().GetAttackSpeed());
}

bool UEGGameplayAbility::PrepareClip(AEGChessUnit& Actor)
{
	const auto& Profile = Actor.Spec().Definition->PresentationProfile;
	const auto& Rotation = bUltimate ? Profile.UltimateSequence : Profile.AttackSequence;
	ActionIndex = NextIndex % FMath::Max(1, Rotation.Num());
	const bool bHasView = Actor.GetMesh()->GetAnimInstance() != nullptr;
	Clip = bHasView ? SelectClip(Profile) : nullptr;
	if (bHasView && !Clip)
	{
		UE_LOG(LogTemp, Error, TEXT("Missing action montage for %s (%s)"), *GetNameSafe(Actor.Spec().Definition),
			   *Action().ToString());
		return false;
	}
	// A form or seat can select a different clip from the sequential stroke.
	Timing = {};
	bRecoveryQueued = false;
	bSkillTiming = bUltimate || Action() == EGTags::AbilityFinisher;
	EarliestEnd = GetWorld()->GetTimeSeconds();
	if (Clip)
	{
		const auto& Sequence = bSkillTiming ? Profile.UltimateSequence : Profile.AttackSequence;
		if (const auto* Match =
				Sequence.FindByPredicate([this](const FEGActionClip& Item) { return Item.Montage.Get() == Clip; }))
		{
			Timing = *Match;
		}
		if (bSkillTiming && Actor.Spec().Definition->Role == EEGUnitRole::Hero)
		{
			EarliestEnd += 1.8;
		}
		else if (!bSkillTiming)
		{
			EarliestEnd += 1.f / FMath::Max(.05f, Actor.Attributes().GetAttackSpeed());
		}
	}
	PlayRate = RateFor(Clip);
	return true;
}

void UEGGameplayAbility::StartMontage(AEGChessUnit& Actor)
{
	auto* Montage = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
		this, NAME_None, Clip, PlayRate, StartSection(), true, 1.f, 0.f, true);
	Montage->OnCompleted.AddDynamic(this, &UEGGameplayAbility::MontageCompleted);
	Montage->OnCancelled.AddDynamic(this, &UEGGameplayAbility::MontageInterrupted);
	Montage->OnInterrupted.AddDynamic(this, &UEGGameplayAbility::MontageInterrupted);
	const float MaxWait =
		FMath::Max(float(EarliestEnd - GetWorld()->GetTimeSeconds()), Clip->GetPlayLength() / .9f) + 2.f;
	auto* Timeout = UAbilityTask_WaitDelay::WaitDelay(this, MaxWait);
	Timeout->OnFinish.AddDynamic(this, &UEGGameplayAbility::Watchdog);
	Timeout->ReadyForActivation();
	Montage->ReadyForActivation();
	if (InRound() && Clip && Actor.GetMesh()->GetAnimInstance())
	{
		if (auto* Current = Actor.GetMesh()->GetAnimInstance()->GetActiveInstanceForMontage(Clip))
		{
			MontageInstanceId = Current->GetInstanceID();
			auto* Director = GetWorld()->GetSubsystem<UEGRunDirectorSubsystem>();
			if (Director && !Director->Time().bOvertime)
			{
				ClockHandle = Director->OnClockChanged.AddUObject(this, &ThisClass::RespectOvertime);
			}
		}
	}
}

void UEGGameplayAbility::StartSimulation()
{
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
