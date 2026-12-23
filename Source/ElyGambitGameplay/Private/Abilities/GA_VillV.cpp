#include "Abilities/GA_VillV.h"

#include "AbilitySystemComponent.h"
#include "Animation/AnimMontage.h"
#include "Board/EGBoardNavigationSubsystem.h"
#include "Combat/EGBattleSubsystem.h"
#include "Combat/EGCombatObject.h"
#include "Combat/EGUnitAIComponent.h"
#include "EGGameplayTags.h"
#include "Engine/World.h"
#include "GAS/EGAttributeSet.h"
#include "GAS/EGCombatEffects.h"

bool UEGVillVDeploymentExt::Plan(FIntPoint Anchor, int32 Facing, TConstArrayView<FIntPoint> Offsets,
								 TConstArrayView<FIntPoint> FreeCells, TArray<FEGSubUnitPlacement>& Out) const
{
	if (Offsets.Num() != 2 || FMath::Abs(Facing) != 1 || FreeCells.Num() < 2)
	{
		return false;
	}
	// Minimise the combined offset error. Greedy placement can steal the second device's only good cell.
	int64 Best = MAX_int64;
	FIntPoint Left = Anchor, Right = Anchor;
	for (auto First : FreeCells)
	{
		for (auto Second : FreeCells)
		{
			if (First == Anchor || Second == Anchor || First == Second)
			{
				continue;
			}
			const int64 Score = int64((First - Anchor - Offsets[0] * Facing).SizeSquared()) +
								(Second - Anchor - Offsets[1] * Facing).SizeSquared();
			if (Score < Best)
			{
				Best = Score;
				Left = First;
				Right = Second;
			}
		}
	}
	if (Best == MAX_int64)
	{
		return false;
	}
	Out.SetNum(2);
	Out[0].Slot = 0;
	Out[0].Cell = Left;
	Out[1].Slot = 1;
	Out[1].Cell = Right;
	return true;
}

bool AEGVillVEmplacement::Occupied() const
{
	return IsFighting() && GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateMounted);
}

bool AEGVillVEmplacement::Aim(AEGChessUnit& Victim, float Speed, float Tolerance, float DeltaTime)
{
	const auto Desired = (Victim.GroundPosition() - GroundPosition()).Rotation().Yaw;
	const auto Yaw = FMath::FixedTurn(GetActorRotation().Yaw, Desired, double(Speed * DeltaTime));
	SetActorRotation(FRotator(0, Yaw, 0));
	return FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw, Desired)) <= Tolerance;
}

void AEGVillVEmplacement::Fire(AEGChessUnit& Pilot, AEGChessUnit& Victim, const UEGAbilitySet& Tuning, float Boost,
							   bool bAutomatic)
{
	if (Pilot.Id() != Spec().OwnerId || !IsFighting() || !Victim.CanBeTargeted() || Occupied() == bAutomatic ||
		!FEGCombatEffects::SharesRound(Pilot, Victim))
	{
		return;
	}
	auto* Service = GetWorld()->GetSubsystem<UEGBattleSubsystem>();
	Face(Victim.GroundPosition());
	FGameplayEventData Recoil;
	Recoil.Instigator = this;
	Recoil.Target = &Victim;
	Recoil.EventTag = EGTags::EventDeviceFire;
	GetAbilitySystemComponent()->HandleGameplayEvent(Recoil.EventTag, &Recoil);
	const bool bCannon = IsCannon();
	const int32 Count = bCannon ? 1 : FMath::Clamp(FMath::RoundToInt(Tuning.Value(TEXT("BurstCount"), 3.f)), 1, 8);
	const float Damage = bCannon ? Tuning.Value(TEXT("CannonMultiplier")) : 1.f / Count;
	const float Radius = bCannon ? Tuning.Value(TEXT("CannonRadius")) : 0.f;
	const float Travel = Tuning.Value(bCannon ? TEXT("CannonShot.Duration") : TEXT("GatlingShot.Duration"), .08f);
	const auto Shot = Tuning.Cues.FindRef(bCannon ? TEXT("Cannon") : TEXT("Burst"));
	for (int32 I = 0; I < Count; ++I)
	{
		const bool bPrimary = I == 0 && !bAutomatic;
		FEGDamageRequest Request(bPrimary ? EGTags::DamageTypeBasic : EGTags::DamageTypePeriodic, Damage * Boost);
		Request.DefenseScale = bCannon ? 1.f : 1.f / Count;
		Request.bSkill = Boost > 1.f;
		Request.bPrimaryHit = bPrimary;
		Request.bAllowMana = bPrimary;
		auto* RoundShot = Service->SpawnObject<AEGCombatProjectile>(Pilot, GroundPosition() + FVector(0, 0, 210));
		if (RoundShot)
		{
			const float Delay = I * Tuning.Value(TEXT("BurstInterval"), .09f);
			RoundShot->SetVolley(*this, I, Delay, Tuning.Cues.FindRef(bCannon ? TEXT("MainMuzzle") : TEXT("Basic")),
								 bCannon ? Tuning.Cues.FindRef(TEXT("Detonation")) : FGameplayTag());
			RoundShot->Launch(Victim, Travel + Delay, Request, Radius, Shot);
		}
	}
}

void UGA_VillV_Mechanism::BeginPassive()
{
	auto* Part = Cast<AEGVillVEmplacement>(Unit());
	auto* Owner = Part ? Battle()->FindUnit(Part->Spec().OwnerId) : nullptr;
	if (!Owner || !Owner->IsFighting())
	{
		return;
	}
	Part->Brain()->Stop();
	const float Hp = Owner->Attributes().GetMaxHealth() * Param(TEXT("HullFraction"), .5f);
	// Machine armour is additive, before independent percentage bonuses on the device.
	const float Difference = Hp - Part->GetAbilitySystemComponent()->GetNumericAttributeBase(UEGAttributeSet::GetMaxHealthAttribute());
	Track(*Part, FEGCombatEffects::Apply(*Part, *Part, UGE_EGHealthBonus::StaticClass(), EGTags::StateMachineArmor,
										 Difference, UGameplayEffect::INFINITE_DURATION));
	if (Difference > 0.f)
	{
		FEGCombatEffects::Replenish(*Part);
	}
	Track(*Part, FEGCombatEffects::State(*Part, *Part, EGTags::StateControlImmune, UGameplayEffect::INFINITE_DURATION));
}

UGA_VillV_Pilot* UGA_VillV_Pilot::Get(const AEGChessUnit& Pilot)
{
	const auto* Spec = Pilot.GetAbilitySystemComponent()->FindAbilitySpecFromClass(StaticClass());
	return Spec ? Cast<UGA_VillV_Pilot>(Spec->GetPrimaryInstance()) : nullptr;
}

AEGVillVEmplacement* UGA_VillV_Pilot::Mount() const
{
	auto* Part = Selected.Get();
	return Part && Part->Round() == Round() && Part->Occupied() ? Part : nullptr;
}

int32 UGA_VillV_Pilot::Seat() const
{
	return Mount() ? Mount()->Spec().Part : INDEX_NONE;
}

AEGVillVEmplacement* UGA_VillV_Pilot::Spare() const
{
	for (auto* Child : Battle()->FindSummonsByTag(Unit()->Id()))
	{
		if (auto* Part = Cast<AEGVillVEmplacement>(Child); Part && Part != Selected.Get())
		{
			return Part;
		}
	}
	return nullptr;
}

void UGA_VillV_Pilot::BeginPassive()
{
	auto* First = Spare();
	if (!First)
	{
		return;
	}
	auto& Actor = *Unit();
	for (const FGameplayTag Tag : TArray<FGameplayTag>{EGTags::StateRider, EGTags::StateUntargetable,
													   EGTags::StateInvulnerable, EGTags::StateControlImmune})
	{
		Track(Actor, FEGCombatEffects::State(Actor, Actor, Tag, UGameplayEffect::INFINITE_DURATION));
	}
	Battle()->OnSimulationStep.AddUObject(this, &UGA_VillV_Pilot::TickPilot);
	Battle()->OnEliminated.AddUObject(this, &UGA_VillV_Pilot::LostDevice);
	Travel(*First, true);
}

void UGA_VillV_Pilot::EndPassive()
{
	Selected.Reset();
	Automatic.Reset();
	AutoRemaining = TravelTime = 0.f;
}

void UGA_VillV_Pilot::Travel(AEGVillVEmplacement& Next, bool bWalk)
{
	auto& Actor = *Unit();
	Automatic.Reset();
	if (auto* Previous = Mount())
	{
		FEGCombatEffects::Revoke(Actor, *Previous, EGTags::StateMounted);
	}
	FEGCombatEffects::Revoke(Actor, Actor, EGTags::StateFirstSeat);
	FEGCombatEffects::Revoke(Actor, Actor, EGTags::StateSecondSeat);
	Selected = &Next;
	From = Actor.GroundPosition();
	Elapsed = 0.f;
	TravelTime = bWalk ? FVector::Dist2D(From, Next.GroundPosition()) / FMath::Max(1.f, Param(TEXT("TravelSpeed")))
					   : Param(TEXT("LeapSeconds"), .48f);
	Track(Actor, FEGCombatEffects::State(Actor, Actor, EGTags::StateMountTransit, UGameplayEffect::INFINITE_DURATION));
	GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->Ride(Actor, Next, From, 0.f);
	// The deployment ring belongs to the device. During transfer both skeletons have a pelvis bone,
	// but only the pilot moves. Keep the plume on her until she reaches the other seat.
	if (bWalk)
	{
		FEGCombatEffects::Cue(Actor, Next, CueFor(TEXT("Board")), TravelTime, Next.GroundPosition());
	}
	else
	{
		FEGCombatEffects::Cue(Actor, Actor, CueFor(TEXT("Leap")), TravelTime, From);
	}
	if (TravelTime <= 0.f)
	{
		Arrive();
	}
}

void UGA_VillV_Pilot::Arrive()
{
	auto& Actor = *Unit();
	auto& Device = *Selected.Get();
	TravelTime = 0.f;
	Track(Device, FEGCombatEffects::State(Actor, Device, EGTags::StateMounted, UGameplayEffect::INFINITE_DURATION));
	FEGCombatEffects::Revoke(Actor, Actor, EGTags::StateMountTransit);
	const FGameplayTag SeatTag = Device.IsCannon() ? EGTags::StateSecondSeat : EGTags::StateFirstSeat;
	Track(Actor, FEGCombatEffects::State(Actor, Actor, SeatTag, UGameplayEffect::INFINITE_DURATION));
	FEGCombatEffects::Cue(Actor, Device, CueFor(TEXT("Mounted")), float(Device.Spec().Part));
}

void UGA_VillV_Pilot::TickPilot(float DeltaTime)
{
	if (!InRound())
	{
		return;
	}
	auto* Device = Selected.Get();
	if (Device && Device->IsFighting() && TravelTime > 0.f)
	{
		Elapsed += DeltaTime;
		GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->Ride(*Unit(), *Device, From, Elapsed / TravelTime);
		if (Elapsed >= TravelTime)
		{
			Arrive();
		}
	}
	auto* Secondary = Automatic.Get();
	if (!Secondary || !Secondary->IsFighting() || Secondary == Device || AutoRemaining <= 0.f)
	{
		return;
	}
	AutoRemaining -= DeltaTime;
	AutoWait -= DeltaTime;
	auto* Target = Battle()->Nearest(*Secondary, OpposingTeam());
	if (Target && Secondary->Aim(*Target, Param(TEXT("AimDegreesPerSecond")), Param(TEXT("AimTolerance")), DeltaTime) &&
		AutoWait <= 0.f && Unit()->Attributes().GetAttackSpeed() > 0.f)
	{
		Secondary->Fire(*Unit(), *Target, *Parameters(), 1.f, true);
		AutoWait = 1.f / Unit()->Attributes().GetAttackSpeed();
	}
}

void UGA_VillV_Pilot::LostDevice(AEGChessUnit& Part)
{
	if (!InRound() || Part.Spec().OwnerId != Unit()->Id() || Selected.Get() != &Part)
	{
		return;
	}
	auto& Actor = *Unit();
	FGameplayTagContainer Interrupt(EGTags::BasicAttack);
	Interrupt.AddTag(EGTags::Ultimate);
	Actor.GetAbilitySystemComponent()->CancelAbilities(&Interrupt);
	if (auto* Backup = Spare())
	{
		Travel(*Backup, false);
		return;
	}
	// A pilot with no surviving hull leaves via the ordinary fatal damage path.
	FEGCombatEffects::Revoke(Actor, Actor, EGTags::StateInvulnerable);
	FEGDamageRequest Loss(EGTags::DamageExecution, 0.f, Actor.Attributes().GetMaxHealth());
	Loss.bAllowFriendly = true;
	FEGCombatEffects::Damage(Actor, Actor, Loss);
}

bool UGA_VillV_Pilot::Switch()
{
	if (!InRound() || !Mount())
	{
		return false;
	}
	Track(*Unit(),
		  FEGCombatEffects::State(*Unit(), *Unit(), EGTags::StateMountPower, UGameplayEffect::INFINITE_DURATION));
	if (auto* Next = Spare())
	{
		Travel(*Next, false);
	}
	return true;
}

void UGA_VillV_Pilot::CoverFire()
{
	if (!InRound() || Unit()->Tier() < 2)
	{
		return;
	}
	Automatic = Spare();
	AutoRemaining = Param(TEXT("AutoFireSeconds"));
	AutoWait = 0.f;
}

bool UGA_VillV_MountSwitch::CanStart(const AEGChessUnit& Actor) const
{
	const auto* Pilot = UGA_VillV_Pilot::Get(Actor);
	return Pilot && Pilot->Mount() &&
		   !Actor.GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateMountPower);
}

UAnimMontage* UGA_VillV_MountSwitch::SelectClip(const FEGUnitPresentationProfile& Profile) const
{
	const int32 Slot = UGA_VillV_Pilot::Get(*Unit())->Seat();
	return Profile.UltimateSequence.IsValidIndex(Slot) ? Profile.UltimateSequence[Slot].Montage.Get() : nullptr;
}

void UGA_VillV_MountSwitch::Release(AEGChessUnit& Actor, AEGChessUnit* Victim)
{
	if (auto* Pilot = UGA_VillV_Pilot::Get(Actor))
	{
		Pilot->Switch();
	}
}

bool UGA_VillV_Artillery::CanStart(const AEGChessUnit& Actor) const
{
	const auto* Pilot = UGA_VillV_Pilot::Get(Actor);
	return Super::CanStart(Actor) && Pilot && Pilot->Mount();
}

UAnimMontage* UGA_VillV_Artillery::SelectClip(const FEGUnitPresentationProfile& Profile) const
{
	const int32 Slot = UGA_VillV_Pilot::Get(*Unit())->Seat();
	return Profile.AttackSequence.IsValidIndex(Slot) ? Profile.AttackSequence[Slot].Montage.Get() : nullptr;
}

void UGA_VillV_Artillery::Release(AEGChessUnit& Actor, AEGChessUnit* Victim)
{
	auto* Pilot = UGA_VillV_Pilot::Get(Actor);
	if (!Pilot || !Pilot->Mount() || !Victim)
	{
		return;
	}
	const bool bBoost = FEGCombatEffects::Revoke(Actor, Actor, EGTags::StateMountPower) > 0;
	Pilot->Mount()->Fire(Actor, *Victim, *Parameters(), bBoost ? TierParam(TEXT("SkillMultipliers")) : 1.f, false);
	if (bBoost)
	{
		Pilot->CoverFire();
	}
}
