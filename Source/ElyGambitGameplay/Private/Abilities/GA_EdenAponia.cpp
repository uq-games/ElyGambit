#include "Abilities/GA_EdenAponia.h"

#include "AbilitySystemComponent.h"
#include "Board/EGBoardNavigationSubsystem.h"
#include "Board/EGChessBoard.h"
#include "Board/EGChessUnit.h"
#include "Combat/EGBattleSubsystem.h"
#include "EGGameplayTags.h"
#include "Engine/World.h"
#include "GAS/EGAttributeSet.h"
#include "GAS/EGCombatEffects.h"

UGE_Eden_Song::UGE_Eden_Song()
{
	Period = FScalableFloat(1.f);
	bExecutePeriodicEffectOnApplication = false;
	CallerModifier(UEGAttributeSet::GetManaAttribute(), EGameplayModOp::AddBase, EGTags::DataAmount);
}

void UGA_Eden_Notes::BeginPassive()
{
	Listen(50, EEGDamageScope::Outgoing, EGTags::DamageTypeBasic);
	Battle()->OnSimulationStep.AddUObject(this, &UGA_Eden_Notes::Pay);
}

void UGA_Eden_Notes::AfterDamage(AEGChessUnit& Source, AEGChessUnit& Target, const FEGCombatResolution& Receipt)
{
	if (!InRound() || !Receipt.bBasic || !Receipt.Hit())
	{
		return;
	}
	if (Source.GetAbilitySystemComponent()->GetTagCount(EGTags::StateNote) < Param(TEXT("AttacksPerNote")))
	{
		Track(Source,
			  FEGCombatEffects::State(Source, Source, EGTags::StateNote, UGameplayEffect::INFINITE_DURATION, true));
	}
	Pay(0.f);
}

void UGA_Eden_Notes::Pay(float DeltaTime)
{
	if (!InRound())
	{
		return;
	}
	auto& Actor = *Unit();
	auto* ASC = Actor.GetAbilitySystemComponent();
	if (ASC->GetTagCount(EGTags::StateNote) < Param(TEXT("AttacksPerNote")))
	{
		return;
	}
	TArray<AEGChessUnit*> Receivers;
	for (auto* Ally : Battle()->Team(Actor.Team()))
	{
		const auto& Stats = Ally->Attributes();
		if (Ally == &Actor || Ally->Spec().Definition->Role != EEGUnitRole::Hero || Stats.GetMaxMana() <= 0.f ||
			Stats.GetMana() >= Stats.GetMaxMana() ||
			Ally->GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateBlockManaGain))
		{
			continue;
		}
		Receivers.Add(Ally);
	}
	if (Receivers.IsEmpty())
	{
		return;
	}
	Receivers.StableSort(
		[](const AEGChessUnit& A, const AEGChessUnit& B)
		{
			return A.Attributes().GetMana() / A.Attributes().GetMaxMana() <
				   B.Attributes().GetMana() / B.Attributes().GetMaxMana();
		});
	FEGCombatEffects::Revoke(Actor, Actor, EGTags::StateNote);
	const int32 Count = Actor.Tier() >= 2 && ASC->HasMatchingGameplayTag(EGTags::StateSong) ? 2 : 1;
	for (int32 I = 0; I < FMath::Min(Count, Receivers.Num()); ++I)
	{
		const float Actual = FEGCombatEffects::Mana(Actor, *Receivers[I],
													Param(TEXT("NoteMana")) * Actor.Attributes().GetSkillMultiplier());
		if (Actual > 0.f)
		{
			FEGCombatEffects::Cue(Actor, *Receivers[I], CueFor(TEXT("Note")), Actual);
		}
	}
}

void UGA_Eden_Concerto::Release(AEGChessUnit& Actor, AEGChessUnit* Victim)
{
	const auto* Grid = GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->Board();
	if (!Grid)
	{
		return;
	}
	const auto& Stats = Actor.Attributes();
	const float Radius = Grid->CellWidth * Param(TEXT("HealingRadiusCells"));
	const float Duration = Param(TEXT("SongSeconds"));
	const float Mana = Param(Actor.Tier() > 0 ? TEXT("AdvancedSongManaPerSecond") : TEXT("SongManaPerSecond")) *
					   Stats.GetSkillMultiplier();
	FEGCombatEffects::State(Actor, Actor, EGTags::StateSong, Duration);
	for (auto* Ally : Battle()->Team(Actor.Team()))
	{
		if (FVector::Dist2D(Actor.GroundPosition(), Ally->GroundPosition()) <= Radius)
		{
			FEGCombatEffects::Heal(
				Actor, *Ally, Stats.GetAttackPower() * Param(TEXT("HealingMultiplier")) * Stats.GetSkillMultiplier());
		}
		if (Ally != &Actor && Ally->Spec().Definition->Role == EEGUnitRole::Hero)
		{
			FEGCombatEffects::Apply(Actor, *Ally, UGE_Eden_Song::StaticClass(), EGTags::StateSong, Mana, Duration);
			FEGCombatEffects::Cue(Actor, *Ally, CueFor(TEXT("Song")), Mana);
		}
	}
	FEGCombatEffects::Cue(Actor, Actor, CueFor(TEXT("Pulse")), Radius);
}

void UGA_Aponia_Discipline::BeginPassive()
{
	NextLightning = 0.f;
	Listen(55, EEGDamageScope::Any, EGTags::DamageTypeBasic);
}

void UGA_Aponia_Discipline::AfterDamage(AEGChessUnit& Source, AEGChessUnit& Target, const FEGCombatResolution& Receipt)
{
	if (!InRound() || !Receipt.Hit() || !Receipt.bBasic || &Source == Unit() || Source.Team() != Unit()->Team() ||
		Source.Spec().Definition->Role != EEGUnitRole::Hero)
	{
		return;
	}
	auto& Actor = *Unit();
	auto* ASC = Actor.GetAbilitySystemComponent();
	if (ASC->HasMatchingGameplayTag(EGTags::StateJudgment))
	{
		if (Actor.Tier() < 2 || Battle()->Elapsed() < NextLightning || !Target.CanBeTargeted())
		{
			return;
		}
		NextLightning = Battle()->Elapsed() + Param(TEXT("LightningInterval"));
		FEGCombatEffects::Cue(Actor, Target, CueFor(TEXT("Lightning")));
		FEGCombatEffects::Damage(Actor, Target,
								 FEGDamageRequest(EGTags::DamageTypeUltimate, Param(TEXT("LightningMultiplier"))));
		return;
	}
	if (ASC->HasMatchingGameplayTag(EGTags::Casting))
	{
		return;
	}
	const int32 Stacks = ASC->GetTagCount(EGTags::StateDiscipline);
	if (Stacks < Param(TEXT("DisciplineLimit")))
	{
		Track(Actor, FEGCombatEffects::Apply(Actor, Actor, UGE_Aponia_Discipline::StaticClass(),
											 EGTags::StateDiscipline, 1.f, UGameplayEffect::INFINITE_DURATION, true));
		FEGCombatEffects::Cue(Actor, Actor, CueFor(TEXT("Discipline")), float(Stacks + 1));
	}
	FEGCombatEffects::Mana(Actor, Actor, Param(TEXT("AllyAttackMana")) * Actor.Attributes().GetSkillMultiplier());
}

void AEGAponiaVerdict::Open(int32 Count, float Seconds, float PenaltyScale, float FinalScale, float Radius,
							FGameplayTag PenaltyCue, FGameplayTag FinalCue)
{
	Left = Count;
	Duration = FMath::Max(.01f, Seconds);
	Interval = Duration / FMath::Max(1, Count);
	Next = Interval * .5f;
	Strike = PenaltyScale;
	Finisher = FinalScale;
	Range = Radius;
	Lightning = PenaltyCue;
	Verdict = FinalCue;
	if (auto* Actor = Source())
	{
		for (const FGameplayTag Tag : TArray<FGameplayTag>{EGTags::StateJudgment, EGTags::StateInvulnerable,
														   EGTags::StateUntargetable, EGTags::Acting})
		{
			Locks.Add(FEGCombatEffects::State(*Actor, *Actor, Tag, UGameplayEffect::INFINITE_DURATION));
		}
	}
}

void AEGAponiaVerdict::Step(float DeltaTime)
{
	while (Left > 0 && Age() >= Next && Source())
	{
		--Left;
		Next += Interval;
		auto* Selected = Battle()->Nearest(*Source(), Opponents());
		if (!Selected)
		{
			break;
		}
		FEGCombatEffects::Cue(*Source(), *Selected, Lightning);
		FEGDamageRequest Request(EGTags::DamageTypePeriodic, Strike);
		Request.bSkill = true;
		FEGCombatEffects::Damage(*Source(), *Selected, Request);
	}
	if (Age() < Duration || !Source())
	{
		return;
	}
	auto& Actor = *Source();
	FEGCombatEffects::Cue(Actor, Actor, Verdict, Range, GetActorLocation());
	for (auto* Enemy : Battle()->Within(Opponents(), GetActorLocation(), Range))
	{
		FEGCombatEffects::Damage(Actor, *Enemy, FEGDamageRequest(EGTags::DamageTypeUltimate, Finisher));
	}
	Destroy();
}

void AEGAponiaVerdict::EndPlay(const EEndPlayReason::Type Reason)
{
	if (auto* Actor = Source())
	{
		for (const auto Handle : Locks)
		{
			Actor->GetAbilitySystemComponent()->RemoveActiveGameplayEffect(Handle);
		}
	}
	Locks.Reset();
	Super::EndPlay(Reason);
}

void UGA_Aponia_Verdict::Release(AEGChessUnit& Actor, AEGChessUnit* Victim)
{
	auto* Field = Battle()->SpawnObject<AEGAponiaVerdict>(Actor, AimPoint());
	if (!Field)
	{
		return;
	}
	const int32 Stacks = FEGCombatEffects::Revoke(Actor, Actor, EGTags::StateDiscipline);
	Field->Open(Stacks, Param(TEXT("JudgmentSeconds")),
				Param(Actor.Tier() > 0 ? TEXT("AdvancedPenaltyMultiplier") : TEXT("PenaltyMultiplier")),
				TierParam(TEXT("SkillMultipliers")), Param(TEXT("UltimateRadius")), CueFor(TEXT("Penalty")),
				CueFor(TEXT("Verdict")));
}
