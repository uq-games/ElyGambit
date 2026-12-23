#include "Abilities/GA_Pardo.h"

#include "AbilitySystemComponent.h"
#include "Board/EGBoardNavigationSubsystem.h"
#include "Board/EGChessBoard.h"
#include "Board/EGChessUnit.h"
#include "Combat/EGBattleSubsystem.h"
#include "Combat/EGCombatObject.h"
#include "EGGameplayTags.h"
#include "Engine/World.h"
#include "GAS/EGAttributeSet.h"
#include "GAS/EGCombatEffects.h"

namespace
{
	UEGHeroDataAsset* CompanionProfile(const AEGChessUnit& Actor)
	{
		const auto& Profiles = Actor.Spec().Definition->SummonUnits;
		return Profiles.IsEmpty() ? nullptr : Profiles[0].Get();
	}

	AEGChessUnit* CompanionOf(const AEGChessUnit& Actor)
	{
		const auto* Definition = CompanionProfile(Actor);
		if (!Definition)
		{
			return nullptr;
		}
		auto& Battle = *Actor.GetWorld()->GetSubsystem<UEGBattleSubsystem>();
		const auto Matches = Battle.FindSummonsByTag(Actor.Id(), Definition->HeroTag);
		return Matches.IsEmpty() ? nullptr : Matches[0];
	}
} // namespace

bool UGA_Pardo_ThrowCan::CanStart(const AEGChessUnit& Actor) const
{
	return CompanionProfile(Actor) && !Actor.GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateInFlight);
}

void UGA_Pardo_ThrowCan::Release(AEGChessUnit& Actor, AEGChessUnit* Victim)
{
	auto* Companion = CompanionOf(Actor);
	const FVector Origin = (Companion ? Companion : &Actor)->GroundPosition() + FVector(0, 0, 160);
	auto* Flight = Battle()->SpawnObject<AEGCombatProjectile>(Actor, Origin);
	if (!Flight)
	{
		return;
	}
	const float Duration = Param(TEXT("ProjectileDuration"));
	FEGCombatEffects::State(Actor, Actor, EGTags::StateInFlight, Duration + .05f);
	if (Companion)
	{
		FEGCombatEffects::State(Actor, *Companion, EGTags::StateCombatLocked, Duration);
		FEGCombatEffects::State(Actor, *Companion, EGTags::StateUntargetable, Duration);
	}
	// The two blades leave opposite hands even on the companion-assisted throw.
	// The indices select their individual anchors, independent of the flight path.
	const auto Blades = CueFor(TEXT("Blade"));
	FEGCombatEffects::Cue(Actor, Actor, Blades, 0.f);
	FEGCombatEffects::Cue(Actor, Actor, Blades, 1.f);
	// The paw marker belongs to the flying object. The coin burst starts at its true
	// arrival event, even if the hero was eliminated in the meantime.
	Flight->SetVolley(Companion ? *Companion : Actor, 0, 0.f, {}, CueFor(TEXT("Landing")));
	Flight->ShowZone(CueFor(TEXT("Impact")), Param(TEXT("AreaRadius")), AimPoint());
	Flight->Launch(*Victim, Duration, FEGDamageRequest(EGTags::DamageTypeUltimate, TierParam(TEXT("SkillMultipliers"))),
				   Param(TEXT("AreaRadius")), CueFor(Companion ? TEXT("Leap") : TEXT("Throw")),
				   FEGOnArrival::CreateUObject(this, &UGA_Pardo_ThrowCan::Land), false);
}

void UGA_Pardo_ThrowCan::Land(AEGChessUnit& Actor, AEGChessUnit* Victim, FVector Point)
{
	FEGCombatEffects::Revoke(Actor, Actor, EGTags::StateInFlight);
	auto* Nav = Actor.GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>();
	if (auto* Companion = CompanionOf(Actor))
	{
		FEGCombatEffects::Revoke(Actor, *Companion, EGTags::StateUntargetable);
		FEGCombatEffects::Revoke(Actor, *Companion, EGTags::StateCombatLocked);
		Nav->Relocate(*Companion, Point);
		return;
	}
	auto* Profile = CompanionProfile(Actor);
	FIntPoint Landing;
	if (!Profile || !Nav->Board() || !Nav->Board()->WorldToCell(Point, Landing))
	{
		return;
	}
	auto* Session = Actor.GetWorld()->GetSubsystem<UEGBattleSubsystem>();
	Session->SpawnSummon(Actor, *Profile, Landing);
}

void UGA_Pardo_Coins::BeginPassive()
{
	Listen(25, EEGDamageScope::Outgoing, EGTags::DamageTypeBasic);
	Attacks = 0;
	bPaid = false;
	Battle()->OnEntered.AddUObject(this, &UGA_Pardo_Coins::CompanionChanged);
	Battle()->OnEliminated.AddUObject(this, &UGA_Pardo_Coins::CompanionChanged);
}

void UGA_Pardo_Coins::CompanionChanged(AEGChessUnit& Companion)
{
	if (!InRound() || Companion.Spec().OwnerId != Unit()->Id() ||
		Companion.Spec().Definition != CompanionProfile(*Unit()))
	{
		return;
	}
	auto& Actor = *Unit();
	if (Haste.IsValid())
	{
		Actor.GetAbilitySystemComponent()->RemoveActiveGameplayEffect(Haste);
	}
	Haste = {};
	if (!Companion.IsFighting())
	{
		return;
	}
	const float Rate = 1.f + Param(TEXT("LivingCanAttackSpeed"));
	Track(Companion, FEGCombatEffects::Apply(Actor, Companion, UGE_EGHaste::StaticClass(), EGTags::StateCanHaste, Rate,
											 UGameplayEffect::INFINITE_DURATION));
	if (Actor.Tier() >= 2)
	{
		Haste = FEGCombatEffects::Apply(Actor, Actor, UGE_EGHaste::StaticClass(), EGTags::StateCanHaste, Rate,
										UGameplayEffect::INFINITE_DURATION);
		Track(Actor, Haste);
	}
}

void UGA_Pardo_Coins::AfterDamage(AEGChessUnit& Source, AEGChessUnit& Target, const FEGCombatResolution& Receipt)
{
	if (bPaid || !Receipt.bBasic || !Receipt.Hit() || !InRound() || Source.Team() != EEGTeam::Allies)
	{
		return;
	}
	if (++Attacks < FMath::RoundToInt(Param(TEXT("CoinAttackThreshold"))))
	{
		return;
	}
	const int32 Amount = FMath::RoundToInt(Param(TEXT("CoinReward")));
	bPaid = AwardGold(Parameters()->SourceTag.GetTagName(), Amount);
	if (!bPaid)
	{
		return;
	}
	Track(Source, FEGCombatEffects::State(Source, Source, EGTags::StateCoinEarned, UGameplayEffect::INFINITE_DURATION));
	FEGCombatEffects::Cue(Source, Source, CueFor(TEXT("Coin")), float(Amount));
}
