#include "Abilities/GA_Human.h"

#include "AbilitySystemComponent.h"
#include "Animation/AnimMontage.h"
#include "Board/EGBoardNavigationSubsystem.h"
#include "Board/EGChessBoard.h"
#include "Board/EGChessUnit.h"
#include "Combat/EGBattleSubsystem.h"
#include "EGGameplayTags.h"
#include "Engine/World.h"
#include "GAS/EGAttributeSet.h"
#include "GAS/EGCombatEffects.h"

namespace
{
	float CellSize(const AEGChessUnit& Actor)
	{
		const auto* Board = Actor.GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->Board();
		if (!Board)
		{
			return 0.f;
		}
		const auto Scale = Board->GetActorScale3D().GetAbs();
		return FMath::Min(Board->CellWidth * Scale.X, Board->CellDepth * Scale.Y);
	}

	bool InLane(FVector Origin, FVector Direction, FVector Location, float Width, double Length)
	{
		const auto Offset = Location - Origin;
		const double Distance = FVector::DotProduct(Direction, Offset);
		return Distance >= 0. && Distance <= Length &&
			   FMath::Abs(Offset.X * Direction.Y - Offset.Y * Direction.X) < Width;
	}
} // namespace

void AEGCrystalArrow::Shoot(FVector To, const UEGAbilitySet& Tuning)
{
	Direction = (To - GetActorLocation()).GetSafeNormal2D();
	if (Direction.IsNearlyZero())
	{
		Direction = Source()->GetActorForwardVector().GetSafeNormal2D();
	}
	SetActorRotation(Direction.Rotation());
	Speed = Tuning.Value(TEXT("ArrowSpeed"));
	Width = FMath::Max(Tuning.Value(TEXT("ArrowRadius")),
					   CellSize(*Source()) * .5f * Tuning.Value(TEXT("ArrowLaneWidthCells")));
	Lifetime = Tuning.Value(TEXT("ArrowLifetime"));
	Scale = Tuning.Value(TEXT("PiercingArrow"));
	bPersistAfterDeath = true;
	FEGCombatEffects::Cue(*Source(), *Source(), Tuning.Cues.FindRef(TEXT("Arrow")), Lifetime, GetActorLocation(),
						  GetRootComponent());
}

void AEGCrystalArrow::Step(float DeltaTime)
{
	const FVector Previous = GetActorLocation();
	const float Distance = Speed * FMath::Min(DeltaTime, FMath::Max(0.f, Lifetime - Age() + DeltaTime));
	SetActorLocation(Previous + Distance * Direction);
	for (auto* Other : Battle()->Team(Opponents()))
	{
		if (!Other->CanBeTargeted() || Hit.Contains(Other->Id()) ||
			!InLane(Previous, Direction, Other->GroundPosition(), Width, Distance))
		{
			continue;
		}
		FEGDamageRequest Request(EGTags::DamageTypeBasic, Scale);
		Request.bPrimaryHit = Hit.IsEmpty();
		Request.bAllowDeadSource = true;
		Request.ExpectedRound = Round();
		Hit.Add(Other->Id());
		FEGCombatEffects::Damage(*Source(), *Other, Request);
	}
	if (Age() >= Lifetime)
	{
		Destroy();
	}
}

void AEGOriginStrike::Begin(AEGChessUnit& Main, const UEGAbilitySet& Tuning, float Rate)
{
	auto& Actor = *Source();
	const bool bAdvanced = Actor.Tier() >= 2;
	const float MainScale = Tuning.Value(bAdvanced ? TEXT("AdvancedScepterMain") : TEXT("ScepterMain"));
	const float Splash = Tuning.Value(bAdvanced ? TEXT("AdvancedScepterSplash") : TEXT("ScepterSplash"));
	const float Radius = Tuning.Value(TEXT("ScepterSplashRadiusCells")) * CellSize(Actor);
	Period = FMath::Max(.01f, Tuning.Value(TEXT("ScepterContact"), .12f) / FMath::Max(.01f, Rate));
	for (auto* Target : Battle()->Within(Opponents(), Main.GroundPosition(), Radius))
	{
		Contacts.Add(FContact{Target, Target == &Main ? MainScale : Splash, Target == &Main});
	}
	FEGCombatEffects::Cue(Actor, Main, Tuning.Cues.FindRef(TEXT("Scepter")), Radius, Main.GroundPosition());
	Impact(.6f);
}

void AEGOriginStrike::Impact(float Fraction)
{
	for (const auto& Contact : Contacts)
	{
		auto* Actor = Source();
		auto* Target = Contact.Target.Get();
		if (!Actor || !Target || !Target->CanBeTargeted())
		{
			continue;
		}
		FEGDamageRequest Request(EGTags::DamageTypeBasic, Contact.Scale * Fraction);
		Request.ExpectedRound = Round();
		Request.bSkill = true;
		Request.bPrimaryHit = Count == 0 && Contact.bPrimary;
		FEGCombatEffects::Damage(*Actor, *Target, Request);
	}
	++Count;
}

void AEGOriginStrike::Step(float DeltaTime)
{
	auto* ASC = Source()->GetAbilitySystemComponent();
	if (!ASC->HasMatchingGameplayTag(EGTags::StateFormHerrscherOrigin) ||
		ASC->HasMatchingGameplayTag(EGTags::StateFinisherReady))
	{
		Destroy();
		return;
	}
	while (Count < 3 && Age() >= Period * Count)
	{
		Impact(.2f);
	}
	if (Count >= 3)
	{
		Destroy();
	}
}

void AEGStarSeaField::Arm(float Seconds)
{
	// The visible intro is not playable Origin time. Keep the same cue and
	// anchor, but start its combat deadline only after a committed transform.
	Duration = Age() + FMath::Max(.01f, Seconds);
}

void AEGStarSeaField::Step(float DeltaTime)
{
	if (Duration <= 0.f || Remaining() > 0.f)
	{
		return;
	}
	auto& Actor = *Source();
	auto* ASC = Actor.GetAbilitySystemComponent();
	if (!bRequested)
	{
		bRequested = true;
		FEGCombatEffects::State(Actor, Actor, EGTags::StateFinisherReady, UGameplayEffect::INFINITE_DURATION);
		const FGameplayTagContainer Attacks(EGTags::BasicAttack);
		ASC->CancelAbilities(&Attacks);
	}
	if (ASC->TryActivateAbilitiesByTag(FGameplayTagContainer(EGTags::AbilityFinisher), false))
	{
		Destroy();
	}
}

UGA_Human_CrystalMirror* UGA_Human_CrystalMirror::Get(const AEGChessUnit& Actor)
{
	const auto* Spec = Actor.GetAbilitySystemComponent()->FindAbilitySpecFromClass(StaticClass());
	return Spec ? Cast<UGA_Human_CrystalMirror>(Spec->GetPrimaryInstance()) : nullptr;
}

void UGA_Human_CrystalMirror::BeginPassive()
{
	auto& Actor = *Unit();
	Counter = 0;
	FEGCombatEffects::Mana(Actor, Actor, Param(TEXT("InitialMana")) - Actor.Attributes().GetMana());
	Refill();
}

void UGA_Human_CrystalMirror::Refill()
{
	auto& Actor = *Unit();
	Track(Actor, FEGCombatEffects::Shield(Actor, Actor,
										  Actor.Attributes().GetMaxHealth() * Actor.Attributes().GetSkillMultiplier() *
											  Param(TEXT("ShieldHealthRatio")),
										  UGameplayEffect::INFINITE_DURATION, EGTags::StateCrystalMirror));
}

bool UGA_Human_CrystalMirror::InOrigin() const
{
	return InRound() && Unit()->GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateFormHerrscherOrigin);
}

int32 UGA_Human_CrystalMirror::Interval() const
{
	return FMath::Max(1,
					  FMath::RoundToInt(Param(InOrigin() ? TEXT("OriginAttackInterval") : TEXT("BowAttackInterval"))));
}

int32 UGA_Human_CrystalMirror::Index() const
{
	return (InOrigin() ? 3 : 0) + (Counter == Interval() - 1 ? 2 : Counter % 2);
}

void UGA_Human_CrystalMirror::Advance()
{
	Counter = (Counter + 1) % Interval();
}

void UGA_Human_CrystalMirror::RevealStarSea()
{
	if (!InRound() || StarSea.IsValid())
	{
		return;
	}
	auto& Actor = *Unit();
	const auto* Board = GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->Board();
	const FVector Center = Board ? Board->GetActorLocation() : Actor.GroundPosition();
	StarSea = Battle()->SpawnObject<AEGStarSeaField>(Actor, Center);
	if (StarSea.IsValid())
	{
		StarSea->ShowZone(CueFor(TEXT("StarSea")), Param(TEXT("OriginSeconds")), Center);
	}
}

void UGA_Human_CrystalMirror::BeginOrigin()
{
	if (!InRound())
	{
		return;
	}
	RevealStarSea();
	if (!StarSea.IsValid())
	{
		ReturnToBow();
		return;
	}
	Counter = 0;
	auto& Actor = *Unit();
	Track(Actor,
		  FEGCombatEffects::State(Actor, Actor, EGTags::StateFormHerrscherOrigin, UGameplayEffect::INFINITE_DURATION));
	StarSea->Arm(Param(TEXT("OriginSeconds")));
	FEGCombatEffects::Cue(Actor, Actor, CueFor(TEXT("Origin")), Param(TEXT("OriginSeconds")));
}

void UGA_Human_CrystalMirror::ReturnToBow()
{
	if (!InRound())
	{
		return;
	}
	Counter = 0;
	auto& Actor = *Unit();
	for (const FGameplayTag Tag : TArray<FGameplayTag>{EGTags::StateFinisherReady, EGTags::StateFormHerrscherOrigin,
													   EGTags::StateControlImmune, EGTags::StateBlockManaGain})
	{
		FEGCombatEffects::Revoke(Actor, Actor, Tag);
	}
	if (StarSea.IsValid())
	{
		StarSea->Destroy();
	}
	StarSea.Reset();
}

void UGA_Human_CrystalMirror::EndPassive()
{
	ReturnToBow();
	if (StarSea.IsValid())
	{
		StarSea->Destroy();
	}
	StarSea.Reset();
}

bool UGA_Human_BowCharge::CanStart(const AEGChessUnit& Actor) const
{
	return Super::CanStart(Actor) && UGA_Human_CrystalMirror::Get(Actor) &&
		   !Actor.GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateFinisherReady);
}

UAnimMontage* UGA_Human_BowCharge::SelectClip(const FEGUnitPresentationProfile& Profile) const
{
	const int32 Index = UGA_Human_CrystalMirror::Get(*Unit())->Index();
	return Profile.AttackSequence.IsValidIndex(Index) ? Profile.AttackSequence[Index].Montage.Get() : nullptr;
}

float UGA_Human_BowCharge::RateFor(const UAnimMontage* Montage) const
{
	if (!Montage)
	{
		return Super::RateFor(Montage);
	}
	const auto* Phase = UGA_Human_CrystalMirror::Get(*Unit());
	if (Phase->InOrigin())
	{
		return AdjustRate(Montage, Param(TEXT("OriginActionPlaybackRate"), 1.f));
	}
	const bool bHasDraw = Montage->GetSectionIndex(TEXT("Draw")) != INDEX_NONE;
	return AdjustRate(Montage, bHasDraw ? Param(TEXT("DrawRate"), 1.f) : 1.f);
}

FName UGA_Human_BowCharge::StartSection() const
{
	return Slot < 3 && Clip && Clip->GetSectionIndex(TEXT("Draw")) != INDEX_NONE ? FName(TEXT("Draw")) : NAME_None;
}

void UGA_Human_BowCharge::OnAdditionalEvent(const FGameplayEventData& Event)
{
	if (Event.EventTag == EGTags::EventCharge && Slot < 3 && Clip)
	{
		RetuneActiveClip(AdjustRate(Clip, Param(TEXT("AimRate"), 1.f)));
	}
}

void UGA_Human_BowCharge::BeginCast()
{
	Slot = UGA_Human_CrystalMirror::Get(*Unit())->Index();
}

void UGA_Human_BowCharge::Release(AEGChessUnit& Actor, AEGChessUnit* Victim)
{
	if (!Victim)
	{
		return;
	}
	auto* Phase = UGA_Human_CrystalMirror::Get(Actor);
	if (!Phase || (Slot >= 3) != Phase->InOrigin())
	{
		return;
	}
	Phase->Advance();
	if (Slot < 3)
	{
		if (Clip)
		{
			RetuneActiveClip(Super::RateFor(Clip));
		}
		const FVector Origin = Actor.GroundPosition() + FVector(0, 0, 165);
		if (Slot == 2)
		{
			auto* Arrow = Battle()->SpawnObject<AEGCrystalArrow>(Actor, Origin);
			if (!Arrow)
			{
				return;
			}
			Arrow->Shoot(Victim->GroundPosition(), *Parameters());
		}
		else
		{
			auto* Arrow = Battle()->SpawnObject<AEGCombatProjectile>(Actor, Origin);
			if (!Arrow)
			{
				return;
			}
			const float Distance = FVector::Dist2D(Origin, Victim->GroundPosition());
			const float Flight = Distance / FMath::Max(1.f, Param(TEXT("ArrowSpeed")));
			Arrow->Launch(*Victim, Flight, FEGDamageRequest(EGTags::DamageTypeBasic, Param(TEXT("BowAttack"))), 0.f,
						  CueFor(TEXT("Bow")));
		}
		FEGCombatEffects::Mana(Actor, Actor, Param(TEXT("ManaPerFinishedBowAttack")));
		return;
	}
	if (Slot == 5)
	{
		const auto Start = Actor.GroundPosition();
		const auto Forward = (Victim->GroundPosition() - Start).GetSafeNormal2D();
		const float Width = CellSize(Actor) * Param(TEXT("OriginWaveWidthCells")) * .5f;
		FEGCombatEffects::Cue(Actor, *Victim, CueFor(TEXT("Wave")), Width);
		for (auto* Target : Battle()->Team(OpposingTeam()))
		{
			if (!Target->CanBeTargeted() || !InLane(Start, Forward, Target->GroundPosition(), Width, DBL_MAX))
			{
				continue;
			}
			FEGDamageRequest Wave(EGTags::DamageTypeBasic, Param(TEXT("OriginWave")));
			Wave.bSkill = true;
			Wave.bPrimaryHit = Target == Victim;
			FEGCombatEffects::Damage(Actor, *Target, Wave);
		}
		return;
	}
	auto* Strike = Battle()->SpawnObject<AEGOriginStrike>(Actor, Victim->GroundPosition());
	if (Strike)
	{
		Strike->Begin(*Victim, *Parameters(), PlaybackRate() * (Clip ? Clip->RateScale : 1.f));
	}
}

bool UGA_Human_OriginTransform::CanStart(const AEGChessUnit& Actor) const
{
	auto* Phase = UGA_Human_CrystalMirror::Get(Actor);
	return Phase && !Phase->InOrigin();
}

UAnimMontage* UGA_Human_OriginTransform::SelectClip(const FEGUnitPresentationProfile& Profile) const
{
	return Profile.UltimateSequence.IsEmpty() ? nullptr : Profile.UltimateSequence[0].Montage.Get();
}

void UGA_Human_OriginTransform::BeginCast()
{
	FEGCombatEffects::State(*Unit(), *Unit(), EGTags::StateBlockManaGain, UGameplayEffect::INFINITE_DURATION);
	// While the interlude owns the pause, world time and the surface both
	// stand still. Skipping or missing the movie takes the same reveal path.
	if (auto* Phase = UGA_Human_CrystalMirror::Get(*Unit()))
	{
		Phase->RevealStarSea();
	}
	PresentationToken = Battle()->RequestInterlude(*Unit(), CueFor(TEXT("Ultimate")));
}

void UGA_Human_OriginTransform::Release(AEGChessUnit& Actor, AEGChessUnit* Victim)
{
	if (auto* Phase = UGA_Human_CrystalMirror::Get(Actor))
	{
		Phase->Refill();
	}
	auto* ASC = Actor.GetAbilitySystemComponent();
	ASC->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(EGTags::EffectControl));
	FEGCombatEffects::State(Actor, Actor, EGTags::StateControlImmune, UGameplayEffect::INFINITE_DURATION);
}

void UGA_Human_OriginTransform::FinishCast(bool bCancelled)
{
	if (auto* Service = Battle())
	{
		Service->ReleaseInterlude(PresentationToken);
	}
	PresentationToken.Invalidate();
	if (!InRound())
	{
		return;
	}
	if (auto* Phase = UGA_Human_CrystalMirror::Get(*Unit()))
	{
		if (!bCancelled && HasCommittedImpact())
		{
			Phase->BeginOrigin();
		}
		else
		{
			Phase->ReturnToBow();
		}
	}
}

UGA_Human_Finisher::UGA_Human_Finisher()
{
	SetAssetTags(FGameplayTagContainer(EGTags::AbilityFinisher));
	ActivationRequiredTags.AddTag(EGTags::StateFinisherReady);
	ActivationOwnedTags.AddTag(EGTags::Casting);
}

FGameplayTag UGA_Human_Finisher::Action() const
{
	return EGTags::AbilityFinisher;
}
FGameplayTag UGA_Human_Finisher::ActionCue() const
{
	return CueFor(TEXT("Finisher"));
}

float UGA_Human_Finisher::RateFor(const UAnimMontage* Montage) const
{
	return AdjustRate(Montage, Param(TEXT("OriginActionPlaybackRate"), 1.f));
}

UAnimMontage* UGA_Human_Finisher::SelectClip(const FEGUnitPresentationProfile& Profile) const
{
	return Profile.UltimateSequence.IsValidIndex(1) ? Profile.UltimateSequence[1].Montage.Get() : nullptr;
}

void UGA_Human_Finisher::Release(AEGChessUnit& Actor, AEGChessUnit* Victim)
{
	FEGCombatEffects::Cue(Actor, Actor, CueFor(TEXT("Manta")), 1.f, AimPoint());
	for (auto* Target : Battle()->Team(OpposingTeam()))
	{
		if (!InRound() || !Target->CanBeTargeted())
		{
			continue;
		}
		FEGDamageRequest Hit(EGTags::DamageFinisher,
							 Param(Target == Victim ? TEXT("FinisherMain") : TEXT("FinisherOthers")));
		Hit.bSkill = true;
		FEGCombatEffects::Damage(Actor, *Target, Hit);
	}
}

void UGA_Human_Finisher::FinishCast(bool bCancelled)
{
	if (InRound())
	{
		if (auto* Phase = UGA_Human_CrystalMirror::Get(*Unit()))
		{
			Phase->ReturnToBow();
		}
	}
}
