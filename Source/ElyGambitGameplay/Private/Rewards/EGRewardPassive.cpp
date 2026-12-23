#include "Rewards/EGRewardPassive.h"

#include "AbilitySystemComponent.h"
#include "Board/EGBoardNavigationSubsystem.h"
#include "Board/EGChessBoard.h"
#include "Board/EGChessUnit.h"
#include "Combat/EGBattleSubsystem.h"
#include "EGGameplayTags.h"
#include "Engine/World.h"
#include "GAS/EGAttributeSet.h"
#include "GAS/EGCombatEffects.h"

void UEGRewardPassive::BeginPassive()
{
	Id = Battle()->RewardId(Parameters()->SourceTag);
	if (!Id.IsNone() && Data())
	{
		Open();
	}
}

const UEGStigmataDataAsset* UEGRewardPassive::Data() const
{
	return Battle()->Reward(Id);
}

FEGSharedProc& UEGRewardPassive::TeamProc()
{
	return Battle()->Shared(TEGWriteKey<UEGRewardPassive>(), Id);
}

FEGRewardTotals& UEGRewardPassive::Totals()
{
	return Battle()->Track(TEGWriteKey<UEGRewardPassive>(), Id);
}

void UEGRewardPassive::Signal(float Magnitude, AEGChessUnit* At, bool bShieldContact)
{
	if (!InRound())
	{
		return;
	}
	++Totals().Triggers;
	auto& Receiver = At ? *At : *Unit();
	FEGCombatEffects::Signal(*Unit(), Receiver, EGTags::EventReward, Magnitude, Data());
	FEGCombatEffects::Cue(*Unit(), Receiver, CueFor(TEXT("Trigger")), bShieldContact ? -Magnitude : Magnitude, Receiver.GroundPosition());
}

void UEGRewardPassive::Bonus(TSubclassOf<UGE_EGTimed> Effect, FGameplayTag Tag, float Value, float Seconds)
{
	Track(*Unit(), FEGCombatEffects::Apply(*Unit(), *Unit(), Effect, Tag, Value, Seconds, true, Parameters()));
}

void UEGRewardPassive::Health(float Amount)
{
	if (Unit()->Spec().bInheritsVitals)
	{
		return;
	}
	Bonus(UGE_Reward_MaxHealth::StaticClass(), EGTags::StateRewardHealth, 1.f + Amount);
	FEGCombatEffects::Replenish(*Unit());
}

void UEGRewardPassive::Mana(AEGChessUnit& Receiver, float Amount)
{
	const float Gain = FEGCombatEffects::Mana(*Unit(), Receiver, Amount);
	if (Gain > 0.f)
	{
		Totals().ManaRestored += Gain;
	}
}

void UEGRewardPassive::Splash(AEGChessUnit& Target, float Cells, float Scale, float Raw)
{
	const auto* Board = GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->Board();
	const float Radius = Cells * Board->CellWidth;
	FEGDamageRequest Request(EGTags::DamageTypeStigmata, Scale, Raw);
	Request.Origin = Id;
	Request.bPrimaryHit = false;
	Request.bAllowMana = false;
	Request.bCanEvade = false;
	Request.ExpectedRound = Round();
	const auto Point = Target.GroundPosition();
	Signal(Radius, &Target);
	for (auto* Victim : Battle()->Within(OpposingTeam(), Point, Radius))
	{
		if (InRound())
		{
			FEGCombatEffects::Damage(*Unit(), *Victim, Request);
		}
	}
}

UGE_Reward_MaxHealth::UGE_Reward_MaxHealth()
{
	CallerModifier(UEGAttributeSet::GetMaxHealthAttribute(), EGameplayModOp::MultiplyCompound, EGTags::DataAmount);
}

UGE_Reward_Skill::UGE_Reward_Skill()
{
	CallerModifier(UEGAttributeSet::GetSkillMultiplierAttribute(), EGameplayModOp::MultiplyAdditive,
				   EGTags::DataAmount);
}

void UGA_Reward_LoveBeginning::Open()
{
	float Amount = Param(TEXT("LoveTeamSpeed"));
	if (Data()->Recipients.HasTagExact(Unit()->Spec().Definition->HeroTag))
	{
		Amount += Param(TEXT("LoveSpeed"));
	}
	Bonus(UGE_EGHaste::StaticClass(), EGTags::StateRewardSpeed, 1.f + Amount);
	Signal(Amount);
	Battle()->OnSimulationStep.AddUObject(this, &UGA_Reward_LoveBeginning::Step);
}

void UGA_Reward_LoveBeginning::Step(float)
{
	if (!InRound())
	{
		return;
	}
	auto& Proc = TeamProc();
	const float Interval = Param(TEXT("LoveInterval"));
	if (Interval <= 0.f || Battle()->Elapsed() < (Proc.Counter + 1) * Interval)
	{
		return;
	}
	// All holders share the clock. Rotate the origin among living heroes, independent of the shop RNG.
	auto Heroes = Battle()->Team(Unit()->Team());
	Heroes.RemoveAll([](const AEGChessUnit* U) { return U->Spec().OwnerId.IsValid(); });
	if (Heroes.IsEmpty() || Heroes[Proc.Counter % Heroes.Num()] != Unit())
	{
		return;
	}
	++Proc.Counter;
	auto& Actor = *Unit();
	const float Radius = Param(TEXT("LoveRadius")) * GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->Board()->CellWidth;
	Signal(Radius);
	for (auto* Ally : Battle()->Within(Actor.Team(), Actor.GroundPosition(), Radius))
	{
		Track(*Ally, FEGCombatEffects::Apply(Actor, *Ally, UGE_EGHaste::StaticClass(), EGTags::StateRewardBloom,
			1.f + Param(TEXT("LoveHaste")), Param(TEXT("LoveDuration")), false, Parameters()));
	}
	if (auto* Target = Battle()->Nearest(Actor, OpposingTeam()))
	{
		FEGDamageRequest Arrow(EGTags::DamageTypeStigmata, Param(TEXT("LoveArrow")));
		Arrow.Origin = Id;
		Arrow.bPrimaryHit = Arrow.bAllowMana = Arrow.bCanEvade = false;
		Arrow.ExpectedRound = Round();
		FEGCombatEffects::Cue(Actor, *Target, CueFor(TEXT("Trigger")), -1.f, Target->GroundPosition());
		FEGCombatEffects::Damage(Actor, *Target, Arrow);
	}
}

void UGA_Reward_Flawless::Open()
{
	Bonus(UGE_Reward_Skill::StaticClass(), EGTags::StateRewardSkill, 1.f + Param(TEXT("FlawlessSkillBonus")));
	if (Data()->Recipients.HasTagExact(Unit()->Spec().Definition->HeroTag))
	{
		Bonus(UGE_EGTimed::StaticClass(), EGTags::StateExtraDuration, Param(TEXT("FlawlessSeconds")));
	}
	Listen(10, EEGDamageScope::Outgoing);
	Signal();
}

void UGA_Reward_Flawless::ModifyDamage(AEGChessUnit& From, AEGChessUnit& To, FEGDamageEvaluation& Hit)
{
	if (!Hit.Receipt.bSkill)
	{
		return;
	}
	Hit.CreditMultiplier(Id, 1.f + Param(TEXT("FlawlessSkillBonus")));
	if (Hit.Receipt.Cause == EGTags::DamageFinisher)
	{
		Hit.Amplify(Id, Param(TEXT("FlawlessFinisherMultiplier")) - 1.f);
	}
}

void UGA_Reward_Form::Open()
{
	Bonus(UGE_Reward_Skill::StaticClass(), EGTags::StateRewardSkill, 1.f + Param(TEXT("FormSkillBonus")));
	Listen(10, EEGDamageScope::Outgoing);
	Signal();
}

void UGA_Reward_Form::ModifyDamage(AEGChessUnit& From, AEGChessUnit& To, FEGDamageEvaluation& Hit)
{
	if (Hit.Receipt.bSkill)
	{
		Hit.CreditMultiplier(Id, 1.f + Param(TEXT("FormSkillBonus")));
	}
}

void UGA_Reward_Infinity::Open()
{
	Stacks = 0;
	IntervalIndex = FMath::FloorToInt(Battle()->Elapsed() / FMath::Max(.1f, Param(TEXT("InfinityInterval"))));
	if (Unit()->Spec().OwnerId.IsValid())
	{
		// The summon inherits the owner's vitals first. Its own bonus is independent of that snapshot.
		Bonus(UGE_Reward_MaxHealth::StaticClass(), EGTags::StateRewardHealth, 1.f + Param(TEXT("InfinityHealth")));
		FEGCombatEffects::Replenish(*Unit());
	}
	Battle()->OnSimulationStep.AddUObject(this, &UGA_Reward_Infinity::Step);
	Battle()->OnEliminated.AddUObject(this, &UGA_Reward_Infinity::Lost);
	Listen(10, EEGDamageScope::Outgoing);
}

void UGA_Reward_Infinity::Step(float)
{
	const int32 Due = FMath::FloorToInt(Battle()->Elapsed() / FMath::Max(.1f, Param(TEXT("InfinityInterval"))));
	while (IntervalIndex < Due && InRound())
	{
		++IntervalIndex;
		Absorb();
	}
}

void UGA_Reward_Infinity::Lost(AEGChessUnit& Ally)
{
	if (InRound() && Ally.Team() == Unit()->Team())
	{
		Absorb();
	}
}

void UGA_Reward_Infinity::Absorb()
{
	if (InRound() && Stacks < Param(TEXT("InfinityLimit")))
	{
		++Stacks;
		Bonus(UGE_EGPower::StaticClass(), EGTags::StateRewardInfinityStack, 1.f + Param(TEXT("InfinityPower")));
		Bonus(UGE_EGHaste::StaticClass(), EGTags::StateRewardInfinitySpeed, 1.f + Param(TEXT("InfinitySpeed")));
		Signal(float(Stacks));
	}
}

void UGA_Reward_Infinity::ModifyDamage(AEGChessUnit& From, AEGChessUnit& To, FEGDamageEvaluation& Hit)
{
	const float Attack = Hit.Request.Coefficient * From.Attributes().GetAttackPower();
	if (Attack > 0.f && Stacks)
	{
		Hit.CreditMultiplier(Id, 1.f + Stacks * Param(TEXT("InfinityPower")), Attack / (Attack + Hit.Request.Flat));
	}
}

void UGA_Reward_Unity::Open()
{
	Health(Param(TEXT("UnityHealthBonus")));
	Bonus(UGE_EGPowerScale::StaticClass(), EGTags::StateRewardPower, Param(TEXT("UnityDamageBonus")));
	Listen(10, EEGDamageScope::Outgoing);
	Signal();
}

void UGA_Reward_Unity::ModifyDamage(AEGChessUnit& From, AEGChessUnit& To, FEGDamageEvaluation& Hit)
{
	Hit.CreditMultiplier(Id, 1.f + Param(TEXT("UnityDamageBonus")));
}
