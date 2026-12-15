#include "Board/EGChessUnit.h"

#include "AbilitySystemComponent.h"
#include "Board/EGBoardNavigationSubsystem.h"
#include "Combat/EGUnitAIComponent.h"
#include "Combat/EGBattleSubsystem.h"
#include "GAS/EGAttributeSet.h"
#include "Components/CapsuleComponent.h"
#include "EGGameplayTags.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"

UClass* AEGChessUnit::ClassFor(const UEGHeroDataAsset& Definition)
{
	if (Definition.AvatarClass.IsNull())
	{
		return StaticClass();
	}
	UClass* Requested = Definition.AvatarClass.Get();
	return Requested && Requested->IsChildOf(StaticClass()) &&
				   !Requested->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated)
			   ? Requested
			   : nullptr;
}

AEGChessUnit::AEGChessUnit()
{
	bReplicates = false;
	AutoPossessAI = EAutoPossessAI::Disabled;
	PrimaryActorTick.bCanEverTick = false;
	Abilities = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystem"));
	Abilities->SetIsReplicated(false);
	Abilities->SetReplicationMode(EGameplayEffectReplicationMode::Minimal);
	Stats = CreateDefaultSubobject<UEGAttributeSet>(TEXT("CombatAttributes"));
	AI = CreateDefaultSubobject<UEGUnitAIComponent>(TEXT("UnitAI"));
	GetCapsuleComponent()->InitCapsuleSize(83.f, 120.f);
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetCapsuleComponent()->SetCanEverAffectNavigation(false);
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetMesh()->SetRelativeLocation(FVector(0, 0, -120.f));
	GetCharacterMovement()->SetAutoActivate(false);
	GetCharacterMovement()->PrimaryComponentTick.bStartWithTickEnabled = false;
}

void AEGChessUnit::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	GetCharacterMovement()->DisableMovement();
	GetCharacterMovement()->SetComponentTickEnabled(false);
	Abilities->AddAttributeSetSubobject(Stats.Get());
	Abilities->InitAbilityActorInfo(this, this);
	const TArray<FGameplayTag> Interrupts{EGTags::ControlStun,	 EGTags::ControlFreeze, EGTags::ControlSilence,
										  EGTags::StateReviving, EGTags::StateDisarmed, EGTags::StateCombatLocked};
	for (const auto Tag : Interrupts)
	{
		ControlEvents.Add(Tag, Abilities->RegisterGameplayTagEvent(Tag).AddUObject(this, &AEGChessUnit::StateChanged));
	}
}

int32 AEGChessUnit::Tier() const
{
	const auto* Row = Identity.Definition ? Identity.Definition->FindStats() : nullptr;
	return Row ? FMath::Clamp((Identity.Level - 1) / FMath::Max(1, Row->SkillTierStep), 0, 2) : 0;
}

void AEGChessUnit::StateChanged(const FGameplayTag Tag, int32 Count)
{
	if (!IsFighting() || Count <= 0)
	{
		return;
	}
	FGameplayTagContainer Cancel;
	if (Tag != EGTags::ControlSilence)
	{
		Cancel.AddTag(EGTags::BasicAttack);
	}
	if (Tag != EGTags::StateDisarmed)
	{
		Cancel.AddTag(EGTags::Ultimate);
	}
	Abilities->CancelAbilities(&Cancel);
}

bool AEGChessUnit::GrantSet(TEGWriteKey<UEGBattleSubsystem>, const UEGAbilitySet& Set, bool bDefer)
{
	if (!IsFighting() || Grants.ContainsByPredicate([&](const auto& Lease) { return Lease.Set.Get() == &Set; }))
	{
		return false;
	}
	FEGAbilitySetHandles Lease;
	if (!Set.GiveToAbilitySystem(*Abilities, Lease, bDefer))
	{
		return false;
	}
	if (!IsFighting())
	{
		Lease.TakeFromAbilitySystem(*Abilities);
		return false;
	}
	Grants.Add(MoveTemp(Lease));
	return true;
}

bool AEGChessUnit::ActivateSets(TEGWriteKey<UEGBattleSubsystem>)
{
	const int32 Count = Grants.Num();
	for (int32 I = 0; I < Count && IsFighting(); ++I)
	{
		if (!Grants.IsValidIndex(I) || !Grants[I].ActivateGrantedAbilities())
		{
			return false;
		}
	}
	return true;
}

void AEGChessUnit::ReleaseSets()
{
	auto Pending = MoveTemp(Grants);
	for (int32 I = Pending.Num() - 1; I >= 0; --I)
	{
		Pending[I].TakeFromAbilitySystem(*Abilities);
	}
	Abilities->CancelAllAbilities();
	Abilities->ClearAllAbilities();
	Abilities->RemoveActiveEffects(FGameplayEffectQuery());
	Abilities->RemoveAllGameplayCues();
	if (auto* Battle = GetWorld()->GetSubsystem<UEGBattleSubsystem>())
	{
		Battle->Interceptors().RemoveOwner(*this);
	}
}

float AEGChessUnit::Radius() const
{
	return GetCapsuleComponent()->GetScaledCapsuleRadius();
}

FVector AEGChessUnit::GroundPosition() const
{
	return GetActorLocation() - FVector::UpVector * GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
}

void AEGChessUnit::Place(FVector Position)
{
	BoardVelocity = FVector::ZeroVector;
	const auto Facing = FRotator(0., Team() == EEGTeam::Allies ? 90. : -90., 0.);
	SetActorLocationAndRotation(Position + FVector::UpVector * GetCapsuleComponent()->GetScaledCapsuleHalfHeight(),
								Facing, false, nullptr, ETeleportType::TeleportPhysics);
}

void AEGChessUnit::Prepare(TEGWriteKey<UEGEconomySubsystem>, const FEGUnitSpec& Unit, FVector Position)
{
	check(Unit.Team == EEGTeam::Allies);
	SetPreparation(Unit, Position);
}

void AEGChessUnit::Prepare(TEGWriteKey<UEGBattleSubsystem>, const FEGUnitSpec& Unit, FVector Position)
{
	check(Unit.Team == EEGTeam::Enemies);
	SetPreparation(Unit, Position);
}

void AEGChessUnit::SetPreparation(const FEGUnitSpec& Unit, FVector Position)
{
	check(Unit.IsValid() && !Unit.RoundId.IsValid());
	if (Mode() != EEGUnitMode::Preparation)
	{
		ClearRound();
	}
	Identity = Unit;
	CurrentMode = EEGUnitMode::Preparation;
	bEliminated = false;
	Place(Position);
	SetActorHiddenInGame(false);
	OnChanged.Broadcast(*this);
}

void AEGChessUnit::StartRound(TEGWriteKey<UEGBattleSubsystem>, const FEGUnitSpec& Unit, FVector Position)
{
	check(Mode() == EEGUnitMode::Preparation && Unit.IsValid() && Unit.RoundId.IsValid());
	Identity = Unit;
	CurrentMode = EEGUnitMode::Combat;
	bEliminated = false;
	Place(Position);
	SetActorHiddenInGame(false);
	Abilities->InitAbilityActorInfo(this, this);
	Stats->StartRound(TEGWriteKey<AEGChessUnit>(), Unit);
	Abilities->AddLooseGameplayTag(EGTags::Combat);
	if (Unit.bAwakened)
	{
		Abilities->AddLooseGameplayTag(EGTags::StateFormEnhanced);
	}
	GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->RegisterAgent(*this);
	AI->Start(*this);
	OnChanged.Broadcast(*this);
}

void AEGChessUnit::ClearRound()
{
	AI->Stop();
	BoardVelocity = FVector::ZeroVector;
	if (auto* Nav = GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>())
	{
		Nav->UnregisterAgent(*this);
	}
	ReleaseSets();
	Abilities->SetLooseGameplayTagCount(EGTags::StateFormEnhanced, 0);
	Abilities->SetLooseGameplayTagCount(EGTags::Combat, 0);
	Abilities->SetLooseGameplayTagCount(EGTags::Dead, 0);
	Identity.RoundId.Invalidate();
}

void AEGChessUnit::FinishRound(TEGWriteKey<UEGBattleSubsystem>)
{
	if (Mode() != EEGUnitMode::Combat)
	{
		return;
	}
	CurrentMode = EEGUnitMode::Settlement;
	ClearRound();
	OnChanged.Broadcast(*this);
}

void AEGChessUnit::Eliminate(TEGWriteKey<UEGBattleSubsystem>)
{
	if (!IsFighting())
	{
		return;
	}
	bEliminated = true;
	AI->Stop();
	Abilities->AddLooseGameplayTag(EGTags::Dead);
	ReleaseSets();
	if (auto* Nav = GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>())
	{
		Nav->UnregisterAgent(*this);
	}
	BoardVelocity = FVector::ZeroVector;
	OnChanged.Broadcast(*this);
}

bool AEGChessUnit::CanAct() const
{
	return IsFighting() && !Abilities->HasMatchingGameplayTag(EGTags::ControlStun) &&
		   !Abilities->HasMatchingGameplayTag(EGTags::ControlFreeze) &&
		   !Abilities->HasMatchingGameplayTag(EGTags::StateCombatLocked) &&
		   !Abilities->HasMatchingGameplayTag(EGTags::StateReviving);
}

bool AEGChessUnit::CanMove() const
{
	return CanAct() && Identity.Definition->FindStats()->bBoardMovement &&
		   !Abilities->HasMatchingGameplayTag(EGTags::StateControlRoot) &&
		   !Abilities->HasMatchingGameplayTag(EGTags::Acting);
}

bool AEGChessUnit::CanBeTargeted() const
{
	return IsFighting() && !Abilities->HasMatchingGameplayTag(EGTags::StateUntargetable);
}

void AEGChessUnit::Advance(TEGWriteKey<UEGBoardNavigationSubsystem>, FVector Destination, FVector Velocity)
{
	BoardVelocity = Velocity;
	if (Velocity.IsNearlyZero() || !CanMove())
	{
		return;
	}
	SetActorLocation(Destination + FVector::UpVector * GetCapsuleComponent()->GetScaledCapsuleHalfHeight(), false);
	Face(Destination + Velocity);
}

void AEGChessUnit::Warp(TEGWriteKey<UEGBoardNavigationSubsystem>, FVector Position)
{
	BoardVelocity = FVector::ZeroVector;
	SetActorLocation(Position + FVector::UpVector * GetCapsuleComponent()->GetScaledCapsuleHalfHeight(), false, nullptr,
					 ETeleportType::TeleportPhysics);
}

void AEGChessUnit::Face(FVector Position)
{
	auto Delta = Position - GroundPosition();
	Delta.Z = 0;
	if (!Delta.IsNearlyZero())
	{
		SetActorRotation(Delta.Rotation());
	}
}

void AEGChessUnit::EndPlay(const EEndPlayReason::Type Reason)
{
	if (CurrentMode == EEGUnitMode::Combat)
	{
		CurrentMode = EEGUnitMode::Settlement;
		ClearRound();
	}
	OnLeaving.Broadcast(*this);
	OnLeaving.Clear();
	OnChanged.Clear();
	for (const auto& Pair : ControlEvents)
	{
		Abilities->RegisterGameplayTagEvent(Pair.Key).Remove(Pair.Value);
	}
	ControlEvents.Reset();
	Abilities->ClearActorInfo();
	Super::EndPlay(Reason);
}
