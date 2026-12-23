#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "GameplayTagAssetInterface.h"
#include "AnimNotify_EGGameplayEvent.generated.h"

/** Stateless event. Only the active montage on the avatar may signal its running ability. */
UCLASS(meta = (DisplayName = "EG Gameplay Event"))
class ELYGAMBITPRESENTATION_API UAnimNotify_EGGameplayEvent final : public UAnimNotify, public IGameplayTagAssetInterface
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Event", meta = (Categories = "Event.Anim"))
	FGameplayTag EventTag;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Event")
	float Magnitude = 1.f;
	/** Optional cosmetic audio marker. Never interpreted as a gameplay command. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Event")
	FName AudioNode;
	virtual void GetOwnedGameplayTags(FGameplayTagContainer& OutTags) const override
	{
		OutTags.Reset();
		OutTags.AddTag(EventTag);
	}
	virtual void Notify(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Asset,
						const FAnimNotifyEventReference& Reference) override;
	virtual FString GetNotifyName_Implementation() const override;
};
