#pragma once

#include "CoreMinimal.h"
#include "EGUnitPresentation.h"

class UEGCombatAnimInstance;
class UEGHeroDataAsset;
class USkeletalMeshComponent;
class UActorComponent;

/** Parts belong to the actor. This sampler only contains weak observers and profile-relative keys. */
class FEGAvatarRig
{
public:
	bool Bind(USkeletalMeshComponent& InBody, const UEGHeroDataAsset& Definition, UActorComponent* Follow = nullptr);
	void Release();
	void Evaluate(const FEGAvatarMotion* Pose, float Time, bool bVisible = true);
	int32 NumVisibleParts() const;
	static const FEGAvatarMotion* Find(const FEGUnitPresentationProfile& Rig, EEGAvatarPose Pose,
									   UAnimMontage* Action = nullptr,
									   const class UAbilitySystemComponent* Abilities = nullptr);

private:
	struct FLayer
	{
		TWeakObjectPtr<USkeletalMeshComponent> Surface;
		const FEGPartTrack* Previous = nullptr;
		uint32 Frame = 0;
		bool bFirstSample = false;
	};
	void Sample(FLayer& Layer, const FEGPartTrack& Track, float Local, bool bVisible);
	void Clear(FLayer& Layer);
	USkeletalMeshComponent* Resolve(FLayer& Layer, const FEGPartTrack& Track);
	TMap<FName, FLayer> Parts;
	FLayer Main;
	TWeakObjectPtr<UActorComponent> Prerequisite;
	uint32 Counter = 0;
};
