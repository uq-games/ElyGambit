#include "Combat/EGBattleSubsystem.h"

#include "AbilitySystemComponent.h"
#include "Board/EGChessUnit.h"
#include "EGGameplayTags.h"
#include "GAS/EGCombatEffects.h"
#include "Run/EGEconomySubsystem.h"
#include "Engine/World.h"

TArray<AEGChessUnit*> UEGBattleSubsystem::Within(EEGTeam Side, FVector Location, float Radius) const
{
	TArray<AEGChessUnit*> Results;
	if (!FMath::IsFinite(Radius) || Radius < 0.f)
	{
		return Results;
	}
	for (auto* Member : Team(Side))
	{
		if (Member->CanBeTargeted() &&
			FVector::DistSquared2D(Member->GroundPosition(), Location) <= FMath::Square(Radius))
		{
			Results.Add(Member);
		}
	}
	return Results;
}

TArray<AEGChessUnit*> UEGBattleSubsystem::FindSummonsByTag(FGuid Owner, FGameplayTag UnitTag) const
{
	TArray<AEGChessUnit*> Results;
	if (!Owner.IsValid())
	{
		return Results;
	}
	for (AEGChessUnit* Unit : Participants)
	{
		if (!IsValid(Unit) || !Unit->IsFighting() || Unit->Spec().OwnerId != Owner)
		{
			continue;
		}
		if (!UnitTag.IsValid() || Unit->Spec().Definition->HeroTag.MatchesTag(UnitTag))
		{
			Results.Add(Unit);
		}
	}
	return Results;
}

bool UEGBattleSubsystem::CollectFirstKill(TEGWriteKey<UGA_Reward_DuskStreet>, FName Origin, int32 Amount)
{
	if (!Running() || PaidGold || !RoundGold.Contains(Origin) || Amount <= 0 || Amount > MAX_int32 - RoundGold[Origin])
	{
		return false;
	}
	PaidGold = Amount;
	RoundGold[Origin] += Amount;
	if (!GetWorld()->GetSubsystem<UEGEconomySubsystem>()->Collect(TEGWriteKey<UEGBattleSubsystem>(), Amount))
	{
		RoundGold[Origin] -= Amount;
		PaidGold = 0;
		return false;
	}
	return true;
}

bool UEGBattleSubsystem::Earn(TEGWriteKey<UEGPassiveAbility>, const AEGChessUnit& Source, FName Origin, int32 Amount)
{
	if (!Running() || Source.Round() != CurrentRound || Source.Team() != EEGTeam::Allies || !Source.IsFighting() ||
		Source.Spec().OwnerId.IsValid() || Origin.IsNone() || Amount <= 0 ||
		Amount > MAX_int32 - RoundGold.FindRef(Origin))
	{
		return false;
	}
	RoundGold.FindOrAdd(Origin) += Amount;
	return true;
}

void UEGBattleSubsystem::CommitAction(TEGWriteKey<UEGGameplayAbility>, AEGChessUnit& Actor, FGameplayTag Action,
									  float Paid)
{
	if (!Running() || !Actor.IsFighting() || Actor.Round() != CurrentRound)
	{
		return;
	}
	if (Action == EGTags::Ultimate)
	{
		if (auto* TotalsForOwner = Totals.Find(Actor.Spec().CreditId))
		{
			++TotalsForOwner->Ultimates;
		}
		FEGCombatEffects::Signal(Actor, Actor, EGTags::EventCombatUltimateCast, Paid);
	}
	else if (Action == EGTags::BasicAttack)
	{
		FEGCombatEffects::Signal(Actor, Actor, EGTags::EventCombatAttack);
		for (auto* Ally : Team(Actor.Team()))
		{
			if (Ally != &Actor)
			{
				FEGCombatEffects::Signal(*Ally, Actor, EGTags::EventCombatAllyAttack);
			}
		}
	}
	OnAction.Broadcast(Actor, Action);
}

void UEGBattleSubsystem::Record(TEGWriteKey<UEGAttributeSet>, AEGChessUnit& Source, AEGChessUnit& Target,
								const FEGCombatResolution& Receipt)
{
	if (!Running() || !Receipt.bResolved || Receipt.RoundId != CurrentRound || Target.Round() != CurrentRound ||
		Source.Round() != CurrentRound)
	{
		return;
	}
	if (auto* Out = Totals.Find(Receipt.CreditId))
	{
		if (Source.Team() != Target.Team())
		{
			Out->DamageDealt += Receipt.Loss();
		}
		Out->Healing += Receipt.Healing;
		Out->Kills += Receipt.bLethal && Source.Team() != Target.Team();
		Out->BasicHits += Receipt.Hit() && Receipt.bBasic;
	}
	if (auto* In = Totals.Find(Target.Spec().CreditId))
	{
		if (Source.Team() != Target.Team())
		{
			In->DamageTaken += Receipt.Loss();
		}
		In->ShieldAbsorbed += Receipt.Absorbed;
	}
	for (const auto& Pair : Receipt.Contributions)
	{
		if (Pair.Key.IsNone())
		{
			continue;
		}
		RewardContributions.FindOrAdd(Pair.Key) += Pair.Value;
		if (auto* Stats = RewardStats.Find(Pair.Key))
		{
			if (Receipt.Cause == EGTags::EffectHeal)
			{
				Stats->Healing += Pair.Value;
			}
			else
			{
				Stats->BonusDamage += Pair.Value;
			}
		}
	}
	for (const auto& Pair : Receipt.PreventedBy)
	{
		if (auto* Stats = RewardStats.Find(Pair.Key))
		{
			Stats->Prevention += Pair.Value;
		}
	}

	if (Receipt.Cause == EGTags::EffectHeal)
	{
		if (Receipt.Healing > 0.f)
		{
			FEGCombatEffects::Cue(Source, Target, EGTags::GameplayCueCombatHeal, Receipt.Healing);
			FEGCombatEffects::Signal(Target, Source, EGTags::EventCombatHealed, Receipt.Healing);
		}
		OnCombatResolved.Broadcast(Source, Target, Receipt);
		return;
	}
	if (Receipt.bLethal)
	{
		FEGCombatEffects::Signal(Target, Source, EGTags::EventCombatDeath, Receipt.HealthLoss);
		if (!Target.Spec().OwnerId.IsValid())
		{
			(Target.Team() == EEGTeam::Allies ? LastFallenAlly : LastFallenEnemy) = Target.GroundPosition();
		}
		Target.Eliminate(TEGWriteKey<UEGBattleSubsystem>());
		bCheckVictory = true;
	}
	if (Receipt.bEvaded)
	{
		FEGCombatEffects::Signal(Target, Source, EGTags::EventCombatEvade);
		FEGCombatEffects::Cue(Source, Target, EGTags::GameplayCueCombatEvade);
	}
	if (Receipt.Hit())
	{
		// One impact per receipt. Interception and lethal results own the visual priority.
		const bool bStrong = Receipt.bHeavy || Receipt.bCritical;
		const FGameplayTag Cue = Receipt.bLethal          ? EGTags::GameplayCueCombatHitKill
								 : Receipt.bShieldBroken  ? EGTags::GameplayCueCombatHitShieldBreak
								 : Receipt.Absorbed > 0.f ? EGTags::GameplayCueCombatHitShield
								 : bStrong                ? EGTags::GameplayCueCombatHitCrit
														  : EGTags::GameplayCueCombatHitGeneric;
		FEGCombatEffects::Cue(Source, Target, Cue, Receipt.Loss());
		if (Receipt.bBasic)
		{
			FEGCombatEffects::Signal(Source, Target, EGTags::EventCombatBasicHit, Receipt.Loss());
		}
		if (Receipt.bShieldBroken || !Receipt.BrokenShields.IsEmpty())
		{
			FEGCombatEffects::Signal(Target, Source, EGTags::EventCombatShieldBreak, Receipt.Absorbed);
		}
		FEGCombatEffects::Signal(Target, Source, EGTags::EventCombatDamage, Receipt.Loss());
	}
	OnCombatResolved.Broadcast(Source, Target, Receipt);
	if (Receipt.bLethal)
	{
		FEGCombatEffects::Cue(Source, Target, EGTags::GameplayCueCombatDeath, Receipt.Loss());
		OnEliminated.Broadcast(Target);
	}
	Pipeline.Visit(Source, Target, Receipt.Cause,
				   [&](IEGCombatDamageInterceptor& Listener) { Listener.AfterDamage(Source, Target, Receipt); });
}
