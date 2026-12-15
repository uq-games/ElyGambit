#include "Board/EGChessUnit.h"

#include "AbilitySystemComponent.h"
#include "Board/EGBoardNavigationSubsystem.h"
#include "Combat/EGUnitAIComponent.h"
#include "Components/CapsuleComponent.h"
#include "EGGameplayTags.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"

AEGChessUnit::AEGChessUnit()
{
    bReplicates = false;
    AutoPossessAI = EAutoPossessAI::Disabled;
    PrimaryActorTick.bCanEverTick = false;
    Abilities = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystem"));
    Abilities->SetIsReplicated(false);
    AI = CreateDefaultSubobject<UEGUnitAIComponent>(TEXT("UnitAI"));
    GetCapsuleComponent()->InitCapsuleSize(83.f,120.f);
    GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    GetCapsuleComponent()->SetCanEverAffectNavigation(false);
    GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    GetMesh()->SetRelativeLocation(FVector(0,0,-120.f));
    GetCharacterMovement()->SetAutoActivate(false);
    GetCharacterMovement()->PrimaryComponentTick.bStartWithTickEnabled = false;
}

void AEGChessUnit::PostInitializeComponents()
{
    Super::PostInitializeComponents();
    GetCharacterMovement()->DisableMovement();
    GetCharacterMovement()->SetComponentTickEnabled(false);
    Abilities->InitAbilityActorInfo(this,this);
}

float AEGChessUnit::Radius() const
{
    return GetCapsuleComponent()->GetScaledCapsuleRadius();
}

FVector AEGChessUnit::GroundPosition() const
{
    return GetActorLocation() - FVector::UpVector*GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
}

void AEGChessUnit::Place(FVector Position)
{
    BoardVelocity = FVector::ZeroVector;
    const auto Facing = FRotator(0.,Team() == EEGTeam::Allies ? 90. : -90.,0.);
    SetActorLocationAndRotation(Position + FVector::UpVector*GetCapsuleComponent()->GetScaledCapsuleHalfHeight(),
        Facing, false, nullptr, ETeleportType::TeleportPhysics);
}

void AEGChessUnit::Prepare(TEGWriteKey<UEGEconomySubsystem>, const FEGUnitSpec& Unit, FVector Position)
{
    check(Unit.IsValid() && !Unit.RoundId.IsValid());
    if (Mode()!=EEGUnitMode::Preparation) ClearRound();
    Identity = Unit;
    CurrentMode = EEGUnitMode::Preparation;
    bEliminated = false;
    Place(Position);
    SetActorHiddenInGame(false);
    OnChanged.Broadcast(*this);
}

void AEGChessUnit::StartRound(TEGWriteKey<UEGBattleSubsystem>, const FEGUnitSpec& Unit, FVector Position)
{
    check(Mode()==EEGUnitMode::Preparation && Unit.IsValid() && Unit.RoundId.IsValid());
    Identity = Unit;
    CurrentMode = EEGUnitMode::Combat;
    bEliminated = false;
    Place(Position);
    SetActorHiddenInGame(false);
    Abilities->InitAbilityActorInfo(this,this);
    Abilities->AddLooseGameplayTag(EGTags::Combat);
    GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->RegisterAgent(*this);
    AI->Start(*this);
    OnChanged.Broadcast(*this);
}

void AEGChessUnit::ClearRound()
{
    AI->Stop();
    BoardVelocity = FVector::ZeroVector;
    if (auto* Nav = GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()) Nav->UnregisterAgent(*this);
    Abilities->CancelAllAbilities();
    Abilities->ClearAllAbilities();
    Abilities->RemoveActiveEffects(FGameplayEffectQuery());
    Abilities->RemoveAllGameplayCues();
    Abilities->SetLooseGameplayTagCount(EGTags::Combat,0);
    Abilities->SetLooseGameplayTagCount(EGTags::Dead,0);
    Identity.RoundId.Invalidate();
}

void AEGChessUnit::FinishRound(TEGWriteKey<UEGBattleSubsystem>)
{
    if (Mode()!=EEGUnitMode::Combat) return;
    CurrentMode = EEGUnitMode::Settlement;
    ClearRound();
    OnChanged.Broadcast(*this);
}

void AEGChessUnit::Eliminate(TEGWriteKey<UEGBattleSubsystem>)
{
    if (!IsFighting()) return;
    bEliminated = true;
    AI->Stop();
    Abilities->AddLooseGameplayTag(EGTags::Dead);
    Abilities->CancelAllAbilities();
    if (auto* Nav = GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()) Nav->UnregisterAgent(*this);
    BoardVelocity = FVector::ZeroVector;
    OnChanged.Broadcast(*this);
}

bool AEGChessUnit::CanAct() const
{
    return IsFighting() && !Abilities->HasMatchingGameplayTag(EGTags::ControlStun) &&
        !Abilities->HasMatchingGameplayTag(EGTags::StateReviving);
}

bool AEGChessUnit::CanMove() const
{
    return CanAct() && Identity.Definition->FindStats()->bBoardMovement &&
        !Abilities->HasMatchingGameplayTag(EGTags::Acting);
}

bool AEGChessUnit::CanBeTargeted() const
{
    return IsFighting() && !Abilities->HasMatchingGameplayTag(EGTags::StateUntargetable);
}

void AEGChessUnit::Advance(TEGWriteKey<UEGBoardNavigationSubsystem>, FVector Destination, FVector Velocity)
{
    BoardVelocity = Velocity;
    if (Velocity.IsNearlyZero() || !CanMove()) return;
    SetActorLocation(Destination + FVector::UpVector*GetCapsuleComponent()->GetScaledCapsuleHalfHeight(), false);
    Face(Destination + Velocity);
}

void AEGChessUnit::Face(FVector Position)
{
    auto Delta = Position - GroundPosition();
    Delta.Z = 0;
    if (!Delta.IsNearlyZero()) SetActorRotation(Delta.Rotation());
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
    Abilities->ClearActorInfo();
    Super::EndPlay(Reason);
}
