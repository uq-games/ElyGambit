#include "Abilities/GA_Monsters.h"

#include "Board/EGBoardNavigationSubsystem.h"
#include "Board/EGChessBoard.h"
#include "Board/EGChessUnit.h"
#include "Combat/EGBattleSubsystem.h"
#include "Combat/EGCombatObject.h"
#include "Combat/EGUnitAIComponent.h"
#include "EGGameplayTags.h"
#include "Engine/World.h"
#include "GAS/EGAttributeSet.h"
#include "GAS/EGCombatEffects.h"

namespace
{
	bool InReach(const AEGChessUnit& Actor, const AEGChessUnit* Victim)
	{
		return IsValid(Victim) && Victim->CanBeTargeted() &&
			   FVector::Dist2D(Actor.GroundPosition(), Victim->GroundPosition()) <=
				   Actor.Attributes().GetAttackRange() + 1.f;
	}
} // namespace

void UGA_Chest_Shield::Release(AEGChessUnit& Actor, AEGChessUnit* Victim)
{
	const auto& Stats = Actor.Attributes();
	const float Amount = Stats.GetMaxHealth() * Param(TEXT("ShieldHealthRatio")) * Stats.GetSkillMultiplier();
	FEGCombatEffects::Shield(Actor, Actor, Amount, Param(TEXT("ShieldSeconds")), EGTags::StateShieldDefense);
}

bool UGA_Eye_EnhancedShot::CanStart(const AEGChessUnit& Actor) const
{
	const auto* TargetUnit = Actor.Brain()->Target();
	if (!TargetUnit)
	{
		TargetUnit = Actor.GetWorld()->GetSubsystem<UEGBattleSubsystem>()->Nearest(
			Actor, Actor.Team() == EEGTeam::Allies ? EEGTeam::Enemies : EEGTeam::Allies);
	}
	return InReach(Actor, TargetUnit);
}

bool UGA_Eye_EnhancedShot::CanRelease(const AEGChessUnit& Actor, const AEGChessUnit* Victim) const
{
	return InReach(Actor, Victim);
}

FGameplayTag UGA_Eye_EnhancedShot::SimulatedEvent() const
{
	return EGTags::EventAnimLaunch;
}

void UGA_Eye_EnhancedShot::Release(AEGChessUnit& Actor, AEGChessUnit* Victim)
{
	auto* Shot = Battle()->SpawnObject<AEGCombatProjectile>(Actor, Actor.GroundPosition() + FVector(0, 0, 200.f));
	if (!Shot)
	{
		return;
	}
	const float Distance = FVector::Dist2D(Actor.GroundPosition(), Victim->GroundPosition());
	const float Time = Distance / FMath::Max(1.f, Param(TEXT("ProjectileSpeed"), 850.f));
	Shot->Launch(*Victim, Time, FEGDamageRequest(EGTags::DamageTypeUltimate, Param(TEXT("UltimateMultiplier"))), 0.f,
				 CueFor(TEXT("Projectile"), EGTags::GameplayCueMonsterBlast));
}

AEGChessUnit* UGA_Spore_Mend::SelectTarget(AEGChessUnit& Actor) const
{
	AEGChessUnit* Weakest = nullptr;
	float Lowest = 1.f;
	for (auto* Ally : Battle()->Team(Actor.Team()))
	{
		if (Ally == &Actor || !InReach(Actor, Ally))
		{
			continue;
		}
		const auto& Stats = Ally->Attributes();
		const float Ratio = Stats.GetHealth() / Stats.GetMaxHealth();
		if (Ratio < Lowest)
		{
			Lowest = Ratio;
			Weakest = Ally;
		}
	}
	return Weakest;
}

bool UGA_Spore_Mend::CanRelease(const AEGChessUnit& Actor, const AEGChessUnit* Victim) const
{
	return InReach(Actor, Victim) && Victim->Team() == Actor.Team() &&
		   Victim->Attributes().GetHealth() < Victim->Attributes().GetMaxHealth();
}

void UGA_Spore_Mend::Release(AEGChessUnit& Actor, AEGChessUnit* Victim)
{
	FEGCombatEffects::Heal(Actor, *Victim, Victim->Attributes().GetMaxHealth() * Param(TEXT("HealHealthRatio")),
						   NAME_None, true);
}

bool UGA_Spore_Haste::CanStart(const AEGChessUnit& Actor) const
{
	for (auto* Ally : Actor.GetWorld()->GetSubsystem<UEGBattleSubsystem>()->Team(Actor.Team()))
	{
		if (Ally != &Actor && Ally->CanBeTargeted())
		{
			return true;
		}
	}
	return false;
}

bool UGA_Spore_Haste::CanRelease(const AEGChessUnit& Actor, const AEGChessUnit* Victim) const
{
	return CanStart(Actor);
}

void UGA_Spore_Haste::Release(AEGChessUnit& Actor, AEGChessUnit* Victim)
{
	const float Scale = 1.f + Param(TEXT("TeamSpeedBonus")) * Actor.Attributes().GetSkillMultiplier();
	for (auto* Ally : Battle()->Team(Actor.Team()))
	{
		if (Ally->CanBeTargeted())
		{
			FEGCombatEffects::Apply(Actor, *Ally, UGE_EGHaste::StaticClass(), EGTags::StateHaste, Scale,
									Param(TEXT("TeamSpeedSeconds")));
		}
	}
}

bool UGA_Flower_CrystalSeed::CanStart(const AEGChessUnit& Actor) const
{
	const auto* Set = Actor.Spec().Definition->AbilitySet.Get();
	if (!Set)
	{
		return false;
	}
	const int32 Max = FMath::RoundToInt(Set->Value(TEXT("MaxActiveSeeds")));
	int32 Active = 0;
	for (AEGCombatObject* Object : Actor.GetWorld()->GetSubsystem<UEGBattleSubsystem>()->Objects())
	{
		if (const auto* Field = Cast<AEGDamageField>(Object); IsValid(Field) && Field->Source() == &Actor)
		{
			++Active;
		}
	}
	return Active < Max;
}

void UGA_Flower_CrystalSeed::Release(AEGChessUnit& Actor, AEGChessUnit* Victim)
{
	auto* Grid = Actor.GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->Board();
	if (!Grid)
	{
		return;
	}
	auto* Field = Battle()->SpawnObject<AEGDamageField>(Actor, Victim->GroundPosition());
	if (!Field)
	{
		return;
	}
	FEGDamageRequest Request(EGTags::DamageTypeUltimate, Param(TEXT("UltimateMultiplier")));
	Field->Configure(Param(TEXT("SeedDelay")), 1.f, 1, Grid->CellWidth * Param(TEXT("SeedRadiusCells")), Request,
					 CueFor(TEXT("Warning"), EGTags::GameplayCueMonsterSeed),
					 CueFor(TEXT("Pulse"), EGTags::GameplayCueMonsterBloom), true);
}
