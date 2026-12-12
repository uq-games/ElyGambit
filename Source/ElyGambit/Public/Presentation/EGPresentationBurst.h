#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "EGPresentationBurst.generated.h"
class UStaticMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UNiagaraComponent;
class UNiagaraSystem;

/** Short-lived cosmetic only; never participates in collision, occupancy or damage. */
UCLASS()
class ELYGAMBIT_API AEGPresentationBurst : public AActor
{
 GENERATED_BODY()
public:
 AEGPresentationBurst();
 FGuid GetRoundId() const { return RoundId; }
 UNiagaraSystem* GetContactSystem() const { return ContactSystem.Get(); }
 static AEGPresentationBurst* SpawnImpact(UWorld* World, FVector Position, float Scale, FGuid Round,
  UNiagaraSystem* OverrideSystem = nullptr);
 static AEGPresentationBurst* SpawnArea(UWorld* World, FVector Position, float Radius, FGuid Round,
  UNiagaraSystem* OverrideSystem=nullptr);
 static AEGPresentationBurst* SpawnContact(UWorld* World, FVector Position, FGuid Round);
 static AEGPresentationBurst* SpawnPlacement(UWorld* World, FVector Position, float Scale=1.f);
 static AEGPresentationBurst* SpawnMerge(UWorld* World, FVector Position);
private:
 static AEGPresentationBurst* SpawnSystem(UWorld* World, FVector Position, UNiagaraSystem* System,
  float Scale, float Lifetime, FGuid Round);

 UPROPERTY(VisibleAnywhere) TObjectPtr<UNiagaraComponent> Effect;
 UPROPERTY() TObjectPtr<UNiagaraSystem> ImpactSystem;
 UPROPERTY() TObjectPtr<UNiagaraSystem> AreaSystem;
 UPROPERTY() TObjectPtr<UNiagaraSystem> ContactSystem;
 UPROPERTY() TObjectPtr<UNiagaraSystem> PlacementSystem;
 UPROPERTY() TObjectPtr<UNiagaraSystem> MergeSystem;
 FGuid RoundId;
};

/**
 * Flat ground ring used for the ultimate descent telegraph and the impact
 * shockwave. Purely cosmetic: no collision, no damage, self-destroying.
 */
UCLASS()
class ELYGAMBIT_API AEGDescentRing : public AActor
{
 GENERATED_BODY()
public:
 AEGDescentRing();
 virtual void Tick(float DeltaSeconds) override;
 /** Growing/pulsing warning ring at a fixed landing point for Duration seconds. */
 static AEGDescentRing* SpawnTelegraph(UWorld* World,FVector Position,UMaterialInterface* Material,float Radius,float Duration);
 /** The flight owns destruction and drives the warning material's normalized progress. */
 static AEGDescentRing* SpawnTrackedTelegraph(UWorld* World,FVector Position,UMaterialInterface* Material,float Radius);
 void SetWarningProgress(float Progress);
 /** One-shot expanding ground shockwave. */
 static AEGDescentRing* SpawnShockwave(UWorld* World,FVector Position,UMaterialInterface* Material,float Radius,float Duration=.45f);
 void SetTint(const FLinearColor& Color);
private:
 UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Outer;
 UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Inner;
 UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> ProgressMaterial;
 float Age=0.f;
 float Duration=1.f;
 float Radius=1.f;
 bool bShockwave=false;
};
