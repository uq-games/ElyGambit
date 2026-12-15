#pragma once

#include "CoreMinimal.h"
#include "GAS/EGGameplayAbility.h"
#include "GAS/EGGameplayEffects.h"
#include "EGRewardPassive.generated.h"

struct FEGSharedProc;

/** Combat grants never infer their identity from a class name or localised text. */
UCLASS(Abstract)
class ELYGAMBITGAMEPLAY_API UEGRewardPassive : public UEGPassiveAbility
{
    GENERATED_BODY()
protected:
    virtual void BeginPassive() final override;
    virtual void Open() {}
    void Signal(float Magnitude=1.f,AEGChessUnit* At=nullptr);
    void Bonus(TSubclassOf<UGE_EGTimed> Effect,FGameplayTag Tag,float Value,float Seconds=UGameplayEffect::INFINITE_DURATION);
    void Health(float Amount);
    void Mana(AEGChessUnit& Receiver,float Amount);
    void Splash(AEGChessUnit& Target,float Cells,float Scale,float Raw=0.f);
    FEGSharedProc& TeamProc();
    FEGRewardTotals& Totals();
    const UEGStigmataDataAsset* Data() const;
    FName Id;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGE_Reward_MaxHealth final : public UGE_EGTimed
{
    GENERATED_BODY()
public:
    UGE_Reward_MaxHealth();
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGE_Reward_Skill final : public UGE_EGTimed
{
    GENERATED_BODY()
public:
    UGE_Reward_Skill();
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Reward_LoveBeginning final : public UEGRewardPassive
{
    GENERATED_BODY()
    virtual void Open() override;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Reward_Flawless final : public UEGRewardPassive
{
    GENERATED_BODY()
    virtual void Open() override;
    virtual void ModifyDamage(AEGChessUnit& From,AEGChessUnit& To,FEGDamageEvaluation& Hit) override;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Reward_Form final : public UEGRewardPassive
{
    GENERATED_BODY()
    virtual void Open() override;
    virtual void ModifyDamage(AEGChessUnit& From,AEGChessUnit& To,FEGDamageEvaluation& Hit) override;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Reward_Infinity final : public UEGRewardPassive
{
    GENERATED_BODY()
    virtual void Open() override;
    virtual void ModifyDamage(AEGChessUnit& From,AEGChessUnit& To,FEGDamageEvaluation& Hit) override;
};

UCLASS()
class ELYGAMBITGAMEPLAY_API UGA_Reward_Unity final : public UEGRewardPassive
{
    GENERATED_BODY()
    virtual void Open() override;
    virtual void ModifyDamage(AEGChessUnit& From,AEGChessUnit& To,FEGDamageEvaluation& Hit) override;
};
