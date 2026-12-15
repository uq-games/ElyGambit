#include "Abilities/GA_Hua.h"

#include "Abilities/Tasks/AbilityTask_WaitGameplayEvent.h"
#include "Board/EGBoardNavigationSubsystem.h"
#include "Board/EGChessBoard.h"
#include "Board/EGChessUnit.h"
#include "Combat/EGBattleSubsystem.h"
#include "EGGameplayTags.h"
#include "Engine/World.h"
#include "GAS/EGAttributeSet.h"
#include "GAS/EGCombatEffects.h"

void UGA_Hua_Rebirth::BeginPassive()
{
	bSpent = false;
	auto* Fatal =
		UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(this, EGTags::EventCombatFatalDamage, nullptr, true, true);
	Fatal->EventReceived.AddDynamic(this, &UGA_Hua_Rebirth::Prevent);
	Fatal->ReadyForActivation();
}

void UGA_Hua_Rebirth::Prevent(FGameplayEventData Event)
{
	if (bSpent || !InRound() || Event.Instigator.Get() != Unit())
	{
		return;
	}
	auto& Actor = *Unit();
	bSpent = true;
	Remaining = FMath::Max(.01f, Param(TEXT("ReviveDelay")));
	for (const FGameplayTag Tag :
		 TArray<FGameplayTag>{EGTags::StatePreventDeath, EGTags::StateReviving, EGTags::StateUntargetable,
							  EGTags::StateInvulnerable, EGTags::StateRevivalSpent})
	{
		Track(Actor, FEGCombatEffects::State(Actor, Actor, Tag, UGameplayEffect::INFINITE_DURATION));
	}
	Battle()->OnSimulationStep.AddUObject(this, &UGA_Hua_Rebirth::Step);
}

void UGA_Hua_Rebirth::Step(float DeltaTime)
{
	Remaining -= DeltaTime;
	if (!InRound() || Remaining > 0.f)
	{
		return;
	}
	auto& Actor = *Unit();
	Battle()->OnSimulationStep.RemoveAll(this);
	const auto& Stats = Actor.Attributes();
	FEGCombatEffects::Heal(Actor, Actor, Stats.GetMaxHealth() * Param(TEXT("ReviveHealthRatio")) - Stats.GetHealth());
	const float Bonus = Param(TEXT("ReviveAttackBonus"));
	if (Bonus > 0.f)
	{
		Track(Actor, FEGCombatEffects::Apply(Actor, Actor, UGE_EGPower::StaticClass(), EGTags::StateRevivalPower,
											 1.f + Bonus, UGameplayEffect::INFINITE_DURATION));
	}
	for (const FGameplayTag Tag : TArray<FGameplayTag>{EGTags::StatePreventDeath, EGTags::StateInvulnerable,
													   EGTags::StateUntargetable, EGTags::StateReviving})
	{
		FEGCombatEffects::Revoke(Actor, Actor, Tag);
	}
	FEGCombatEffects::Cue(Actor, Actor, CueFor(TEXT("Revive")), Stats.GetHealth());
	FEGCombatEffects::Signal(Actor, Actor, EGTags::EventCombatRevived, Stats.GetHealth());
}

void UGA_Hua_Descent::BeginCast()
{
	auto* Nav = GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>();
	if (!Nav->LandingCell(*Unit(), AimPoint(), Landing) || !Nav->Reserve(*Unit(), Landing))
	{
		StopCast(true);
	}
}

void UGA_Hua_Descent::Release(AEGChessUnit& Actor, AEGChessUnit* Victim)
{
	auto* Nav = GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>();
	if (auto* Grid = Nav->Board())
	{
		Nav->Relocate(Actor, Grid->CellToWorld(Landing));
	}
	Actor.Face(AimPoint());
	FEGCombatEffects::Cue(Actor, Actor, CueFor(TEXT("Impact")), Param(TEXT("UltimateRadius")), AimPoint());
	for (auto* Enemy : Battle()->Within(OpposingTeam(), AimPoint(), Param(TEXT("UltimateRadius"))))
	{
		const FEGDamageRequest Hit(EGTags::DamageTypeUltimate, TierParam(TEXT("SkillMultipliers")));
		if (!FEGCombatEffects::Damage(Actor, *Enemy, Hit).Hit() || !Enemy->IsFighting() || Actor.Tier() < 1)
		{
			continue;
		}
		FEGCombatEffects::Apply(Actor, *Enemy, UGE_EGArmorScale::StaticClass(), EGTags::StateArmorBroken,
								1.f - Param(TEXT("ArmorReduction")), Param(TEXT("ArmorSeconds")));
		FEGCombatEffects::Cue(Actor, *Enemy, CueFor(TEXT("ArmorBreak")));
	}
}

void UGA_Hua_Descent::FinishCast(bool bCancelled)
{
	if (auto* Actor = Unit())
	{
		if (auto* Nav = Actor->GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>())
		{
			Nav->Release(*Actor);
		}
	}
	Landing = FIntPoint(INDEX_NONE, INDEX_NONE);
}

void UGA_CollapsedHua_Burn::BeginCast()
{
	auto& Actor = *Unit();
	PaidHealth =
		FEGCombatEffects::Sacrifice(Actor, Actor.Attributes().GetHealth() * Param(TEXT("BurnCurrentHealthRatio")));
	FEGCombatEffects::Cue(Actor, Actor, CueFor(TEXT("Burn")), PaidHealth);
}

void UGA_CollapsedHua_Burn::Release(AEGChessUnit& Actor, AEGChessUnit* Victim)
{
	const float Radius = Param(TEXT("UltimateRadius"));
	const FVector Center = Actor.GroundPosition();
	FEGCombatEffects::Cue(Actor, Actor, CueFor(TEXT("Impact")), Radius);
	for (auto* Ally : Battle()->Team(Actor.Team()))
	{
		if (Ally == &Actor || !Ally->CanBeTargeted() || Ally->Spec().Definition->Role != EEGUnitRole::Hero)
		{
			continue;
		}
		const auto Handle = FEGCombatEffects::Shield(Actor, *Ally, PaidHealth * Param(TEXT("BurnShieldRatio")),
													 Param(TEXT("BurnShieldSeconds")), EGTags::StatePhoenixGuard);
		if (Handle.IsValid())
		{
			FEGCombatEffects::Cue(Actor, *Ally, CueFor(TEXT("Shield")));
		}
	}
	const FEGDamageRequest Hit(EGTags::DamageTypeUltimate, TierParam(TEXT("SkillMultipliers")), PaidHealth);
	for (auto* Enemy : Battle()->Within(OpposingTeam(), Center, Radius))
	{
		FEGCombatEffects::Damage(Actor, *Enemy, Hit);
	}
}

void UGA_CollapsedHua_Burn::FinishCast(bool bCancelled)
{
	if (InRound() && PaidHealth > 0.f)
	{
		auto& Actor = *Unit();
		const float Missing =
			Actor.Attributes().GetMaxHealth() * Param(TEXT("RecoveryHealthRatio")) - Actor.Attributes().GetHealth();
		const float Recovery = bCancelled && !HasCommittedImpact() ? PaidHealth : Missing;
		if (Recovery > 0.f)
		{
			FEGCombatEffects::Heal(Actor, Actor, Recovery);
		}
	}
	PaidHealth = 0.f;
}
