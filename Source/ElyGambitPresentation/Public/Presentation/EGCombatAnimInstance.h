#pragma once
#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "EGCombatAnimInstance.generated.h"

class UEGHeroDataAsset;
class UAnimSequence;

/** AnimGraph state is sampled from the same pawn that owns the montage and ASC. */
UCLASS(BlueprintType, Blueprintable)
class ELYGAMBITPRESENTATION_API UEGCombatAnimInstance : public UAnimInstance
{
	GENERATED_BODY()
public:
	virtual void NativeInitializeAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
	virtual void NativeUninitializeAnimation() override;
	void Configure(const UEGHeroDataAsset& Form);
	void React();
	UAnimMontage* GetDominantActionMontage(float& OutPosition, float& OutWeight) const;
	UFUNCTION(BlueprintCallable, Category = "Presentation")
	void SetSourcePose(UAnimSequence* Clip, float Time, int32 State);
	void ResetSourcePose();
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Presentation")
	float Speed = 0;
	/** AnimGraph gait rate only. Never changes the montage or gameplay clock. */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Presentation")
	float LocomotionRate = 1.f;
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Presentation")
	bool bIdle = true;
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Presentation")
	bool bWalk = false;
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Presentation")
	bool bRun = false;
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Presentation")
	bool bDead = false;
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Presentation")
	bool bHit = false;
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Presentation")
	bool bReviving = false;
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Presentation")
	int32 FormIndex = 0;
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Presentation")
	int32 DevicePhase = 0;
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Presentation")
	TObjectPtr<UAnimSequence> PassiveClip;
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Presentation")
	float PassiveTime = 0;
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Presentation|States")
	TObjectPtr<UAnimSequence> IdleClip;
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Presentation|States")
	TObjectPtr<UAnimSequence> WalkClip;
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Presentation|States")
	TObjectPtr<UAnimSequence> RunClip;
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Presentation|States")
	TObjectPtr<UAnimSequence> HitClip;
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Presentation|States")
	TObjectPtr<UAnimSequence> DeathClip;
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Presentation|States")
	float IdleTime = 0;
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Presentation|States")
	float WalkTime = 0;
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Presentation|States")
	float RunTime = 0;
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Presentation|States")
	float HitTime = 0;
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Presentation|States")
	float DeathTime = 0;

private:
	UPROPERTY(Transient)
	TObjectPtr<const UEGHeroDataAsset> Definition;
	void SetStateSample(UAnimSequence* Clip, float Time, int32 State);
	int32 SourceState = INDEX_NONE;
	int32 OutgoingState = INDEX_NONE;
	float OutgoingBlendRemaining = 0.f;
	float OutgoingRate = 1.f;
	float OutgoingTime = 0.f;
	float PassiveRate = 1.f;
	float PassiveAge = 0.f;
	bool bExternalPose = false;
};

UCLASS(BlueprintType, Blueprintable)
class ELYGAMBITPRESENTATION_API UEGCombatPartAnimInstance : public UEGCombatAnimInstance
{
	GENERATED_BODY()
public:
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Presentation")
	TObjectPtr<UAnimSequence> SourceClip;
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Presentation")
	float SourceTime = 0.f;
	void SamplePart(UAnimSequence* Clip, float Time);
};

UCLASS(BlueprintType, Blueprintable)
class ELYGAMBITPRESENTATION_API UEGBowAnimInstance : public UEGCombatAnimInstance
{
	GENERATED_BODY()
public:
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Bow")
	float BowDraw = 0;
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Bow")
	FVector StringOffset = FVector::ZeroVector;
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Bow")
	FVector LimbOffset = FVector::ZeroVector;
};
