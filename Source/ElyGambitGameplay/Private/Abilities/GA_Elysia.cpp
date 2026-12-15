#include "Abilities/GA_Elysia.h"

#include "AbilitySystemComponent.h"
#include "Board/EGBoardNavigationSubsystem.h"
#include "Board/EGChessBoard.h"
#include "Board/EGChessUnit.h"
#include "Combat/EGBattleSubsystem.h"
#include "Combat/EGCombatObject.h"
#include "EGGameplayTags.h"
#include "Engine/World.h"
#include "GAS/EGCombatEffects.h"

void UGA_Elysia_Basic::Release(AEGChessUnit& Actor, AEGChessUnit* Victim)
{
	if (!Victim)
	{
		return;
	}
	const int32 Interval = FMath::Max(1, FMath::RoundToInt(Param(TEXT("ChargedAttackInterval"))));
	const bool bCharged = ++Shots % Interval == 0;
	FEGDamageRequest Request(EGTags::DamageTypeBasic, bCharged ? Param(TEXT("ChargedMultiplier")) : BasicMultiplier());
	auto* Shot = Battle()->SpawnObject<AEGCombatProjectile>(Actor, Actor.GroundPosition() + FVector(0, 0, 210));
	if (!Shot)
	{
		return;
	}
	Shot->Launch(*Victim, Param(TEXT("ArrowFlightSeconds")), Request, 0.f,
				 CueFor(bCharged ? TEXT("Charged") : TEXT("Projectile")));
}

void UGA_Elysia_Passive::BeginPassive()
{
	Listen(10, EEGDamageScope::Outgoing);
}

void UGA_Elysia_Passive::ModifyDamage(AEGChessUnit& Source, AEGChessUnit& Target, FEGDamageEvaluation& Hit)
{
	if (Hit.Request.Cause != EGTags::DamageTypePeriodic || !Hit.Receipt.bSkill)
	{
		return;
	}
	const int32 Stacks = FEGCombatEffects::Matching(Source, Target, EGTags::StateFlowerSeed).Num();
	if (Stacks)
	{
		Hit.Amplify(NAME_None, Param(TEXT("SeedBonusPerStack")) * Stacks);
	}
}

void UGA_Elysia_Passive::AfterDamage(AEGChessUnit& Source, AEGChessUnit& Target, const FEGCombatResolution& Receipt)
{
	if (!Receipt.Hit() || !InRound() || !Target.IsFighting())
	{
		return;
	}
	if (Receipt.Cause == EGTags::DamageTypePeriodic && Receipt.bSkill)
	{
		FEGCombatEffects::Revoke(Source, Target, EGTags::StateFlowerSeed);
		return;
	}
	if (!Receipt.bBasic)
	{
		return;
	}
	const int32 Limit = FMath::RoundToInt(Param(TEXT("SeedStackLimit")));
	const int32 Existing = FEGCombatEffects::Matching(Source, Target, EGTags::StateFlowerSeed).Num();
	if (Existing < Limit)
	{
		Track(Target, FEGCombatEffects::State(Source, Target, EGTags::StateFlowerSeed,
											  UGameplayEffect::INFINITE_DURATION, true));
		FEGCombatEffects::Cue(Source, Target, CueFor(TEXT("Seed")), float(Existing + 1));
	}
	if (Source.Tier() < 1 || !Source.GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateArrowRain))
	{
		return;
	}
	const auto ActiveFields = Battle()->Objects();
	for (AEGCombatObject* Object : ActiveFields)
	{
		const auto* Field = Cast<AEGDamageField>(Object);
		if (!IsValid(Field) || Field->Source() != &Source || Field->WarningCue() != CueFor(TEXT("Rain")) ||
			FVector::Dist2D(Target.GroundPosition(), Field->GetActorLocation()) > Field->Radius())
		{
			continue;
		}
		AEGChessUnit* Next = nullptr;
		double Distance = DBL_MAX;
		for (auto* Other : Battle()->Within(Target.Team(), Field->GetActorLocation(), Field->Radius()))
		{
			const double D = FVector::DistSquared2D(Other->GroundPosition(), Target.GroundPosition());
			if (Other != &Target && D < Distance)
			{
				Distance = D;
				Next = Other;
			}
		}
		if (Next)
		{
			FEGDamageRequest Request(EGTags::DamageTypeUltimate, TierParam(TEXT("RicochetTierMultipliers")));
			auto* Shot =
				Battle()->SpawnObject<AEGCombatProjectile>(Source, Target.GroundPosition() + FVector(0, 0, 160));
			if (Shot)
			{
				Shot->Launch(*Next, Param(TEXT("ArrowFlightSeconds")), Request, 0.f, CueFor(TEXT("Bounce")));
			}
		}
		break;
	}
}

bool UGA_Elysia_ArrowRain::CanStart(const AEGChessUnit& Actor) const
{
	return !Actor.GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateArrowRain);
}

void UGA_Elysia_ArrowRain::Release(AEGChessUnit& Actor, AEGChessUnit* Victim)
{
	auto* Grid = Actor.GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->Board();
	auto* Field = Battle()->SpawnObject<AEGDamageField>(Actor, AimPoint());
	if (!Field || !Grid)
	{
		return;
	}
	const int32 Count = FMath::Max(1, FMath::RoundToInt(Param(TEXT("ArrowRainPulses"))));
	const float Interval = FMath::Max(.01f, Param(TEXT("ArrowRainSeconds")) / Count);
	const float Radius = Grid->CellWidth * Param(TEXT("ArrowRainRadiusCells"));
	const float Power = TierParam(TEXT("SkillMultipliers")) * Param(TEXT("ArrowRainTotalMultiplier")) / Count;
	float Duration = Count * Interval;
	auto* ASC = Actor.GetAbilitySystemComponent();
	const auto Extension =
		FGameplayEffectQuery::MakeQuery_MatchAnyOwningTags(FGameplayTagContainer(EGTags::StateExtraDuration));
	for (const auto Handle : ASC->GetActiveEffects(Extension))
	{
		if (const auto* GE = ASC->GetActiveGameplayEffect(Handle))
		{
			Duration += GE->Spec.GetSetByCallerMagnitude(EGTags::DataAmount, false, 0.f);
		}
	}
	FEGDamageRequest Request(EGTags::DamageTypePeriodic, Power);
	Request.bSkill = true;
	Field->Configure(Interval, Interval, FMath::RoundToInt(Duration / Interval), Radius, Request, CueFor(TEXT("Rain")),
					 CueFor(TEXT("Pulse")));
	FEGCombatEffects::State(Actor, Actor, EGTags::StateArrowRain, Duration);
}
