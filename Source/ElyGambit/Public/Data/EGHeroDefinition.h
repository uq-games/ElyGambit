#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Types/EGChessTypes.h"
#include "Presentation/EGChessAnimInstance.h"
#include "Misc/DataValidation.h"
#include "Data/EGHeroConfig.h"
#include "EGHeroDataAsset.h"
#include "EGHeroDefinition.generated.h"

class UGameplayAbility;
class USkeletalMesh;
class UAnimInstance;
class UAnimSequence;
class UEGHeroCardInfoDefinition;
class UAnimMontage;
class UMaterialInterface;
class UStaticMesh;
class USoundBase;
class UTexture2D;
class UEGMonsterAttackDefinition;
class UEGSourceSummonDefinition;
class AEGChessUnit;

/** Presentation categories only; these do not grant abilities or define combat rules. */
UENUM(BlueprintType)
enum class EEGSkillInfoKind : uint8 { Basic, Ultimate, Passive };

/** Character binding. All numeric form data comes from the registered catalog. */
UCLASS(BlueprintType)
class ELYGAMBIT_API UEGHeroDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
 /** Animation and action bindings used by the board while consuming the primary unit catalog. */
 UPROPERTY(Transient) TObjectPtr<UEGHeroDataAsset> UnitData;
 const UEGHeroDataAsset* CatalogUnit() const;
 const FEGUnitStatsRow& StatRow() const;
 const UEGHeroSkillDefinition* Skill() const { return SkillDefinition ? SkillDefinition.Get() : GetDefault<UEGHeroSkillDefinition>(); }
 const UEGHeroPresentationDefinition* Rig() const { return PresentationDefinition ? PresentationDefinition.Get() : GetDefault<UEGHeroPresentationDefinition>(); }
 /** Optional audio-only configuration for legacy summons; does not change stats or animation bindings. */
 UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="Presentation|Audio") TObjectPtr<UEGHeroPresentationDefinition> CombatAudioOverride;
 const UEGHeroPresentationDefinition* GetCombatAudioPresentation() const {return CombatAudioOverride?CombatAudioOverride.Get():PresentationDefinition.Get();}
 UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="Hero|Card Information") TObjectPtr<UEGHeroCardInfoDefinition> CardInformation;
 /** Optional presentation Blueprint for a combat incarnation; unset preserves the mode's native class. */
 UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="Hero|Presentation") TSoftClassPtr<AEGChessUnit> CombatActorClass;
 UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="Hero|Presentation") TSoftObjectPtr<UEGSourceSummonDefinition> SummonPresentation;
 /** Basic-monster policy; absent on heroes and historical fixtures. */
 UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="Monster") TObjectPtr<UEGMonsterAttackDefinition> MonsterAttack;
 /** Explicit opt-in for the four confirmed base-form skills. Legacy/test definitions retain their behavior. */
 UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="AutoChess|Skill") bool bConfirmedSkills=false;

 /** Allows a roster to be reset for skill redesign without changing basic attacks or other rosters. */
 UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="Hero|Skills") bool bCardSkillsEnabled=true;
 UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="Hero|Configuration") TObjectPtr<UEGHeroPresentationDefinition> PresentationDefinition;
 UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="Hero|Configuration") TObjectPtr<UEGHeroSkillDefinition> SkillDefinition;
 TSubclassOf<UEGHeroSkillBehavior> GetBehaviorClass() const;
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Stats") EEGGrowthType GetGrowthType() const { return StatRow().GrowthType; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Stats") const FEGStatBlock& GetBaseStats() const { return StatRow().BaseStats; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Stats") const FEGStatBlock& GetGrowthPerLevel() const { return StatRow().GrowthPerLevel; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Stats") float GetAttackRange() const { return StatRow().AttackRange; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Stats") float GetMoveSpeed() const { return StatRow().MoveSpeed; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Stats") bool GetBoardMovement() const { return StatRow().bBoardMovement; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Stats") float GetAwakenedUltimateBonus() const { return StatRow().AwakenedUltimateBonus; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Stats") int32 GetSameNameLevelGain() const { return StatRow().SameNameLevelGain; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Stats") int32 GetAwakeningCardCount() const { return StatRow().AwakeningCardCount; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Stats") int32 GetSkillTierStep() const { return StatRow().SkillTierStep; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Stats") float GetManaOnHit() const { return StatRow().ManaOnHit; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Stats") float GetManaOnDamage() const { return StatRow().ManaOnDamage; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Presentation") const TSoftObjectPtr<UTexture2D>& GetFormArtwork() const { return Rig()->FormArtwork; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Presentation") const TSoftObjectPtr<USoundBase>& GetAttackSound() const { return Rig()->AttackSound; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Presentation") const TSoftObjectPtr<USoundBase>& GetSkillSound() const { return Rig()->SkillSound; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Presentation") const FName& GetProjectileSocket() const { return Rig()->ProjectileSocket; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Presentation") const TArray<FEGWeaponBinding>& GetWeapons() const { return Rig()->Weapons; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Presentation") const TArray<FName>& GetHiddenPresentationBones() const { return Rig()->HiddenPresentationBones; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Presentation") const TSoftObjectPtr<UStaticMesh>& GetProjectileMesh() const { return Rig()->ProjectileMesh; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Presentation") const TSoftObjectPtr<USkeletalMesh>& GetMesh() const { return Rig()->Mesh; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Presentation") const TSoftClassPtr<UAnimInstance>& GetAnimationClass() const { return Rig()->AnimationClass; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Presentation") const TSoftObjectPtr<UAnimSequence>& GetIdleAnimation() const { return Rig()->IdleAnimation; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Presentation") const TSoftObjectPtr<UAnimSequence>& GetWalkAnimation() const { return Rig()->WalkAnimation; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Presentation") const TSoftObjectPtr<UAnimSequence>& GetRunAnimation() const { return Rig()->RunAnimation; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Presentation") float GetRunAnimationMinSpeed() const { return Rig()->RunAnimationMinSpeed; }
 float GetWalkReferenceSpeed() const {return Rig()->WalkReferenceSpeed;}
 float GetRunReferenceSpeed() const {return Rig()->RunReferenceSpeed;}
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Presentation") const TSoftObjectPtr<UAnimSequence>& GetAttackAnimation() const { return Rig()->AttackAnimation; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Presentation") const TSoftObjectPtr<UAnimSequence>& GetDeathAnimation() const { return Rig()->DeathAnimation; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Presentation") const TSoftObjectPtr<UAnimSequence>& GetSkillAnimation() const { return Rig()->SkillAnimation; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Presentation") const TSoftObjectPtr<UAnimSequence>& GetHitAnimation() const { return Rig()->HitAnimation; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Presentation") const TSoftObjectPtr<UAnimMontage>& GetAttackMontage() const { return Rig()->AttackMontage; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Presentation") const TSoftObjectPtr<UAnimMontage>& GetSkillMontage() const { return Rig()->SkillMontage; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Presentation") const TSoftObjectPtr<UAnimMontage>& GetHitMontage() const { return Rig()->HitMontage; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Presentation") const TSoftObjectPtr<UAnimMontage>& GetDeathMontage() const { return Rig()->DeathMontage; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Presentation") const TSoftObjectPtr<UMaterialInterface>& GetAttackMaterial() const { return Rig()->AttackMaterial; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Presentation") const TSoftObjectPtr<UMaterialInterface>& GetSkillMaterial() const { return Rig()->SkillMaterial; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Presentation") const FVector& GetMeshScale() const { return Rig()->MeshScale; }
 float GetBoardModelScale() const {return Rig()->BoardModelScale;}
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Presentation") float GetPresentationGroundOffset() const { return Rig()->PresentationGroundOffset; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Presentation") float GetPresentationHeight() const { return Rig()->PresentationHeight; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Presentation") float GetVitalsAnchorHeight() const
 {const float Height=Rig()->VitalsAnchorHeight;return Height>0?Height:GetPresentationHeight();}
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Presentation") float GetPresentationPickRadius() const { return Rig()->PresentationPickRadius; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Presentation") const FRotator& GetPresentationRotation() const { return Rig()->PresentationRotation; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Skill") const FVector& GetSkillMultipliers() const { return Skill()->SkillMultipliers; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Skill") const FVector& GetSkillSecondary() const { return Skill()->SkillSecondary; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Skill") const FEGHeroSkillRules& GetSkillRules() const { return Skill()->SkillRules; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Skill") const FText& GetCardSkillDescription() const { return Skill()->CardSkillDescription; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Skill") const FText& GetPassiveDescription() const { return Skill()->PassiveDescription; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Skill") const FText& GetBasicDescription() const { return Skill()->BasicDescription; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Skill") const FText& GetUltimateDescription() const { return Skill()->UltimateDescription; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Skill") TSubclassOf<UGameplayAbility> GetBasicAttackAbility() const { return Skill()->BasicAttackAbility; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Skill") TSubclassOf<UGameplayAbility> GetUltimateAbility() const { if(!bCardSkillsEnabled)return nullptr; return Skill()->UltimateAbility; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Skill") float GetUltimateDamageMultiplier() const { return Skill()->UltimateDamageMultiplier; }
 UFUNCTION(BlueprintPure,Category="Hero|Resolved Skill") float GetUltimateRadius() const { return Skill()->UltimateRadius; }

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) FName HeroId;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) FIntPoint PlacementFootprint = FIntPoint(1,1);
    FIntPoint GetPlacementFootprint() const
    {
        if (const auto* Data = CatalogUnit()) return Data->PlacementFootprint;
        return PlacementFootprint;
    }
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TSoftObjectPtr<UTexture2D> CardFrameTexture;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) EEGHeroKind HeroKind = EEGHeroKind::Generic;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) bool bEnhancedForm = false;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UEGHeroDefinition> EnhancedDefinition;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UEGHeroDefinition> SummonDefinition;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) FText DisplayName;
    UAnimMontage* GetPresentationMontage(EGPresentationAction Action) const;
	UFUNCTION(BlueprintPure, Category = "AutoChess|Hero")
	FEGStatBlock EvaluateStats(int32 Level) const;
	/** Clip set handed to the crossfading presentation anim instance. */
	UFUNCTION(BlueprintPure,Category="AutoChess|Presentation") FEGPresentationClips BuildPresentationClips() const;
	UFUNCTION(BlueprintPure,Category="AutoChess|Skill") FText GetSkillDetails(int32 Level,bool Awakened) const;
	UFUNCTION(BlueprintPure,Category="AutoChess|Skill") FText GetPlayerFacingSkillName() const;
 FText GetPlayerFacingSkillSectionName(EEGSkillInfoKind Kind) const;
	UFUNCTION(BlueprintPure,Category="AutoChess|Skill") FText GetPlayerFacingSkillEffect() const;
	UFUNCTION(BlueprintPure,Category="AutoChess|Skill") FText GetPlayerFacingSkillSection(EEGSkillInfoKind Kind) const;
	static FEGStatBlock MakeZeroGrowth();
	bool ValidateDefinition(FString& Error,bool bCheckAnimation=false) const;
#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif
};
