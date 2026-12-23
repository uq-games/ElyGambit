#pragma once

#include "CoreMinimal.h"
#include "Board/EGChessUnit.h"
#include "EGDeploymentRule.h"
#include "GAS/EGGameplayAbility.h"
#include "GA_VillV.generated.h"

UCLASS()
class ELYGAMBITGAMEPLAY_API UEGVillVDeploymentExt final : public UEGDeploymentRule
{
	GENERATED_BODY()
public:
	virtual bool Plan(FIntPoint Anchor, int32 Facing, TConstArrayView<FIntPoint> Offsets,
					  TConstArrayView<FIntPoint> FreeCells, TArray<FEGSubUnitPlacement>& Out) const override;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API AEGVillVEmplacement final : public AEGChessUnit
{
	GENERATED_BODY()
public:
	bool Occupied() const;
	bool IsCannon() const { return Spec().Part == 1; }
	bool Aim(AEGChessUnit& Victim, float Speed, float Tolerance, float DeltaTime);
	void Fire(AEGChessUnit& Pilot, AEGChessUnit& Victim, const UEGAbilitySet& Tuning, float Boost, bool bAutomatic);
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_VillV_Mechanism final : public UEGPassiveAbility
{
	GENERATED_BODY()
	virtual void BeginPassive() override;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_VillV_Pilot final : public UEGPassiveAbility
{
	GENERATED_BODY()
public:
	static UGA_VillV_Pilot* Get(const AEGChessUnit& Pilot);
	AEGVillVEmplacement* Mount() const;
	int32 Seat() const;
	bool Switch();
	void CoverFire();

private:
	virtual void BeginPassive() override;
	virtual void EndPassive() override;
	void Travel(AEGVillVEmplacement& Next, bool bWalk);
	void TickPilot(float DeltaTime);
	void Arrive();
	void LostDevice(AEGChessUnit& Part);
	AEGVillVEmplacement* Spare() const;

	UPROPERTY(Transient)
	TWeakObjectPtr<AEGVillVEmplacement> Selected;
	UPROPERTY(Transient)
	TWeakObjectPtr<AEGVillVEmplacement> Automatic;
	FVector From = FVector::ZeroVector;
	float TravelTime = 0.f;
	float Elapsed = 0.f;
	float AutoRemaining = 0.f;
	float AutoWait = 0.f;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_VillV_MountSwitch final : public UGA_Ultimate
{
	GENERATED_BODY()
	virtual bool CanStart(const AEGChessUnit& Actor) const override;
	virtual bool NeedsTarget() const override { return false; }
	virtual UAnimMontage* SelectClip(const FEGUnitPresentationProfile& Profile) const override;
	virtual void Release(AEGChessUnit& Actor, AEGChessUnit* Victim) override;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_VillV_Artillery final : public UGA_BasicAttack
{
	GENERATED_BODY()
	// The active device and automatic covering fire both announce each muzzle at launch.
	virtual FGameplayTag ActionCue() const override { return {}; }
	virtual bool CanStart(const AEGChessUnit& Actor) const override;
	virtual UAnimMontage* SelectClip(const FEGUnitPresentationProfile& Profile) const override;
	virtual void Release(AEGChessUnit& Actor, AEGChessUnit* Victim) override;
};
