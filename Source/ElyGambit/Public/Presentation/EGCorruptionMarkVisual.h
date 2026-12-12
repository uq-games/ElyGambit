#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "UObject/SoftObjectPath.h"
#include "EGCorruptionMarkVisual.generated.h"

class AEGChessUnit;
class UEGBattleContextComponent;
class UMaterialBillboardComponent;
class UMaterialInstanceDynamic;
class UNiagaraSystem;

/** Board-facing count of the resolved marks on one target. */
UCLASS(NotBlueprintable)
class ELYGAMBIT_API AEGCorruptionMarkVisual : public AActor
{
 GENERATED_BODY()
public:
 AEGCorruptionMarkVisual();
 static AEGCorruptionMarkVisual* Spawn(AEGChessUnit& Source, AEGChessUnit& Target, UEGBattleContextComponent& Battle, FGuid Round);
 static TArray<FSoftObjectPath> GetPreloadPaths();
 static UNiagaraSystem* LoadDetonationSystem();
 void SetStacks(int32 Stacks, int32 Threshold);
 virtual void Tick(float DeltaSeconds) override;

private:
 void UpdateAnchor();
 UPROPERTY(Transient) TObjectPtr<UMaterialBillboardComponent> Counter;
 UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> CounterMaterial;
 UPROPERTY(Transient) TWeakObjectPtr<AEGChessUnit> TrackedTarget;
 UPROPERTY(Transient) TWeakObjectPtr<UEGBattleContextComponent> BattleContext;
 FGuid RoundId;
};
