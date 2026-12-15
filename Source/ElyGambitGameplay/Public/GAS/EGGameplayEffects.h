#pragma once

#include "CoreMinimal.h"
#include "GameplayEffect.h"
#include "EGGameplayEffects.generated.h"

/** Permanent definitions live on CDOs. Per-cast data lives only in outgoing specs. */
UCLASS(Abstract)
class ELYGAMBITGAMEPLAY_API UGE_EGEffect : public UGameplayEffect
{
    GENERATED_BODY()
protected:
    void CallerModifier(const FGameplayAttribute& Attribute,EGameplayModOp::Type Op,FGameplayTag Key);
    void FixedModifier(const FGameplayAttribute& Attribute,EGameplayModOp::Type Op,float Value);
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGE_EGDamage : public UGE_EGEffect
{
    GENERATED_BODY()
public:
    UGE_EGDamage();
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGE_EGSacrifice final : public UGE_EGEffect
{
    GENERATED_BODY()
public:
    UGE_EGSacrifice();
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGE_EGHealing : public UGE_EGEffect
{
    GENERATED_BODY()
public:
    UGE_EGHealing();
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGE_EGMana : public UGE_EGEffect
{
    GENERATED_BODY()
public:
    UGE_EGMana();
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGE_EGUltimateCost : public UGE_EGEffect
{
    GENERATED_BODY()
public:
    UGE_EGUltimateCost();
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGE_EGUltimateRefund : public UGE_EGEffect
{
    GENERATED_BODY()
public:
    UGE_EGUltimateRefund();
};

/** Tag-only timed state or the base for a single, reversible attribute change. */
UCLASS()
class ELYGAMBITGAMEPLAY_API UGE_EGTimed : public UGE_EGEffect
{
    GENERATED_BODY()
public:
    UGE_EGTimed();
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGE_EGShield : public UGE_EGTimed
{
    GENERATED_BODY()
public:
    UGE_EGShield();
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGE_EGHaste : public UGE_EGTimed
{
    GENERATED_BODY()
public:
    UGE_EGHaste();
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGE_EGPower : public UGE_EGTimed
{
    GENERATED_BODY()
public:
    UGE_EGPower();
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGE_EGAttackDelta : public UGE_EGTimed
{
    GENERATED_BODY()
public:
    UGE_EGAttackDelta();
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGE_EGHealthBonus : public UGE_EGTimed
{
    GENERATED_BODY()
public:
    UGE_EGHealthBonus();
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGE_EGArmor : public UGE_EGTimed
{
    GENERATED_BODY()
public:
    UGE_EGArmor();
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGE_EGArmorScale : public UGE_EGTimed
{
    GENERATED_BODY()
public:
    UGE_EGArmorScale();
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGE_EGPowerScale : public UGE_EGTimed
{
    GENERATED_BODY()
public:
    UGE_EGPowerScale();
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGE_EGSkillScale : public UGE_EGTimed
{
    GENERATED_BODY()
public:
    UGE_EGSkillScale();
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGE_EGShieldScale : public UGE_EGTimed
{
    GENERATED_BODY()
public:
    UGE_EGShieldScale();
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGE_EGHealScale : public UGE_EGTimed
{
    GENERATED_BODY()
public:
    UGE_EGHealScale();
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGE_EGGuard : public UGE_EGTimed
{
    GENERATED_BODY()
public:
    UGE_EGGuard();
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGE_EGBreakScale : public UGE_EGTimed
{
    GENERATED_BODY()
public:
    UGE_EGBreakScale();
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGE_EGStride : public UGE_EGTimed
{
    GENERATED_BODY()
public:
    UGE_EGStride();
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGE_EGReach : public UGE_EGTimed
{
    GENERATED_BODY()
public:
    UGE_EGReach();
};
