#include "Abilities/GA_Sakura.h"

#include "AbilitySystemComponent.h"
#include "Board/EGBoardNavigationSubsystem.h"
#include "Board/EGChessBoard.h"
#include "Board/EGChessUnit.h"
#include "Combat/EGBattleSubsystem.h"
#include "Combat/EGUnitAIComponent.h"
#include "EGGameplayTags.h"
#include "Engine/World.h"
#include "GAS/EGAttributeSet.h"
#include "GAS/EGCombatEffects.h"

void UGA_Sakura_Evade::BeginPassive()
{
	Listen(-50, EEGDamageScope::Incoming, EGTags::DamageTypeBasic);
}

void UGA_Sakura_Evade::ModifyDamage(AEGChessUnit& Source, AEGChessUnit& Target, FEGDamageEvaluation& Hit)
{
	if (!Hit.Receipt.bBasic || !Hit.Request.bCanEvade || Target.Team() == Source.Team() ||
		Target.GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateEvadeCooldown))
	{
		return;
	}
	const FVector Approach = (Source.GroundPosition() - Target.GroundPosition()).GetSafeNormal2D();
	if (FVector::DotProduct(Target.GetActorForwardVector(), Approach) < Param(TEXT("FrontalEvadeDot")))
	{
		return;
	}
	Hit.Evade();
	FEGCombatEffects::State(Target, Target, EGTags::StateEvadeCooldown, Param(TEXT("EvadeCooldownSeconds")));
	FEGCombatEffects::State(Target, Target, EGTags::StateCounterReady, UGameplayEffect::INFINITE_DURATION);
	FEGCombatEffects::Cue(Target, Target, CueFor(TEXT("Evade")));
}

void UGA_Sakura_Counter::Release(AEGChessUnit& Actor, AEGChessUnit* Victim)
{
	if (!Victim)
	{
		return;
	}
	if (!FEGCombatEffects::Revoke(Actor, Actor, EGTags::StateCounterReady))
	{
		Super::Release(Actor, Victim);
		return;
	}
	if (auto* Slash = Battle()->SpawnObject<AEGDelayedSlash>(Actor, Actor.GroundPosition()))
	{
		Slash->Mark({Victim}, *Parameters(), false);
	}
}

bool UGA_Sakura_Sheath::CanStart(const AEGChessUnit& Actor) const
{
	const auto* FocusActor = Actor.Brain()->Target();
	if (!FocusActor)
	{
		FocusActor = Actor.GetWorld()->GetSubsystem<UEGBattleSubsystem>()->Nearest(
			Actor, Actor.Team() == EEGTeam::Allies ? EEGTeam::Enemies : EEGTeam::Allies);
	}
	const auto* Rules = Actor.Spec().Definition->AbilitySet.Get();
	return FocusActor && Rules && Actor.GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->InAttackRange(
									 Actor, *FocusActor);
}

void UGA_Sakura_Sheath::BeginCast()
{
	Origin = Unit()->GroundPosition();
	Facing = Unit()->GetActorForwardVector().GetSafeNormal2D();
}

void UGA_Sakura_Sheath::Release(AEGChessUnit& Actor, AEGChessUnit* Victim)
{
	const float Cosine = FMath::Cos(FMath::DegreesToRadians(Param(TEXT("FanDegrees")) * .5f));
	TArray<AEGChessUnit*> Targets;
	const auto* Nav = Actor.GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>();
	const auto* Grid = Nav->Board();
	// A 300 cm fan would miss a stationary opponent one board square away.
	const float Radius = Grid ? FMath::Max3(Param(TEXT("UltimateRadius")), Grid->CellWidth, Grid->CellDepth)
							  : Param(TEXT("UltimateRadius"));
	for (auto* Other : Battle()->Team(OpposingTeam()))
	{
		if (!Other->CanBeTargeted())
		{
			continue;
		}
		// Face and test the same surface when the boss is behind its barrier.
		const FVector Offset = Nav->Contact(Actor, *Other) - Origin;
		if (Offset.Size2D() > Radius + 1.f)
		{
			continue;
		}
		const auto Direction = Offset.GetSafeNormal2D();
		if (FVector::DotProduct(Direction, Facing) >= Cosine - UE_KINDA_SMALL_NUMBER)
		{
			Targets.Add(Other);
		}
	}
	if (Targets.IsEmpty())
	{
		return;
	}
	if (auto* Slash = Battle()->SpawnObject<AEGDelayedSlash>(Actor, Origin))
	{
		Slash->Mark(Targets, *Parameters(), true);
	}
}

void AEGDelayedSlash::Mark(const TArray<AEGChessUnit*>& Targets, const UEGAbilitySet& Tuning, bool bUltimate)
{
	bFan = bUltimate;
	Data = &Tuning;
	Delay = Data->Value(TEXT("DelayedSlashSeconds"));
	for (auto* Victim : Targets)
	{
		Locked.Add(Victim);
		FEGCombatEffects::State(*Source(), *Victim, EGTags::StateMarked, Delay, true);
		FEGCombatEffects::Cue(*Source(), *Victim, Data->Cues.FindRef(TEXT("Mark")), Delay);
	}
}

void AEGDelayedSlash::Step(float DeltaTime)
{
	if (Age() < Delay)
	{
		return;
	}
	auto& Actor = *Source();
	bool bRefunded = false;
	for (const auto& Ref : Locked)
	{
		auto* Victim = Ref.Get();
		if (!Source() || !Victim || !Victim->CanBeTargeted() || Victim->Round() != Round())
		{
			continue;
		}
		const auto& Stats = Victim->Attributes();
		// The protected boss is held at 1 HP. Use the normal slash against the wall.
		const bool bExecute =
			bFan && Stats.GetHealth() <= Stats.GetMaxHealth() * Data->Value(TEXT("ExecuteHealthFraction")) &&
			!Victim->GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateBossBarrier);
		FEGDamageRequest Hit(bFan ? EGTags::DamageTypeUltimate : EGTags::DamageTypeBasic,
							 bFan ? Data->TierValue(TEXT("SkillMultipliers"), Actor.Tier())
								  : Data->Value(TEXT("CounterMultiplier")));
		if (bExecute)
		{
			Hit = FEGDamageRequest(EGTags::DamageExecution, 0.f, Stats.GetHealth());
		}
		FEGCombatEffects::Cue(Actor, *Victim, Data->Cues.FindRef(bExecute ? TEXT("Execution") : TEXT("Slash")));
		const auto Receipt = FEGCombatEffects::Damage(Actor, *Victim, Hit);
		if (Receipt.bLethal && bFan && Actor.Tier() >= 2 && !bRefunded)
		{
			bRefunded = true;
			FEGCombatEffects::Mana(Actor, Actor, Data->Value(TEXT("KillMana")));
		}
	}
	Destroy();
}
