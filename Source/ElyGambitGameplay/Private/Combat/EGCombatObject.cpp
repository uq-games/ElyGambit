#include "Combat/EGCombatObject.h"

#include "Board/EGChessUnit.h"
#include "Combat/EGBattleSubsystem.h"
#include "Components/SceneComponent.h"
#include "EGGameplayTags.h"
#include "Engine/World.h"
#include "GAS/EGCombatEffects.h"

AEGCombatObject* UEGBattleSubsystem::CreateObject(AEGChessUnit& Source, TSubclassOf<AEGCombatObject> Class,
												  FVector Location)
{
	if (!Class || !Running() || !Source.IsFighting() || Source.Round() != CurrentRound ||
		!Participants.Contains(&Source) || Location.ContainsNaN() || GetWorld()->bIsTearingDown)
	{
		return nullptr;
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.Owner = &Source;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Object = GetWorld()->SpawnActor<AEGCombatObject>(Class, Location, FRotator::ZeroRotator, Params);
	if (!IsValid(Object))
	{
		return nullptr;
	}
	Object->Initialize(TEGWriteKey<UEGBattleSubsystem>(), Source);
	RoundObjects.Add(Object);
	return Object;
}

void UEGBattleSubsystem::ClearObjects()
{
	auto Old = MoveTemp(RoundObjects);
	for (AEGCombatObject* Obj : Old)
	{
		if (IsValid(Obj))
		{
			Obj->Destroy();
		}
	}
}

AEGCombatObject::AEGCombatObject()
{
	bReplicates = false;
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Origin")));
	SetActorEnableCollision(false);
}

void AEGCombatObject::Initialize(TEGWriteKey<UEGBattleSubsystem>, AEGChessUnit& InOwner)
{
	RoundId = InOwner.Round();
	Caster = &InOwner;
}

void AEGCombatObject::ShowZone(FGameplayTag Cue, float Magnitude, FVector Center)
{
	auto* Actor = Source();
	if (!Actor || ActiveZone.IsValid())
	{
		return;
	}
	if (FEGCombatEffects::StartCue(*Actor, Cue, *this, Center, Magnitude, GetRootComponent()))
	{
		ActiveZone = Cue;
	}
}

void AEGCombatObject::EndPlay(const EEndPlayReason::Type Reason)
{
	if (auto* Actor = Caster.Get(); Actor && Actor->Round() == RoundId && ActiveZone.IsValid())
	{
		FEGCombatEffects::EndCue(*Actor, ActiveZone);
	}
	ActiveZone = FGameplayTag();
	Super::EndPlay(Reason);
}

AEGChessUnit* AEGCombatObject::Source() const
{
	auto* Actor = Caster.Get();
	return Actor && Actor->Round() == RoundId && (Actor->IsFighting() || bPersistAfterDeath) ? Actor : nullptr;
}

UEGBattleSubsystem* AEGCombatObject::Battle() const
{
	return GetWorld()->GetSubsystem<UEGBattleSubsystem>();
}

EEGTeam AEGCombatObject::Opponents() const
{
	return Source() && Source()->Team() == EEGTeam::Allies ? EEGTeam::Enemies : EEGTeam::Allies;
}

void AEGCombatObject::StartAtRelease()
{
	// World time has already advanced when actor ticks and montage notifies run.
	// An explicit step between world ticks has its own full delta.
	const UWorld* World = GetWorld();
	if (World->bInTick) ReleaseWorldTime = World->GetTimeSeconds();
}

void AEGCombatObject::Advance(TEGWriteKey<UEGBattleSubsystem>, float DeltaTime)
{
	if (!Source() || !Battle()->Running() || RoundId != Battle()->RoundId())
	{
		Destroy();
		return;
	}
	// A new projectile is already at the socket. The current delta predates
	// its launch, even if a hitch made that delta longer than the flight.
	if (ReleaseWorldTime >= 0.)
	{
		const UWorld* World = GetWorld();
		if (World->bInTick && ReleaseWorldTime == World->GetTimeSeconds()) return;
		ReleaseWorldTime = -1.;
	}
	Elapsed += DeltaTime;
	Step(DeltaTime);
}

void AEGCombatProjectile::SetVolley(AEGChessUnit& Device, int32 Index, float Delay, FGameplayTag Flash,
									 FGameplayTag Impact)
{
	if (bLaunched || Device.Round() != Round())
	{
		return;
	}
	Mount = &Device;
	Ordinal = FMath::Max(0, Index);
	LaunchTime = FMath::Max(0.f, Delay);
	Muzzle = Flash;
	Detonation = Impact;
}

void AEGCombatProjectile::StartTrail()
{
	if (bTrailStarted || Age() < LaunchTime)
	{
		return;
	}
	bTrailStarted = true;
	auto* Actor = Source();
	auto* Victim = Tracking.Get();
	auto* Device = Mount.Get();
	if (!Actor || !Victim || (Muzzle.IsValid() && (!Device || !Device->IsFighting())))
	{
		return;
	}
	if (Device && Muzzle.IsValid())
	{
		FEGCombatEffects::Cue(*Actor, *Device, Muzzle, float(Ordinal));
	}
	FEGCombatEffects::Cue(*Actor, *Victim, Trail, Flight - LaunchTime, Start, GetRootComponent());
}

void AEGCombatProjectile::Launch(AEGChessUnit& TargetUnit, float Seconds, const FEGDamageRequest& Request, float Radius,
								 FGameplayTag Cue, FEGOnArrival Arrived, bool bHoming)
{
	if (bLaunched || !Source() || Round() != TargetUnit.Round())
	{
		return;
	}
	bLaunched = true;
	StartAtRelease();
	bTrack = bHoming;
	Start = GetActorLocation();
	Tracking = &TargetUnit;
	Destination = TargetUnit.GroundPosition() + FVector(0, 0, 150);
	Damage = Request;
	Damage.ExpectedRound = Round();
	Damage.bAllowDeadSource = true;
	bPersistAfterDeath = true;
	Splash = FMath::Max(0.f, Radius);
	Flight = FMath::Max(.01f, Seconds);
	OnArrival = MoveTemp(Arrived);
	Trail = Cue.IsValid() ? Cue : FGameplayTag(EGTags::GameplayCueCombatProjectile);
	SetActorRotation((Destination - Start).Rotation());
	StartTrail();
}

float AEGCombatProjectile::Progress() const
{
	return FMath::Clamp(Age() / Flight, 0.f, 1.f);
}

void AEGCombatProjectile::Step(float DeltaTime)
{
	if (!bLaunched)
	{
		Destroy();
		return;
	}
	auto* Actor = Source();
	auto* Victim = Tracking.Get();
	if (!Victim || !Victim->CanBeTargeted() || Victim->Round() != Round())
	{
		Victim = nullptr;
	}
	if (Victim && bTrack)
	{
		Destination = Victim->GroundPosition() + FVector(0, 0, 150);
	}
	StartTrail();
	const float Alpha = Progress();
	const FVector At = FMath::Lerp(Start, Destination, Alpha) + FVector(0, 0, 4.f * Alpha * (1.f - Alpha) * 90.f);
	SetActorLocationAndRotation(At, (At - GetActorLocation()).Rotation());
	if (Alpha < 1.f)
	{
		return;
	}
	if (Detonation.IsValid())
	{
		FEGCombatEffects::Cue(*Actor, *Actor, Detonation, Splash, Destination - FVector(0, 0, 150));
	}
	if (Splash > 0.f)
	{
		const auto Victims = Battle()->Within(Opponents(), Destination, Splash);
		for (auto* Other : Victims)
		{
			auto Request = Damage;
			Request.bPrimaryHit = (Victim == Other);
			FEGCombatEffects::Damage(*Actor, *Other, Request);
		}
	}
	else if (Victim)
	{
		const FEGCombatResolution Result = FEGCombatEffects::Damage(*Actor, *Victim, Damage);
		if (Result.Hit() && IsValid(this))
		{
			Contacts.Broadcast(*this);
		}
	}
	if (IsValid(Actor) && Actor->IsFighting() && Actor->Round() == Round())
	{
		OnArrival.ExecuteIfBound(*Actor, Victim, Destination - FVector(0, 0, 150));
	}
	OnArrival.Unbind();
	Destroy();
}

void AEGDamageField::Configure(float Delay, float Every, int32 Count, float EffectRadius,
							   const FEGDamageRequest& Request, FGameplayTag Warning, FGameplayTag Pulse, bool bPersist)
{
	Next = FMath::Max(0.f, Delay);
	Period = FMath::Max(.01f, Every);
	Pulses = FMath::Max(0, Count);
	Range = FMath::Max(0.f, EffectRadius);
	Damage = Request;
	Damage.ExpectedRound = Round();
	Damage.bAllowDeadSource = bPersist;
	bPersistAfterDeath = bPersist;
	Telegraph = Warning;
	Impact = Pulse;
	ShowZone(Telegraph, Range, GetActorLocation());
}

void AEGDamageField::Step(float DeltaTime)
{
	while (Pulses > 0 && Age() + UE_KINDA_SMALL_NUMBER >= Next)
	{
		auto* Actor = Source();
		if (!Actor)
		{
			break;
		}
		--Pulses;
		Next += Period;
		if (Impact.IsValid())
		{
			FEGCombatEffects::Cue(*Actor, *Actor, Impact, Range, GetActorLocation());
		}
		ApplyPulse(*Actor);
		if (IsActorBeingDestroyed())
		{
			return;
		}
	}
	if (Pulses <= 0)
	{
		Destroy();
	}
}

void AEGDamageField::ApplyPulse(AEGChessUnit& CasterUnit)
{
	for (auto* Victim : Battle()->Within(Opponents(), GetActorLocation(), Range))
	{
		FEGCombatEffects::Damage(CasterUnit, *Victim, Damage);
	}
}
