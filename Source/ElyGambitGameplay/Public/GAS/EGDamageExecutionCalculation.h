#pragma once

#include "CoreMinimal.h"
#include "GameplayEffectExecutionCalculation.h"
#include "EGDamageExecutionCalculation.generated.h"

UCLASS()
class ELYGAMBITGAMEPLAY_API UEGDamageExecutionCalculation final : public UGameplayEffectExecutionCalculation
{
    GENERATED_BODY()
public:
    UEGDamageExecutionCalculation();
    virtual void Execute_Implementation(const FGameplayEffectCustomExecutionParameters& Params,
        FGameplayEffectCustomExecutionOutput& Output) const override;
};
