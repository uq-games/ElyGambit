#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "EGTeleportVisual.generated.h"

class UNiagaraComponent;

enum class EEGTeleportStyle : uint8
{
 OpeningHero,
 Enemy,
 Corruption
};

/** Short-lived entrance effect owned by the opening presentation. */
UCLASS()
class ELYGAMBIT_API AEGTeleportVisual : public AActor
{
 GENERATED_BODY()
public:
 AEGTeleportVisual();
 static TArray<FSoftObjectPath> GetPreloadPaths();
 void Initialize(EEGTeleportStyle Style,float Radius,float Duration=1.35f);
private:
 UPROPERTY(VisibleAnywhere) TObjectPtr<UNiagaraComponent> Arrival;
 UPROPERTY(VisibleAnywhere) TObjectPtr<UNiagaraComponent> Floor;
};
