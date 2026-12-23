#pragma once
#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "EGUnitPresentation.generated.h"
class UCurveFloat;
class UAnimInstance;
class UStaticMesh;
class USkeletalMesh;
class UTexture2D;
class USoundAttenuation;
class UMaterialInterface;
class UAnimSequence;
class UAnimMontage;
class USoundBase;
class USoundConcurrency;

/** Event names are cosmetic; they never submit gameplay hits. INDEX_NONE matches every stroke. */
USTRUCT(BlueprintType)
struct ELYGAMBITCORE_API FEGActionAudio
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FName Node;
	/** No matching sound notify in this action. Fire once at the authoritative release instead. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	bool bOnRelease = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	bool bUltimate = false;
	/** Spoken character lines are permitted only during an ultimate action. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	bool bVoice = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	int32 AttackIndex = INDEX_NONE;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TArray<TSoftObjectPtr<USoundBase>> Sounds;
	/** Optional per-event voice budget; empty retains the character's sound group. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TSoftObjectPtr<USoundConcurrency> ConcurrencyOverride;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0"))
	float Volume = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	bool bAtTarget = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	bool bStopOnCancel = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	bool bAvoidImmediateRepeat = false;
};

/** Optional cosmetic attack rotation. One entry still represents one gameplay action. */
USTRUCT(BlueprintType)
struct ELYGAMBITCORE_API FEGActionClip
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TSoftObjectPtr<UAnimSequence> Animation;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TSoftObjectPtr<UAnimMontage> Montage;
	/** Source seconds to the recovery marker. Zero derives the window from the montage. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0"))
	float ActiveWindowSeconds = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0.9"))
	float MinPlayRate = .9f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMax = "2.25"))
	float MaxPlayRate = 2.05f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0", ClampMax = "0.4"))
	float BlendOutOnFinish = .14f;
};
UENUM(BlueprintType)
enum class EEGAvatarPose : uint8
{
	Planning,
	Arrival,
	Idle,
	Walk,
	Run,
	Hit,
	Death,
	Settlement,
	Action
};

UENUM(BlueprintType)
enum class EEGPartDriver : uint8
{
	Main,
	Follower,
	Graph,
	Socket
};

USTRUCT(BlueprintType)
struct ELYGAMBITCORE_API FEGMaterialTrack
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	int32 Slot = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TSoftObjectPtr<UCurveFloat> Visibility;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TSoftObjectPtr<UMaterialInterface> Material;
};

/** Local time is read from the owning montage. A part has no action clock or gameplay notifies. */
USTRUCT(BlueprintType)
struct ELYGAMBITCORE_API FEGPartTrack
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FName Part;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	EEGPartDriver Driver = EEGPartDriver::Follower;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TSoftObjectPtr<USkeletalMesh> Mesh;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TSoftObjectPtr<UAnimSequence> Sequence;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TSoftClassPtr<UAnimInstance> AnimClass;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FName Socket;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FTransform Offset;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float Start = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float SourceOffset = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float Duration = 0.f;
	/** Optional descent into the board at the end of an independent, non-looping part. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0"))
	float RetractSeconds = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0"))
	float RetractDistance = 0.f;
	/** Optional 0..1 dissolution phase for the part's override materials. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FName RetractParameter;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	bool bLoop = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	bool bVisible = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TSoftObjectPtr<UCurveFloat> Visibility;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TMap<FName, TSoftObjectPtr<UCurveFloat>> Scalars;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TArray<FEGMaterialTrack> Materials;
};

USTRUCT(BlueprintType)
struct ELYGAMBITCORE_API FEGAvatarMotion
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	EEGAvatarPose Pose = EEGAvatarPose::Idle;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FGameplayTag RequiredState;
	/** Body offset in actor space while this passive stance is in effect, including attacks. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FVector StanceTranslation = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float StanceYaw = 0.f;
	/** Shared virtual rider bone on a chassis and its pilot. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FName StancePivot;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TSoftObjectPtr<UAnimMontage> Action;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TSoftObjectPtr<UAnimSequence> Passive;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TArray<FEGPartTrack> Tracks;
};

/** All references are soft. Neither the simulation nor the catalog loads a rig to query stats. */
USTRUCT(BlueprintType)
struct ELYGAMBITCORE_API FEGUnitPresentationProfile
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation|Hover", meta = (ClampMin = "0"))
	float HoverHeight = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation|Hover", meta = (ClampMin = "0"))
	float HoverAmplitude = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation|Hover", meta = (ClampMin = "0.01"))
	float HoverFrequency = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float GlidePitch = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float GlideLift = 0.f;
	/** Optional moving top landmark. The authored ground height remains a floor. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FName VitalsBone;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TSoftObjectPtr<UMaterialInterface> HitVeil;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	bool bFadeOnDeath = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
	TSoftObjectPtr<UTexture2D> FormArtwork;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
	TSoftObjectPtr<USoundBase> AttackSound;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
	TSoftObjectPtr<USoundBase> SkillSound;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation|Audio")
	bool bUseEventAudio = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation|Audio")
	TArray<FEGActionAudio> AudioEvents;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation|Audio", meta = (ClampMin = "0"))
	float CombatAudioVolume = .35f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation|Audio")
	TSoftObjectPtr<USoundAttenuation> AudioAttenuation;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation|Audio")
	TSoftObjectPtr<USoundConcurrency> AudioConcurrency;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
	FName ProjectileSocket = TEXT("Bip001-L-Hand");
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
	TArray<FEGAvatarMotion> Motions;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
	TArray<FName> HiddenPresentationBones;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
	TSoftObjectPtr<UStaticMesh> ProjectileMesh;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
	TSoftObjectPtr<USkeletalMesh> Mesh;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
	TSoftClassPtr<UAnimInstance> AnimationClass;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
	TSoftObjectPtr<UAnimSequence> IdleAnimation;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation|Settlement")
	TSoftObjectPtr<UAnimSequence> SettlementIdleAnimation;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
	TSoftObjectPtr<UAnimSequence> WalkAnimation;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
	TSoftObjectPtr<UAnimSequence> RunAnimation;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
	float RunAnimationMinSpeed = 250.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation", meta = (ClampMin = "0"))
	float WalkReferenceSpeed = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation", meta = (ClampMin = "0"))
	float RunReferenceSpeed = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
	TSoftObjectPtr<UAnimSequence> AttackAnimation;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
	TSoftObjectPtr<UAnimSequence> DeathAnimation;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
	TSoftObjectPtr<UAnimSequence> SkillAnimation;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
	TSoftObjectPtr<UAnimSequence> HitAnimation;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
	TSoftObjectPtr<UAnimMontage> AttackMontage;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
	TArray<FEGActionClip> AttackSequence;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
	TSoftObjectPtr<UAnimMontage> SkillMontage;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
	TArray<FEGActionClip> UltimateSequence;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation|Audio")
	TSoftObjectPtr<USoundBase> PreparationEntranceVoice;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation", meta = (ClampMin = "-1"))
	float DeathVisualHideDelay = -1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation", meta = (ClampMin = "0.1", ClampMax = "4"))
	float UltimatePlaybackRate = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
	TSoftObjectPtr<UAnimMontage> HitMontage;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
	TSoftObjectPtr<UAnimMontage> DeathMontage;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
	TSoftObjectPtr<UMaterialInterface> AttackMaterial;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
	TSoftObjectPtr<UMaterialInterface> SkillMaterial;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
	FVector MeshScale = FVector(1.f);
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation|Board",
			  meta = (ClampMin = "0.01", ClampMax = "1.0"))
	float BoardModelScale = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
	float PresentationGroundOffset = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
	float PresentationHeight = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation", meta = (ClampMin = "0"))
	float VitalsAnchorHeight = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
	float PresentationPickRadius = 48.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
	FRotator PresentationRotation = FRotator(0, -90, 0);

	/** Reaction and part effects are data, never a branch on a unit id. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FGameplayTag AccentCue;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FGameplayTag ImpactCue;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FName HitSoundNode;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TArray<TSoftObjectPtr<UAnimSequence>> DeathVariations;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TArray<TSoftObjectPtr<UAnimSequence>> SettlementVariations;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TSoftObjectPtr<UAnimSequence> Entrance;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TSoftObjectPtr<UTexture2D> Portrait;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TSoftObjectPtr<UTexture2D> Signet;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FLinearColor SignetColor = FLinearColor::White;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float SignetSize = 180.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TMap<FName, TSoftObjectPtr<UObject>> Effects;
};
