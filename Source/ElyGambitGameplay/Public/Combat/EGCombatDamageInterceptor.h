#pragma once

#include "CoreMinimal.h"
#include "Combat/EGCombatResolution.h"
#include "UObject/Interface.h"
#include "EGCombatDamageInterceptor.generated.h"

UINTERFACE(MinimalAPI,meta=(CannotImplementInterfaceInBlueprint))
class UEGCombatDamageInterceptor : public UInterface
{
    GENERATED_BODY()
};

/** Callbacks run on the game thread in stable priority order. Register once per ability activation. */
class ELYGAMBITGAMEPLAY_API IEGCombatDamageInterceptor
{
    GENERATED_BODY()
public:
    virtual void ModifyDamage(AEGChessUnit& Source,AEGChessUnit& Target,FEGDamageEvaluation& Hit) {}
    virtual void InterceptDamage(AEGChessUnit& Source,AEGChessUnit& Target,FEGDamageEvaluation& Hit) {}
    virtual void AfterDamage(AEGChessUnit& Source,AEGChessUnit& Target,const FEGCombatResolution& Receipt) {}
};

enum class EEGDamageScope : uint8 { Any, Outgoing, Incoming };

struct ELYGAMBITGAMEPLAY_API FEGDamageListener
{
    uint64 Ticket=0;
    int32 Priority=0;
    TWeakObjectPtr<UObject> Object;
    TWeakObjectPtr<AEGChessUnit> Owner;
    EEGDamageScope Scope=EEGDamageScope::Any;
    FGameplayTag Filter;
};

/** Removal during nested damage is immediate. New listeners start with the next traversal. */
class ELYGAMBITGAMEPLAY_API FEGDamagePipeline
{
public:
    uint64 Register(UObject& Listener,int32 Priority,AEGChessUnit& Owner,EEGDamageScope Scope=EEGDamageScope::Any,
        FGameplayTag Filter={});
    void Remove(uint64 Ticket);
    void RemoveOwner(AEGChessUnit& Owner);
    void Reset();
    int32 Num() const { return Listeners.Num(); }
    void Visit(AEGChessUnit& Source,AEGChessUnit& Target,FGameplayTag Cause,
        TFunctionRef<void(IEGCombatDamageInterceptor&)> Visit);
private:
    uint64 Sequence=0;
    TArray<FEGDamageListener> Listeners;
};
