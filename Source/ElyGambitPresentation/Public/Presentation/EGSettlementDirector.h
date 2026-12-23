#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AbilitySystemInterface.h"
#include "GameplayTagContainer.h"
#include "EGSettlementDirector.generated.h"

class AEGChessBoard;
class UAudioComponent;
class FEGAvatarRig;
class UAbilitySystemComponent;
class UEGHeroDataAsset;
class UEGAudioSubsystem;
class UNiagaraComponent;
class USkeletalMeshComponent;
class UStaticMeshComponent;
class UAnimSequence;
struct FEGRoundReceipt;

UENUM(BlueprintType)
enum class EEGSettlementState : uint8
{
	Waiting,
	Challenge,
	InFlight,
	Impact,
	Recover,
	Complete,
	Hold
};

/** Two cosmetic chess masters. A receipt is immutable, the scene cannot change its result. */
UCLASS(Transient)
class ELYGAMBITPRESENTATION_API AEGSettlementDirector final : public AActor, public IAbilitySystemInterface
{
	GENERATED_BODY()
public:
	AEGSettlementDirector();
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override { return Effects; }
	virtual void EndPlay(EEndPlayReason::Type Reason) override;
	virtual void Tick(float Seconds) override;
	bool SetStage(const AEGChessBoard& Board);
	void Reveal();
	bool EvaluateStandby();
	USkeletalMeshComponent* StationBody(bool bPlayer) const;
	void Expose(bool bPlayer, bool bArrivalEffect);
	bool Play(const FEGRoundReceipt& Result);
	void Stop();
	bool Skip();
	bool CanSkip() const;
	float ImpactAge() const;
	double SceneTime() const { return Age; }
	EEGSettlementState State() const { return Current; }
	void Address(UAnimSequence* Animation);
	FVector Focus() const;
	FVector Facing() const;
	int32 Impacts() const { return HitCount; }

private:
	struct FMaster
	{
		TSharedPtr<FEGAvatarRig> Rig;
		TWeakObjectPtr<USkeletalMeshComponent> Body;
		TWeakObjectPtr<UEGHeroDataAsset> Form;
		float Height() const;
		void Update(float Seconds);
		FVector Hand() const;
		FVector Torso() const;
		void Release(double Elapsed, double StartRate);
		void Draw(float Rate, float Offset);
		void Rest();
		void PlayClip(UAnimSequence* Clip);
	};
	bool Bind(FMaster& Out, USkeletalMeshComponent& Mesh, UEGHeroDataAsset* Form, FVector Point, FVector Aim);
	void Launch();
	void MoveFlight();
	void ClearFlight();
	void Strike();
	void Advance(double Now);
	UNiagaraComponent* Burst(FName Key, const FVector& Point, const FRotator& Aim = FRotator::ZeroRotator,
							  bool bFlight = false);
	void Effect(FGameplayTag Tag, const FVector& Point, USceneComponent* Anchor = nullptr);
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USkeletalMeshComponent> PlayerBody;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USkeletalMeshComponent> OpponentBody;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UAbilitySystemComponent> Effects;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Payload;
	TWeakObjectPtr<UNiagaraComponent> KillLight;
	TWeakObjectPtr<UNiagaraComponent> Gather;
	TWeakObjectPtr<UNiagaraComponent> CenterHit;
	TWeakObjectPtr<UNiagaraComponent> Wake;
	TWeakObjectPtr<UNiagaraComponent> Flight;
	TWeakObjectPtr<UNiagaraComponent> Charge;
	TArray<TWeakObjectPtr<UNiagaraComponent>> EffectsInScene;
	TWeakObjectPtr<UAudioComponent> Voice;
	double Age = 0.;
	double DrawAt = 0.;
	double DrawRate = 1.;
	double DrawStart = 0.;
	float PlayRate = 1.f;
	static constexpr double Rise = 375.;
	bool bDrew = false;
	bool bGathered = false;
	bool bMeasured = false;
	bool bFlashed = false;
	bool bResponse = false;
	FMaster Friendly;
	FMaster Hostile;
	TWeakObjectPtr<UEGAudioSubsystem> Audio;
	EEGSettlementState Current = EEGSettlementState::Waiting;
	double ShootAt = 0.;
	double ImpactAt = 0.;
	double RecoverAt = 0.;
	FVector From = FVector::ZeroVector;
	FVector To = FVector::ZeroVector;
	FGuid Round;
	bool bPlayerWon = false;
	int32 HitCount = 0;
};
