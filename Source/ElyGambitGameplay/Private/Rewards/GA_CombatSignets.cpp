#include "Rewards/GA_CombatSignets.h"

#include "Abilities/Tasks/AbilityTask_WaitGameplayEvent.h"
#include "AbilitySystemComponent.h"
#include "Board/EGChessUnit.h"
#include "Combat/EGBattleSubsystem.h"
#include "EGGameplayTags.h"
#include "GAS/EGAttributeSet.h"
#include "GAS/EGCombatEffects.h"

void UGA_Reward_Deliverance::Open()
{
	Listen(20, EEGDamageScope::Outgoing);
	Battle()->OnAction.AddUObject(this, &UGA_Reward_Deliverance::OnAction);
}

void UGA_Reward_Deliverance::OnAction(AEGChessUnit& Source, FGameplayTag Action)
{
	if (&Source != Unit() || !InRound() || Action != EGTags::Ultimate)
	{
		return;
	}
	Track(Source,
		  FEGCombatEffects::State(Source, Source, EGTags::StateRewardBonus, Param(TEXT("DeliveranceDuration"))));
	Signal();
}

void UGA_Reward_Deliverance::ModifyDamage(AEGChessUnit& From, AEGChessUnit& To, FEGDamageEvaluation& Hit)
{
	if (From.GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateRewardBonus))
	{
		Hit.Amplify(Id, Param(TEXT("DeliveranceBonus")));
	}
}

void UGA_Reward_Discipline::Open()
{
	Listen(25, EEGDamageScope::Outgoing, EGTags::DamageTypeBasic);
}

void UGA_Reward_Discipline::ModifyDamage(AEGChessUnit& From, AEGChessUnit& To, FEGDamageEvaluation& Hit)
{
	if (Hit.Receipt.bBasic && Last == To.Id())
	{
		Hit.Amplify(Id, Chain * Param(TEXT("DisciplineStep")));
	}
}

void UGA_Reward_Discipline::AfterDamage(AEGChessUnit& From, AEGChessUnit& To, const FEGCombatResolution& Hit)
{
	if (!Hit.Hit() || !Hit.bBasic || !InRound())
	{
		return;
	}
	const bool bContinued = Last == To.Id();
	const int32 Limit = FMath::Max(1, FMath::RoundToInt(Param(TEXT("MaxBonuses"))));
	Chain = bContinued ? FMath::Min(Limit, Chain + 1) : 1;
	Last = To.Id();
	if (bContinued)
	{
		Signal(float(Chain), &To);
	}
	else
	{
		FEGCombatEffects::Cue(From, To, CueFor(TEXT("Trigger")), 1.f, To.GroundPosition());
	}
}

void UGA_Reward_Gold::Open()
{
	auto& Actor = *Unit();
	Mana(Actor, Actor.Attributes().GetMaxMana() * Param(TEXT("GoldOpeningMana")));
	auto* Event =
		UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(this, EGTags::EventCombatUltimateCast, nullptr, false, true);
	Event->EventReceived.AddDynamic(this, &UGA_Reward_Gold::Paid);
	Event->ReadyForActivation();
	Gate = Actor.GetAbilitySystemComponent()
			   ->RegisterGameplayTagEvent(EGTags::StateBlockManaGain)
			   .AddUObject(this, &UGA_Reward_Gold::ManaGate);
	Signal();
}

void UGA_Reward_Gold::Paid(FGameplayEventData Event)
{
	if (!InRound() || Event.Instigator.Get() != Unit() || Event.EventMagnitude <= 0.f)
	{
		return;
	}
	const float Credit = Event.EventMagnitude * Param(TEXT("GoldRefund"));
	if (Unit()->GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateBlockManaGain))
	{
		Deferred += Credit;
	}
	else
	{
		Mana(*Unit(), Credit);
	}
	Signal(Credit);
}

void UGA_Reward_Gold::ManaGate(FGameplayTag Tag, int32 Count)
{
	if (!InRound() || Count > 0 || Deferred <= 0.f)
	{
		return;
	}
	const float Credit = Deferred;
	Deferred = 0.f;
	Mana(*Unit(), Credit);
}

void UGA_Reward_Gold::EndPassive()
{
	if (Unit() && Gate.IsValid())
	{
		Unit()->GetAbilitySystemComponent()->RegisterGameplayTagEvent(EGTags::StateBlockManaGain).Remove(Gate);
	}
	Gate.Reset();
	Deferred = 0.f;
}

void UGA_Reward_Helix::Open()
{
	Listen(35, EEGDamageScope::Outgoing, EGTags::DamageTypeBasic);
	Battle()->OnAction.AddUObject(this, &UGA_Reward_Helix::OnAction);
}

void UGA_Reward_Helix::OnAction(AEGChessUnit& Source, FGameplayTag Action)
{
	if (&Source != Unit() || !InRound() || Action != EGTags::Ultimate)
	{
		return;
	}
	FEGCombatEffects::Revoke(Source, Source, EGTags::StateRewardCharge);
	const int32 Count = FMath::Clamp(FMath::RoundToInt(Param(TEXT("HelixCharges"))), 0, 32);
	for (int32 I = 0; I < Count; ++I)
	{
		Track(Source, FEGCombatEffects::State(Source, Source, EGTags::StateRewardCharge,
											  UGameplayEffect::INFINITE_DURATION, true));
	}
	FEGCombatEffects::Cue(Source, Source, CueFor(TEXT("Trigger")), -float(Count), Source.GroundPosition());
}

void UGA_Reward_Helix::AfterDamage(AEGChessUnit& From, AEGChessUnit& To, const FEGCombatResolution& Hit)
{
	if (!Hit.Hit() || !Hit.bBasic || !InRound())
	{
		return;
	}
	const auto Charges = FEGCombatEffects::Matching(From, From, EGTags::StateRewardCharge);
	if (Charges.IsEmpty() || !From.GetAbilitySystemComponent()->RemoveActiveGameplayEffect(Charges.Last()))
	{
		return;
	}
	Splash(To, Param(TEXT("HelixRadiusCells")), Param(TEXT("HelixDamage")));
}

void UGA_Reward_Decimation::Open()
{
	Listen(30, EEGDamageScope::Outgoing);
	auto& Actor = *Unit();
	FEGCombatEffects::Cue(Actor, Actor, CueFor(TEXT("Trigger")), -1.f, Actor.GroundPosition());
}

void UGA_Reward_Decimation::ModifyDamage(AEGChessUnit& From, AEGChessUnit& To, FEGDamageEvaluation& Hit)
{
	const auto& HP = From.Attributes();
	const float Missing = 1.f - HP.GetHealth() / HP.GetMaxHealth();
	Hit.Amplify(Id, FMath::Clamp(Missing * Param(TEXT("DecimationMissingHealthScale")), 0.f,
								 Param(TEXT("DecimationMaxBonus"))));
}

void UGA_Reward_Decimation::AfterDamage(AEGChessUnit& From, AEGChessUnit& To, const FEGCombatResolution& Hit)
{
	if (!InRound() || !Hit.Hit() || To.Team() == From.Team() ||
		!(Hit.Cause == EGTags::DamageTypeBasic || Hit.Cause.MatchesTag(EGTags::DamageTypeUltimate)))
	{
		return;
	}
	const float Amount = (Hit.HealthLoss + Hit.Absorbed) * Param(TEXT("DecimationLifesteal"));
	if (Amount > 0.f && From.Attributes().GetHealth() < From.Attributes().GetMaxHealth())
	{
		const auto Result = FEGCombatEffects::Heal(From, From, Amount, Id);
		if (Result.Healing > 0.f)
		{
			Signal(Result.Healing, &To);
		}
	}
}

void UGA_Reward_Wisdom::Open()
{
	Listen(40, EEGDamageScope::Outgoing, EGTags::DamageTypeBasic);
}

void UGA_Reward_Wisdom::AfterDamage(AEGChessUnit& From, AEGChessUnit& To, const FEGCombatResolution& Hit)
{
	if (!Hit.Hit() || !Hit.bBasic || !InRound())
	{
		return;
	}
	auto& Proc = TeamProc();
	if (++Proc.Counter < FMath::Max(1, FMath::RoundToInt(Param(TEXT("WisdomAttacks")))))
	{
		return;
	}
	Proc.Counter = 0;
	int32 Count = 0;
	float Power = 0.f;
	for (auto* Member : Battle()->Team(From.Team()))
	{
		if (Member->Spec().OwnerId.IsValid() || Member->Spec().Definition->Role != EEGUnitRole::Hero)
		{
			continue;
		}
		Power += Member->Attributes().GetAttackPower();
		++Count;
	}
	if (Count > 0)
	{
		Splash(To, Param(TEXT("WisdomRadiusCells")), 0.f, Power * Param(TEXT("WisdomDamage")) / Count);
	}
}

void UGA_Reward_Setsuna::Open()
{
	Listen(-60, EEGDamageScope::Incoming);
}

void UGA_Reward_Setsuna::ModifyDamage(AEGChessUnit& From, AEGChessUnit& To, FEGDamageEvaluation& Hit)
{
	if (From.Team() == To.Team() || !Hit.Request.bCanEvade ||
		!(Hit.Receipt.Cause == EGTags::DamageTypeBasic || Hit.Receipt.Cause.MatchesTag(EGTags::DamageTypeUltimate)) ||
		To.GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateRewardCooldown))
	{
		return;
	}
	Hit.Evade();
	Track(To, FEGCombatEffects::State(To, To, EGTags::StateRewardCooldown, Param(TEXT("SetsunaCooldown"))));
	Track(To, FEGCombatEffects::Apply(To, To, UGE_EGHaste::StaticClass(), EGTags::StateRewardEvasion,
									  1.f + Param(TEXT("SetsunaSpeed")), Param(TEXT("SetsunaSpeedDuration"))));
	Hit.Receipt.PreventedBy.Add(Id, 0.f);
}

void UGA_Reward_Setsuna::AfterDamage(AEGChessUnit& From, AEGChessUnit& To, const FEGCombatResolution& Hit)
{
	if (InRound() && Hit.bEvaded && Hit.PreventedBy.Contains(Id))
	{
		Totals().Prevention += Hit.AfterDefense;
		Signal(Hit.AfterDefense);
	}
}
