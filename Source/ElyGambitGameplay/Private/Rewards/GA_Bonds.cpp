#include "Rewards/GA_Bonds.h"

#include "AbilitySystemComponent.h"
#include "Board/EGChessUnit.h"
#include "Combat/EGBattleSubsystem.h"
#include "EGGameplayTags.h"
#include "Engine/World.h"
#include "GAS/EGAttributeSet.h"
#include "GAS/EGCombatEffects.h"

UGE_Reward_Bleed::UGE_Reward_Bleed()
{
	Period = FScalableFloat(1.f);
	bExecutePeriodicEffectOnApplication = false;
	Executions.AddDefaulted_GetRef().CalculationClass = UEGPeriodicBleedExecution::StaticClass();
}

void UEGPeriodicBleedExecution::Execute_Implementation(const FGameplayEffectCustomExecutionParameters& Params,
													   FGameplayEffectCustomExecutionOutput& Output) const
{
	const auto& Spec = Params.GetOwningSpec();
	const auto* Set = Cast<UEGAbilitySet>(Spec.GetContext().GetSourceObject());
	auto* From = Cast<AEGChessUnit>(Spec.GetContext().GetInstigator());
	auto* TargetASC = Params.GetTargetAbilitySystemComponent();
	auto* To = TargetASC ? Cast<AEGChessUnit>(TargetASC->GetAvatarActor()) : nullptr;
	if (!From || !To || !Set || !FEGCombatEffects::SharesRound(*From, *To))
	{
		return;
	}
	const auto* Service = From->GetWorld()->GetSubsystem<UEGBattleSubsystem>();
	FEGDamageRequest Bleed(EGTags::DamageBleed, Spec.GetSetByCallerMagnitude(EGTags::DataAmount));
	Bleed.Origin = Service->RewardId(Set->SourceTag);
	Bleed.ExpectedRound = Service->RoundId();
	Bleed.bAllowMana = false;
	Bleed.bPrimaryHit = false;
	Bleed.bCanEvade = false;
	if (!Bleed.Origin.IsNone())
	{
		FEGCombatEffects::Damage(*From, *To, Bleed);
	}
}

void UGA_Reward_Daybreak::Open()
{
	Bonus(UGE_EGBreakScale::StaticClass(), EGTags::StateRewardBreak, Param(TEXT("DaybreakShieldBonus")));
	Listen(45, EEGDamageScope::Outgoing);
}

void UGA_Reward_Daybreak::ModifyDamage(AEGChessUnit& From, AEGChessUnit& To, FEGDamageEvaluation& Hit)
{
	if (Hit.Receipt.Cause != EGTags::DamageExecution)
	{
		Hit.ShieldCredit = Id;
		Hit.ShieldBonus = Param(TEXT("DaybreakShieldBonus"));
	}
}

void UGA_Reward_Daybreak::AfterDamage(AEGChessUnit& From, AEGChessUnit& To, const FEGCombatResolution& Hit)
{
	if (!InRound() || !Hit.Hit() || !Hit.bBasic || !To.IsFighting() || From.Team() == To.Team())
	{
		return;
	}
	Track(To,
		  FEGCombatEffects::Apply(From, To, UGE_Reward_Bleed::StaticClass(), EGTags::StateRewardBleed,
								  Param(TEXT("DaybreakDamage")), Param(TEXT("DaybreakDuration")), false, Parameters()));
	Signal(Param(TEXT("DaybreakDuration")), &To, Hit.Absorbed > 0.f || Hit.bShieldBroken);
}

void UGA_Reward_DuskStreet::Open()
{
	if (!Battle()->AtOpening())
	{
		return;
	}
	auto& Actor = *Unit();
	const float Shield = Actor.Attributes().GetMaxHealth() * Param(TEXT("DuskShield"));
	const auto Handle = FEGCombatEffects::Shield(Actor, Actor, Shield, UGameplayEffect::INFINITE_DURATION,
										  EGTags::StateRewardShield, false, nullptr, Parameters());
	Track(Actor, Handle);
	if (auto* Removed = Actor.GetAbilitySystemComponent()->OnGameplayEffectRemoved_InfoDelegate(Handle))
	{
		Removed->AddUObject(this, &UGA_Reward_DuskStreet::ShieldGone);
		Bonus(UGE_EGHaste::StaticClass(), EGTags::StateRewardDuskSpeed, 1.f + Param(TEXT("DuskSpeed")));
	}
	Battle()->OnCombatResolved.AddUObject(this, &UGA_Reward_DuskStreet::Resolved);
	if (!Actor.Spec().OwnerId.IsValid() && !Battle()->PendingGold().Contains(Id))
	{
		AwardGold(Id, FMath::RoundToInt(Param(TEXT("DuskGold"))));
	}
	Signal(Shield);
}

void UGA_Reward_DuskStreet::ShieldGone(const FGameplayEffectRemovalInfo&)
{
	if (InRound())
	{
		FEGCombatEffects::Revoke(*Unit(), *Unit(), EGTags::StateRewardDuskSpeed);
	}
}

void UGA_Reward_DuskStreet::Resolved(AEGChessUnit& From, AEGChessUnit& Target, const FEGCombatResolution& Hit)
{
	if (Hit.bLethal && InRound() && From.Team() == Unit()->Team() && Target.Team() != From.Team() &&
		Battle()->CollectFirstKill(TEGWriteKey<UGA_Reward_DuskStreet>(), Id, FMath::RoundToInt(Param(TEXT("DuskGold")))))
	{
		Signal(-1.f, &Target);
	}
}

void UGA_Reward_Kindred::Open()
{
	Listen(55, EEGDamageScope::Outgoing);
	Battle()->OnAction.AddUObject(this, &UGA_Reward_Kindred::OnAction);
}

void UGA_Reward_Kindred::OnAction(AEGChessUnit& Actor, FGameplayTag Tag)
{
	if (&Actor == Unit() && Tag == EGTags::Ultimate)
	{
		bArmed = true;
	}
}

void UGA_Reward_Kindred::AfterDamage(AEGChessUnit& From, AEGChessUnit& To, const FEGCombatResolution& Hit)
{
	if (!InRound() || !bArmed || !Hit.bSkill || !Hit.Hit() || !Hit.bBasic)
	{
		return;
	}
	bArmed = false;
	AEGChessUnit* Preferred = nullptr;
	float Lowest = 2.f;
	for (auto* Candidate : Battle()->Team(OpposingTeam()))
	{
		if (!Candidate->CanBeTargeted() ||
			!Candidate->GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateLink))
		{
			continue;
		}
		const float Fraction = Candidate->Attributes().GetHealth() / Candidate->Attributes().GetMaxHealth();
		if (Fraction < Lowest)
		{
			Lowest = Fraction;
			Preferred = Candidate;
		}
	}
	if (!Preferred && To.CanBeTargeted())
	{
		Preferred = &To;
	}
	if (!Preferred)
	{
		return;
	}
	FEGDamageRequest Shot(EGTags::DamageNoLink, Param(TEXT("KindredDamage")));
	Shot.Origin = Id;
	Shot.bAllowMana = Shot.bPrimaryHit = Shot.bCanEvade = false;
	Signal(Shot.Coefficient, Preferred);
	FEGCombatEffects::Damage(From, *Preferred, Shot);
}

void UGA_Reward_LastBanquet::Open()
{
	Battle()->OnAction.AddUObject(this, &UGA_Reward_LastBanquet::OnAction);
}

void UGA_Reward_LastBanquet::OnAction(AEGChessUnit& Actor, FGameplayTag Tag)
{
	if (&Actor != Unit() || Tag != EGTags::Ultimate || !InRound() || TeamProc().NextReady > Battle()->Elapsed())
	{
		return;
	}
	TeamProc().NextReady = Battle()->Elapsed() + Param(TEXT("BanquetCooldown"));
	for (auto* Other : Battle()->Team(Actor.Team()))
	{
		if (Other == &Actor || Other->Spec().OwnerId.IsValid() ||
			!Data()->Prerequisites.HasTagExact(Other->Spec().Definition->HeroTag))
		{
			continue;
		}
		Mana(*Other, Other->Attributes().GetMaxMana() * Param(TEXT("BanquetMana")));
		FEGCombatEffects::Cue(Actor, *Other, CueFor(TEXT("Trigger")), 1.f, Other->GroundPosition());
	}
	Signal();
}
