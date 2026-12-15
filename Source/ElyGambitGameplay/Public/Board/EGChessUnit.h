#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "GameFramework/Character.h"
#include "Run/EGRunTypes.h"
#include "EGChessUnit.generated.h"

class UAbilitySystemComponent;
class UEGAttributeSet;
class UEGUnitAIComponent;
class UEGBoardNavigationSubsystem;

DECLARE_MULTICAST_DELEGATE_OneParam(FEGUnitChanged, class AEGChessUnit&);

/** A single avatar owns the mesh, ASC and deployment identity for its entire lifetime. */
UCLASS(BlueprintType)
class ELYGAMBITGAMEPLAY_API AEGChessUnit : public ACharacter, public IAbilitySystemInterface
{
	GENERATED_BODY()
public:
	AEGChessUnit();
	static UClass* ClassFor(const UEGHeroDataAsset& Definition);
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override { return Abilities; }
	virtual void PostInitializeComponents() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	const FEGUnitSpec& Spec() const { return Identity; }
	FGuid Id() const { return Identity.Id; }
	FGuid Round() const { return Identity.RoundId; }
	EEGTeam Team() const { return Identity.Team; }
	EEGUnitMode Mode() const { return CurrentMode; }
	bool IsFighting() const { return Mode() == EEGUnitMode::Combat && !bEliminated && !IsActorBeingDestroyed(); }
	bool IsEliminated() const { return bEliminated; }
	bool CanMove() const;
	bool CanAct() const;
	bool CanBeTargeted() const;
	float Radius() const;
	FVector GroundPosition() const;
	FVector Motion() const { return BoardVelocity; }
	const UEGAttributeSet& Attributes() const { return *Stats; }
	bool GrantSet(TEGWriteKey<UEGBattleSubsystem>, const UEGAbilitySet& Set, bool bDefer = false);
	bool ActivateSets(TEGWriteKey<UEGBattleSubsystem>);
	int32 GrantCount() const { return Grants.Num(); }
	int32 Tier() const;
	UEGUnitAIComponent* Brain() const { return AI; }
	void Prepare(TEGWriteKey<UEGEconomySubsystem>, const FEGUnitSpec& Unit, FVector Position);
	void Prepare(TEGWriteKey<UEGBattleSubsystem>, const FEGUnitSpec& Unit, FVector Position);
	void StartRound(TEGWriteKey<UEGBattleSubsystem>, const FEGUnitSpec& Unit, FVector Position);
	void FinishRound(TEGWriteKey<UEGBattleSubsystem>);
	void Eliminate(TEGWriteKey<UEGBattleSubsystem>);
	void Advance(TEGWriteKey<UEGBoardNavigationSubsystem>, FVector Destination, FVector Velocity);
	void Warp(TEGWriteKey<UEGBoardNavigationSubsystem>, FVector Position);
	void Face(FVector Position);

	FEGUnitChanged OnChanged;
	FEGUnitChanged OnLeaving;

private:
	void SetPreparation(const FEGUnitSpec& Unit, FVector Position);
	void Place(FVector Position);
	void ClearRound();
	void ReleaseSets();
	void StateChanged(const FGameplayTag Tag, int32 Count);
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UEGAttributeSet> Stats;
	UPROPERTY(Transient)
	TArray<FEGAbilitySetHandles> Grants;
	TMap<FGameplayTag, FDelegateHandle> ControlEvents;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UAbilitySystemComponent> Abilities;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UEGUnitAIComponent> AI;
	UPROPERTY(Transient)
	FEGUnitSpec Identity;
	UPROPERTY(Transient)
	EEGUnitMode CurrentMode = EEGUnitMode::Preparation;
	FVector BoardVelocity = FVector::ZeroVector;
	bool bEliminated = false;
};
