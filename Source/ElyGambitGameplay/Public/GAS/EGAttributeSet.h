#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemComponent.h"
#include "AttributeSet.h"
#include "Run/EGRunTypes.h"
#include "EGAttributeSet.generated.h"

class AEGChessUnit;
struct FEGDamageEvaluation;

/** Attribute writers are private. Resources change on initialization and through instant GEs. */
UCLASS()
class ELYGAMBITGAMEPLAY_API UEGAttributeSet final : public UAttributeSet
{
    GENERATED_BODY()
public:
    void StartRound(TEGWriteKey<AEGChessUnit>,const FEGUnitSpec& Unit);
    virtual void PreAttributeChange(const FGameplayAttribute& Attribute,float& NewValue) override;
    virtual void PreAttributeBaseChange(const FGameplayAttribute& Attribute,float& NewValue) const override;
    virtual void PostAttributeChange(const FGameplayAttribute& Attribute,float OldValue,float NewValue) override;
    virtual bool PreGameplayEffectExecute(FGameplayEffectModCallbackData& Data) override;
    virtual void PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data) override;

    GAMEPLAYATTRIBUTE_PROPERTY_GETTER(UEGAttributeSet,MaxHealth)
    GAMEPLAYATTRIBUTE_VALUE_GETTER(MaxHealth)
    GAMEPLAYATTRIBUTE_PROPERTY_GETTER(UEGAttributeSet,MaxMana)
    GAMEPLAYATTRIBUTE_VALUE_GETTER(MaxMana)
    GAMEPLAYATTRIBUTE_PROPERTY_GETTER(UEGAttributeSet,AttackPower)
    GAMEPLAYATTRIBUTE_VALUE_GETTER(AttackPower)
    GAMEPLAYATTRIBUTE_PROPERTY_GETTER(UEGAttributeSet,AttackSpeed)
    GAMEPLAYATTRIBUTE_VALUE_GETTER(AttackSpeed)
    GAMEPLAYATTRIBUTE_PROPERTY_GETTER(UEGAttributeSet,Defense)
    GAMEPLAYATTRIBUTE_VALUE_GETTER(Defense)
    GAMEPLAYATTRIBUTE_PROPERTY_GETTER(UEGAttributeSet,AttackRange)
    GAMEPLAYATTRIBUTE_VALUE_GETTER(AttackRange)
    GAMEPLAYATTRIBUTE_PROPERTY_GETTER(UEGAttributeSet,MoveSpeed)
    GAMEPLAYATTRIBUTE_VALUE_GETTER(MoveSpeed)
    GAMEPLAYATTRIBUTE_PROPERTY_GETTER(UEGAttributeSet,ManaOnHit)
    GAMEPLAYATTRIBUTE_VALUE_GETTER(ManaOnHit)
    GAMEPLAYATTRIBUTE_PROPERTY_GETTER(UEGAttributeSet,ManaOnDamage)
    GAMEPLAYATTRIBUTE_VALUE_GETTER(ManaOnDamage)
    GAMEPLAYATTRIBUTE_PROPERTY_GETTER(UEGAttributeSet,Health)
    GAMEPLAYATTRIBUTE_VALUE_GETTER(Health)
    GAMEPLAYATTRIBUTE_PROPERTY_GETTER(UEGAttributeSet,Mana)
    GAMEPLAYATTRIBUTE_VALUE_GETTER(Mana)
    GAMEPLAYATTRIBUTE_PROPERTY_GETTER(UEGAttributeSet,Shield)
    GAMEPLAYATTRIBUTE_VALUE_GETTER(Shield)
    GAMEPLAYATTRIBUTE_PROPERTY_GETTER(UEGAttributeSet,DamageMultiplier)
    GAMEPLAYATTRIBUTE_VALUE_GETTER(DamageMultiplier)
    GAMEPLAYATTRIBUTE_PROPERTY_GETTER(UEGAttributeSet,HealingMultiplier)
    GAMEPLAYATTRIBUTE_VALUE_GETTER(HealingMultiplier)
    GAMEPLAYATTRIBUTE_PROPERTY_GETTER(UEGAttributeSet,ShieldMultiplier)
    GAMEPLAYATTRIBUTE_VALUE_GETTER(ShieldMultiplier)
    GAMEPLAYATTRIBUTE_PROPERTY_GETTER(UEGAttributeSet,SkillMultiplier)
    GAMEPLAYATTRIBUTE_VALUE_GETTER(SkillMultiplier)
    GAMEPLAYATTRIBUTE_PROPERTY_GETTER(UEGAttributeSet,DamageReduction)
    GAMEPLAYATTRIBUTE_VALUE_GETTER(DamageReduction)
    GAMEPLAYATTRIBUTE_PROPERTY_GETTER(UEGAttributeSet,ShieldDamageMultiplier)
    GAMEPLAYATTRIBUTE_VALUE_GETTER(ShieldDamageMultiplier)
    GAMEPLAYATTRIBUTE_PROPERTY_GETTER(UEGAttributeSet,IncomingDamage)
    GAMEPLAYATTRIBUTE_VALUE_GETTER(IncomingDamage)
    GAMEPLAYATTRIBUTE_PROPERTY_GETTER(UEGAttributeSet,IncomingHealing)
    GAMEPLAYATTRIBUTE_VALUE_GETTER(IncomingHealing)
    GAMEPLAYATTRIBUTE_PROPERTY_GETTER(UEGAttributeSet,IncomingTrueDamage)
    GAMEPLAYATTRIBUTE_VALUE_GETTER(IncomingTrueDamage)
private:
    void ClampAttribute(const FGameplayAttribute& Attribute,float& Value) const;
    void ResolveDamage(AEGChessUnit& Source,AEGChessUnit& Target,FEGDamageEvaluation& Hit,float Amount,bool bExecution);
    float ConsumeShields(float Amount,FEGDamageEvaluation& Hit);
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="Combat",meta=(AllowPrivateAccess="true"))
    FGameplayAttributeData MaxHealth;
    GAMEPLAYATTRIBUTE_VALUE_SETTER(MaxHealth)

    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="Combat",meta=(AllowPrivateAccess="true"))
    FGameplayAttributeData MaxMana;
    GAMEPLAYATTRIBUTE_VALUE_SETTER(MaxMana)

    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="Combat",meta=(AllowPrivateAccess="true"))
    FGameplayAttributeData AttackPower;
    GAMEPLAYATTRIBUTE_VALUE_SETTER(AttackPower)

    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="Combat",meta=(AllowPrivateAccess="true"))
    FGameplayAttributeData AttackSpeed;
    GAMEPLAYATTRIBUTE_VALUE_SETTER(AttackSpeed)

    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="Combat",meta=(AllowPrivateAccess="true"))
    FGameplayAttributeData Defense;
    GAMEPLAYATTRIBUTE_VALUE_SETTER(Defense)

    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="Combat",meta=(AllowPrivateAccess="true"))
    FGameplayAttributeData AttackRange;
    GAMEPLAYATTRIBUTE_VALUE_SETTER(AttackRange)

    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="Combat",meta=(AllowPrivateAccess="true"))
    FGameplayAttributeData MoveSpeed;
    GAMEPLAYATTRIBUTE_VALUE_SETTER(MoveSpeed)

    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="Combat",meta=(AllowPrivateAccess="true"))
    FGameplayAttributeData ManaOnHit;
    GAMEPLAYATTRIBUTE_VALUE_SETTER(ManaOnHit)

    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="Combat",meta=(AllowPrivateAccess="true"))
    FGameplayAttributeData ManaOnDamage;
    GAMEPLAYATTRIBUTE_VALUE_SETTER(ManaOnDamage)

    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="Combat",meta=(AllowPrivateAccess="true"))
    FGameplayAttributeData Health;
    GAMEPLAYATTRIBUTE_VALUE_SETTER(Health)

    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="Combat",meta=(AllowPrivateAccess="true"))
    FGameplayAttributeData Mana;
    GAMEPLAYATTRIBUTE_VALUE_SETTER(Mana)

    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="Combat",meta=(AllowPrivateAccess="true"))
    FGameplayAttributeData Shield;
    GAMEPLAYATTRIBUTE_VALUE_SETTER(Shield)

    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="Combat",meta=(AllowPrivateAccess="true"))
    FGameplayAttributeData DamageMultiplier;
    GAMEPLAYATTRIBUTE_VALUE_SETTER(DamageMultiplier)

    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="Combat",meta=(AllowPrivateAccess="true"))
    FGameplayAttributeData HealingMultiplier;
    GAMEPLAYATTRIBUTE_VALUE_SETTER(HealingMultiplier)

    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="Combat",meta=(AllowPrivateAccess="true"))
    FGameplayAttributeData ShieldMultiplier;
    GAMEPLAYATTRIBUTE_VALUE_SETTER(ShieldMultiplier)

    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="Combat",meta=(AllowPrivateAccess="true"))
    FGameplayAttributeData SkillMultiplier;
    GAMEPLAYATTRIBUTE_VALUE_SETTER(SkillMultiplier)

    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="Combat",meta=(AllowPrivateAccess="true"))
    FGameplayAttributeData DamageReduction;
    GAMEPLAYATTRIBUTE_VALUE_SETTER(DamageReduction)

    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="Combat",meta=(AllowPrivateAccess="true"))
    FGameplayAttributeData ShieldDamageMultiplier;
    GAMEPLAYATTRIBUTE_VALUE_SETTER(ShieldDamageMultiplier)

    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="Combat",meta=(AllowPrivateAccess="true"))
    FGameplayAttributeData IncomingDamage;
    GAMEPLAYATTRIBUTE_VALUE_SETTER(IncomingDamage)

    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="Combat",meta=(AllowPrivateAccess="true"))
    FGameplayAttributeData IncomingHealing;
    GAMEPLAYATTRIBUTE_VALUE_SETTER(IncomingHealing)

    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="Combat",meta=(AllowPrivateAccess="true"))
    FGameplayAttributeData IncomingTrueDamage;
    GAMEPLAYATTRIBUTE_VALUE_SETTER(IncomingTrueDamage)
};
