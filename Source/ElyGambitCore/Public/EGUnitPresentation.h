#pragma once
#include "CoreMinimal.h"
#include "EGUnitPresentation.generated.h"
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
 UPROPERTY(EditAnywhere,BlueprintReadOnly) FName Node;
 UPROPERTY(EditAnywhere,BlueprintReadOnly) bool bUltimate=false;
 /** Spoken character lines are permitted only during an ultimate action. */
 UPROPERTY(EditAnywhere,BlueprintReadOnly) bool bVoice=false;
 UPROPERTY(EditAnywhere,BlueprintReadOnly) int32 AttackIndex=INDEX_NONE;
 UPROPERTY(EditAnywhere,BlueprintReadOnly) TArray<TSoftObjectPtr<USoundBase>> Sounds;
 /** Optional per-event voice budget; empty retains the character's sound group. */
 UPROPERTY(EditAnywhere,BlueprintReadOnly) TSoftObjectPtr<USoundConcurrency> ConcurrencyOverride;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,meta=(ClampMin="0")) float Volume=1.f;
 UPROPERTY(EditAnywhere,BlueprintReadOnly) bool bAtTarget=false;
 UPROPERTY(EditAnywhere,BlueprintReadOnly) bool bStopOnCancel=true;
 UPROPERTY(EditAnywhere,BlueprintReadOnly) bool bAvoidImmediateRepeat=false;
};

/** Optional cosmetic attack rotation. One entry still represents one gameplay action. */
USTRUCT(BlueprintType)
struct ELYGAMBITCORE_API FEGActionClip
{
 GENERATED_BODY()
 UPROPERTY(EditAnywhere,BlueprintReadOnly) TSoftObjectPtr<UAnimSequence> Animation;
 UPROPERTY(EditAnywhere,BlueprintReadOnly) TSoftObjectPtr<UAnimMontage> Montage;
};
USTRUCT(BlueprintType)
struct ELYGAMBITCORE_API FEGUnitAttachment
{
 GENERATED_BODY()
 UPROPERTY(EditAnywhere,BlueprintReadOnly) TSoftObjectPtr<UStaticMesh> Mesh;
 UPROPERTY(EditAnywhere,BlueprintReadOnly) TSoftObjectPtr<USkeletalMesh> DeformableMesh;
 UPROPERTY(EditAnywhere,BlueprintReadOnly) FName Bone;
 UPROPERTY(EditAnywhere,BlueprintReadOnly) FTransform Offset;
 /** Optional animated weapon. Empty retains legacy poseable weapon behavior. */
 UPROPERTY(EditAnywhere,BlueprintReadOnly) TSoftClassPtr<UObject> AnimationClass;
 /** Asset-authored local transform includes import scale once; no runtime bone-scale inversion. */
 UPROPERTY(EditAnywhere,BlueprintReadOnly) bool bUseAssetBinding=false;
 UPROPERTY(EditAnywhere,BlueprintReadOnly) TSoftObjectPtr<UStaticMesh> NockedArrow;
};


/** All references are soft. Neither the simulation nor the catalog loads a rig to query stats. */
USTRUCT(BlueprintType)
struct ELYGAMBITCORE_API FEGUnitPresentationProfile
{
    GENERATED_BODY()
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation|Hover",meta=(ClampMin="0")) float HoverHeight=0.f;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation|Hover",meta=(ClampMin="0")) float HoverAmplitude=0.f;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation|Hover",meta=(ClampMin="0.01")) float HoverFrequency=1.f;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation") TSoftObjectPtr<UTexture2D> FormArtwork;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation") TSoftObjectPtr<USoundBase> AttackSound;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation") TSoftObjectPtr<USoundBase> SkillSound;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation|Audio") bool bUseEventAudio=false;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation|Audio") TArray<FEGActionAudio> AudioEvents;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation|Audio",meta=(ClampMin="0")) float CombatAudioVolume=.35f;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation|Audio") TSoftObjectPtr<USoundAttenuation> AudioAttenuation;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation|Audio") TSoftObjectPtr<USoundConcurrency> AudioConcurrency;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation") FName ProjectileSocket=TEXT("Bip001-L-Hand");
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation") TArray<FEGUnitAttachment> Weapons;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation") TArray<FName> HiddenPresentationBones;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation") TSoftObjectPtr<UStaticMesh> ProjectileMesh;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation") TSoftObjectPtr<USkeletalMesh> Mesh;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation") TSoftClassPtr<UObject> AnimationClass;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation") TSoftObjectPtr<UAnimSequence> IdleAnimation;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation|Settlement") TSoftObjectPtr<UAnimSequence> SettlementIdleAnimation;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation") TSoftObjectPtr<UAnimSequence> WalkAnimation;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation") TSoftObjectPtr<UAnimSequence> RunAnimation;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation") float RunAnimationMinSpeed=250.f;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation",meta=(ClampMin="0")) float WalkReferenceSpeed=0.f;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation",meta=(ClampMin="0")) float RunReferenceSpeed=0.f;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation") TSoftObjectPtr<UAnimSequence> AttackAnimation;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation") TSoftObjectPtr<UAnimSequence> DeathAnimation;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation") TSoftObjectPtr<UAnimSequence> SkillAnimation;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation") TSoftObjectPtr<UAnimSequence> HitAnimation;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation") TSoftObjectPtr<UAnimMontage> AttackMontage;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation") TArray<FEGActionClip> AttackSequence;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation") TSoftObjectPtr<UAnimMontage> SkillMontage;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation") TArray<FEGActionClip> UltimateSequence;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation|Audio") TSoftObjectPtr<USoundBase> PreparationEntranceVoice;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation",meta=(ClampMin="-1")) float DeathVisualHideDelay=-1.f;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation",meta=(ClampMin="0.1",ClampMax="4")) float UltimatePlaybackRate=1.f;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation") TSoftObjectPtr<UAnimMontage> HitMontage;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation") TSoftObjectPtr<UAnimMontage> DeathMontage;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation") TSoftObjectPtr<UMaterialInterface> AttackMaterial;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation") TSoftObjectPtr<UMaterialInterface> SkillMaterial;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation") FVector MeshScale=FVector(1.f);
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation|Board",meta=(ClampMin="0.01",ClampMax="1.0")) float BoardModelScale=1.f;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation") float PresentationGroundOffset=0.f;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation") float PresentationHeight=0.f;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation",meta=(ClampMin="0")) float VitalsAnchorHeight=0.f;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation") float PresentationPickRadius=48.f;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation") FRotator PresentationRotation=FRotator(0,-90,0);

    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<TSoftObjectPtr<UAnimSequence>> DeathVariations;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<TSoftObjectPtr<UAnimSequence>> SettlementVariations;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TSoftObjectPtr<UAnimSequence> Entrance;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TSoftObjectPtr<UTexture2D> Portrait;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TSoftObjectPtr<UTexture2D> Signet;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FLinearColor SignetColor = FLinearColor::White;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float SignetSize = 180.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TMap<FName, TSoftObjectPtr<UObject>> Effects;
};
