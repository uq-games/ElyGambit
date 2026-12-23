#include "Abilities/GA_Mobius.h"

#include "AbilitySystemComponent.h"
#include "Board/EGChessUnit.h"
#include "Combat/EGBattleSubsystem.h"
#include "EGGameplayTags.h"
#include "GAS/EGAttributeSet.h"
#include "GAS/EGCombatEffects.h"

namespace
{
	void RemoveLinks(UEGBattleSubsystem& Battle, AEGChessUnit& Actor, EEGTeam Opponents)
	{
		for (auto* Other : Battle.Team(Opponents))
		{
			FEGCombatEffects::Revoke(Actor, *Other, EGTags::StateLink);
			FEGCombatEffects::Revoke(Actor, *Other, EGTags::StateChainGroup);
		}
	}
} // namespace

void UGA_Mobius_Basic::Release(AEGChessUnit& Actor, AEGChessUnit* Victim)
{
	if (!Victim)
	{
		return;
	}
	if (!Actor.GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateStorm))
	{
		Super::Release(Actor, Victim);
		return;
	}
	const float Radius = Param(TEXT("EmpoweredRadius"));
	FEGCombatEffects::Cue(Actor, *Victim, CueFor(TEXT("Storm")), Radius);
	for (auto* Enemy : Battle()->Within(Victim->Team(), Victim->GroundPosition(), Radius))
	{
		FEGDamageRequest Request(EGTags::DamageTypeBasic, Param(TEXT("EmpoweredMultiplier")));
		Request.bPrimaryHit = Enemy == Victim;
		Request.bSkill = true;
		FEGCombatEffects::Damage(Actor, *Enemy, Request);
	}
}

void UGA_Mobius_Link::BeginPassive()
{
	Listen(70);
}

void UGA_Mobius_Link::EndPassive()
{
	if (auto* Service = Battle(); Service && Unit())
	{
		RemoveLinks(*Service, *Unit(), OpposingTeam());
	}
}

void UGA_Mobius_Link::LinkPair(AEGChessUnit& Target)
{
	auto& Actor = *Unit();
	if (!Target.CanBeTargeted() || Actor.GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateStorm))
	{
		return;
	}
	for (auto* Other : Battle()->Team(Target.Team()))
	{
		if (!FEGCombatEffects::Matching(Actor, *Other, EGTags::StateChainGroup).IsEmpty())
		{
			return;
		}
	}
	auto* Neighbour = Battle()->Nearest(Target, Target.Team());
	if (!Neighbour)
	{
		return;
	}
	RemoveLinks(*Battle(), Actor, Target.Team());
	for (auto* Member : {&Target, Neighbour})
	{
		FEGCombatEffects::State(Actor, *Member, EGTags::StateLink, Param(TEXT("LinkDuration")));
	}
	FEGCombatEffects::Cue(Actor, *Neighbour, CueFor(TEXT("Link")), Param(TEXT("LinkDuration")),
						  Target.GroundPosition(), Target.GetRootComponent());
}

void UGA_Mobius_Link::AfterDamage(AEGChessUnit& Source, AEGChessUnit& Target, const FEGCombatResolution& Receipt)
{
	if (!InRound() || !Receipt.Hit() || Source.Team() != Unit()->Team() || Target.Team() == Unit()->Team() ||
		Receipt.Cause == EGTags::DamageTypeLinked || Receipt.Cause == EGTags::DamageNoLink ||
		Receipt.Cause == EGTags::DamageExecution)
	{
		return;
	}
	auto& Actor = *Unit();
	// The original hit cannot propagate through a link it is about to establish.
	if (Receipt.HealthLoss > 0.f && Receipt.TargetTags.HasTagExact(EGTags::StateLink) &&
		(Receipt.bLethal || !FEGCombatEffects::Matching(Actor, Target, EGTags::StateLink).IsEmpty()))
	{
		FEGDamageRequest Pulse(EGTags::DamageTypeLinked, 0.f, Receipt.HealthLoss * Param(TEXT("LinkDamageRatio")));
		Pulse.bIgnoreDefense = true;
		Pulse.bIgnoreBonuses = true;
		Pulse.bCanEvade = false;
		Pulse.bAllowMana = false;
		for (auto* Other : Battle()->Team(Target.Team()))
		{
			if (&Target == Other || !Other->CanBeTargeted() ||
				FEGCombatEffects::Matching(Actor, *Other, EGTags::StateLink).IsEmpty())
			{
				continue;
			}
			FEGCombatEffects::Cue(Actor, *Other, CueFor(TEXT("Discharge")), Pulse.Flat,
								  Target.GroundPosition(), Target.GetRootComponent());
			FEGCombatEffects::Damage(Actor, *Other, Pulse);
		}
	}
	if (Receipt.bBasic && Unit() == &Source && Target.IsFighting())
	{
		LinkPair(Target);
	}
}

void UGA_Mobius_Storm::Release(AEGChessUnit& Actor, AEGChessUnit* Victim)
{
	RemoveLinks(*Battle(), Actor, OpposingTeam());
	const float Radius = Param(TEXT("UltimateRadius"));
	FEGCombatEffects::Cue(Actor, Actor, CueFor(TEXT("Storm")), Radius, AimPoint());
	TArray<AEGChessUnit*> Connected;
	for (auto* Enemy : Battle()->Within(OpposingTeam(), AimPoint(), Radius))
	{
		const FEGDamageRequest Hit(EGTags::DamageTypeUltimate, TierParam(TEXT("SkillMultipliers")));
		if (FEGCombatEffects::Damage(Actor, *Enemy, Hit).Hit() && Enemy->IsFighting())
		{
			Connected.Add(Enemy);
		}
	}
	if (Connected.Num() > 1)
	{
		AEGChessUnit* Previous = nullptr;
		for (auto* Member : Connected)
		{
			FEGCombatEffects::State(Actor, *Member, EGTags::StateLink, Param(TEXT("LinkDuration")));
			FEGCombatEffects::State(Actor, *Member, EGTags::StateChainGroup, Param(TEXT("LinkDuration")));
			if (Previous)
			{
				FEGCombatEffects::Cue(Actor, *Member, CueFor(TEXT("Link")), Param(TEXT("LinkDuration")),
									  Previous->GroundPosition(), Previous->GetRootComponent());
			}
			Previous = Member;
		}
	}
	if (Actor.Tier() >= 2)
	{
		FEGCombatEffects::State(Actor, Actor, EGTags::StateStorm, Param(TEXT("EmpoweredDuration")));
	}
}
