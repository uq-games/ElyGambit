#include "Abilities/GA_Griseo.h"

#include "Abilities/Tasks/AbilityTask_WaitGameplayEvent.h"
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

void UGA_Griseo_SummonKnight::BeginPassive()
{
	auto& Actor = *Unit();
	const auto& Children = Actor.Spec().Definition->SummonUnits;
	auto* Profile = Children.IsEmpty() ? nullptr : Children[0].Get();
	auto* Grid = GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->Board();
	if (!Profile || !Grid)
	{
		return;
	}
	auto Stats = Profile->EvaluateStats(Actor.Spec().Level);
	Stats.MaxHealth = Actor.Attributes().GetMaxHealth() * Param(TEXT("KnightHealthRatio"));
	Stats.AttackPower = Actor.Attributes().GetAttackPower() * Param(TEXT("KnightAttackRatio"));
	const int32 Row = Actor.Team() == EEGTeam::Allies ? Grid->PlayerRows - 1 : Grid->Rows - Grid->PlayerRows;
	auto* Knight = Battle()->SpawnSummon(Actor, *Profile, FIntPoint(Actor.Spec().Cell.X, Row), Stats);
	if (!Knight)
	{
		return;
	}
	FEGCombatEffects::Cue(Actor, *Knight, CueFor(TEXT("Knight")));
	// The knight owns its aura. Its lifetime is independent of the summoning hero.
	const float Aura = Param(TEXT("PassiveSpeedBonus"));
	if (Aura > 0.f)
	{
		FEGCombatEffects::Signal(*Knight, Actor, EGTags::EventCombatSummon, Aura, Parameters());
	}
}

void UGA_Knight_Sentry::BeginPassive()
{
	auto* Wait =
		UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(this, EGTags::EventCombatSummon, nullptr, true, true);
	Wait->EventReceived.AddDynamic(this, &UGA_Knight_Sentry::ReceiveAura);
	Wait->ReadyForActivation();
	Battle()->OnSimulationStep.AddUObject(this, &UGA_Knight_Sentry::Scan);
}

void UGA_Knight_Sentry::ReceiveAura(FGameplayEventData Event)
{
	if (!InRound() || Event.EventMagnitude <= 0.f)
	{
		return;
	}
	auto& Knight = *Unit();
	const auto* Creator = Cast<AEGChessUnit>(Event.Target.Get());
	if (!Creator || Creator->Id() != Knight.Spec().OwnerId || Creator->Round() != Knight.Round())
	{
		return;
	}
	Track(Knight,
		  FEGCombatEffects::State(Knight, Knight, EGTags::StateKnightUpgraded, UGameplayEffect::INFINITE_DURATION));
	for (auto* Ally : Battle()->Team(Knight.Team()))
	{
		if (Ally->Spec().Definition->Role != EEGUnitRole::Hero ||
			Ally->GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateKnightAura))
		{
			continue;
		}
		Track(*Ally,
			  FEGCombatEffects::Apply(Knight, *Ally, UGE_GriseoAdult_KnightAura::StaticClass(), EGTags::StateKnightAura,
									  1.f + Event.EventMagnitude, UGameplayEffect::INFINITE_DURATION));
	}
	if (const auto* Grant = Cast<UEGAbilitySet>(Event.OptionalObject.Get()))
	{
		FEGCombatEffects::Cue(Knight, Knight, Grant->Cues.FindRef(TEXT("Aura")));
	}
}

void UGA_Knight_Sentry::Scan(float DeltaTime)
{
	if (!InRound() || !Unit()->CanAct())
	{
		return;
	}
	auto& Knight = *Unit();
	bool bFound = false;
	const float Duration = Param(TEXT("TauntDuration"));
	for (auto* Enemy : Battle()->Within(OpposingTeam(), Knight.GroundPosition(), Param(TEXT("AreaRadius"))))
	{
		if (Enemy->GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateControlTaunt))
		{
			continue;
		}
		const auto Handle = FEGCombatEffects::State(Knight, *Enemy, EGTags::StateControlTaunt, Duration);
		if (!Handle.IsValid())
		{
			continue;
		}
		Track(*Enemy, Handle);
		Enemy->Brain()->ForceTarget(&Knight, Duration);
		bFound = true;
	}
	if (bFound)
	{
		Battle()->OnSimulationStep.RemoveAll(this);
		FEGCombatEffects::Cue(Knight, Knight, CueFor(TEXT("Taunt")), Param(TEXT("AreaRadius")));
	}
}

void UGA_Griseo_Bubble::BeginPassive()
{
	Listen(90);
	Battle()->OnAction.AddUObject(this, &UGA_Griseo_Bubble::OnAction);
	Attacks = 0;
	Refresh();
}

void UGA_Griseo_Bubble::Refresh()
{
	auto& Actor = *Unit();
	FEGCombatEffects::Apply(Actor, Actor, UGE_Griseo_PrismaticBubble::StaticClass(), EGTags::StateBubble, 1.f,
							Param(TEXT("BubbleSeconds")));
	FEGCombatEffects::Cue(Actor, Actor, CueFor(TEXT("Bubble")));
}

void UGA_Griseo_Bubble::OnAction(AEGChessUnit& Actor, FGameplayTag Action)
{
	if (&Actor == Unit() && Action == EGTags::Ultimate && InRound())
	{
		Refresh();
	}
}

void UGA_Griseo_Bubble::AfterDamage(AEGChessUnit& Source, AEGChessUnit& Target, const FEGCombatResolution& Receipt)
{
	if (&Source != Unit() || !Receipt.bBasic || !Receipt.Hit() || !InRound())
	{
		return;
	}
	if (++Attacks >= FMath::RoundToInt(Param(TEXT("BubbleHitCount"))))
	{
		Attacks = 0;
		Refresh();
	}
}

void UGA_Griseo_Bubble::InterceptDamage(AEGChessUnit& Source, AEGChessUnit& Target, FEGDamageEvaluation& Hit)
{
	if (&Target != Unit() || Hit.Request.Cause == EGTags::DamageExecution || Hit.Damage <= 0.f ||
		!Target.GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateBubble))
	{
		return;
	}
	if (!FEGCombatEffects::Revoke(Target, Target, EGTags::StateBubble))
	{
		return;
	}
	Hit.Damage = 0.f;
	Hit.Receipt.bPrevented = true;
	FEGCombatEffects::Apply(Target, Target, UGE_EGGuard::StaticClass(), EGTags::StateBubbleGuard,
							Param(TEXT("BubbleBreakReduction")), Param(TEXT("BubbleBreakSeconds")));
	FEGCombatEffects::Cue(Target, Target, CueFor(TEXT("Guard")));
}

void AEGPaintField::Open(float InDuration, float InRadius, float InReduction)
{
	Duration = InDuration;
	Radius = InRadius;
	Reduction = InReduction;
	Step(0.f);
}

void AEGPaintField::Step(float DeltaTime)
{
	auto* Actor = Source();
	if (!Actor || Age() >= Duration)
	{
		Destroy();
		return;
	}
	const auto InRange = Battle()->Within(Actor->Team(), GetActorLocation(), Radius);
	for (auto It = Recipients.CreateIterator(); It; ++It)
	{
		auto* Ally = It.Key().Get();
		if (Ally && InRange.Contains(Ally))
		{
			continue;
		}
		if (Ally)
		{
			Ally->GetAbilitySystemComponent()->RemoveActiveGameplayEffect(It.Value());
		}
		It.RemoveCurrent();
	}
	for (auto* Ally : InRange)
	{
		if (!Recipients.Contains(Ally))
		{
			Recipients.Add(Ally, FEGCombatEffects::Apply(*Actor, *Ally, UGE_EGGuard::StaticClass(),
														 EGTags::StatePaintGuard, Reduction, Duration - Age()));
		}
	}
}

void AEGPaintField::EndPlay(const EEndPlayReason::Type Reason)
{
	auto Old = MoveTemp(Recipients);
	for (const auto& Pair : Old)
	{
		if (auto* Member = Pair.Key.Get(); Member && Member->Round() == Round())
		{
			Member->GetAbilitySystemComponent()->RemoveActiveGameplayEffect(Pair.Value);
		}
	}
	Super::EndPlay(Reason);
}

void UGA_Griseo_Paint::Release(AEGChessUnit& Actor, AEGChessUnit* Victim)
{
	const FVector Center = Actor.GroundPosition();
	for (AEGCombatObject* Object : Battle()->Objects())
	{
		if (IsValid(Object) && Object->IsA<AEGPaintField>() && Object->Source() == &Actor)
		{
			Object->Destroy();
		}
	}
	if (auto* Field = Battle()->SpawnObject<AEGPaintField>(Actor, Center))
	{
		Field->Open(Param(TEXT("FieldSeconds")), Param(TEXT("FieldRadius")), Param(TEXT("FieldReduction")));
		FEGCombatEffects::Cue(Actor, Actor, CueFor(TEXT("Field")), Param(TEXT("FieldRadius")));
	}
	auto* Grid = GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->Board();
	if (!Grid)
	{
		return;
	}
	const float Radius = Grid->CellWidth * Param(TEXT("SupportRadiusCells"));
	const float Size = Actor.Attributes().GetMaxHealth() *
					   Param(Actor.Tier() > 0 ? TEXT("ShieldRatioAdvanced") : TEXT("ShieldRatio")) *
					   Actor.Attributes().GetSkillMultiplier();
	for (auto* Knight : Battle()->FindSummonsByTag(Actor.Id()))
	{
		for (auto* Ally : Battle()->Within(Actor.Team(), Knight->GroundPosition(), Radius))
		{
			FEGCombatEffects::Shield(Actor, *Ally, Size, Param(TEXT("SupportSeconds")), EGTags::StateProtectShield);
		}
	}
	if (Actor.Tier() >= 2)
	{
		for (auto* Ally : Battle()->Within(Actor.Team(), Center, Radius))
		{
			FEGCombatEffects::Apply(Actor, *Ally, UGE_EGPower::StaticClass(), EGTags::StatePaintPower,
									1.f + Param(TEXT("AttackBonus")), Param(TEXT("SupportSeconds")));
		}
	}
}

void UGA_GriseoAdult_Meteor::Release(AEGChessUnit& Actor, AEGChessUnit* Victim)
{
	FEGCombatEffects::Cue(Actor, Actor, CueFor(TEXT("Impact")), Param(TEXT("UltimateRadius")), AimPoint());
	FEGDamageRequest Hit(EGTags::DamageTypeUltimate, TierParam(TEXT("SkillMultipliers")));
	for (auto* TargetUnit : Battle()->Within(OpposingTeam(), AimPoint(), Param(TEXT("UltimateRadius"))))
	{
		if (FEGCombatEffects::Damage(Actor, *TargetUnit, Hit).Hit() && Actor.Tier() >= 2 && TargetUnit->IsFighting())
		{
			FEGCombatEffects::State(Actor, *TargetUnit, EGTags::ControlStun, Param(TEXT("MeteorStunSeconds")));
		}
	}
	const float Speed = Param(Actor.Tier() > 0 ? TEXT("AdvancedTeamSpeedBonus") : TEXT("TeamSpeedBonus"));
	for (auto* Ally : Battle()->Team(Actor.Team()))
	{
		FEGCombatEffects::Apply(Actor, *Ally, UGE_EGHaste::StaticClass(), EGTags::StateMeteorHaste,
								1.f + Speed * Actor.Attributes().GetSkillMultiplier(), Param(TEXT("TeamSpeedSeconds")));
	}
}
