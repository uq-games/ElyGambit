#pragma once
#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameFramework/Actor.h"
#include "Presentation/EGSourceEffect.h"
#include "EGVillVFXsLayer.generated.h"
class UNiagaraSystem;
class UNiagaraComponent;
class UEGSourceEffectDefinition;
class UEGSourcePreviewDefinition;

USTRUCT(BlueprintType)
struct FEGVillVFXsRendererSettings
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere,BlueprintReadOnly) int32 RenderMode=0;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) float LengthScale=1.f;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) float VelocityScale=0.f;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) FVector Pivot=FVector::ZeroVector;
};
UCLASS(BlueprintType)
class ELYGAMBIT_API UEGVillVFXsSampleDefinition : public UEGSourceEffectDefinition
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere,BlueprintReadOnly) TArray<FEGVillVFXsRendererSettings> SourceRenderers;
};

UENUM(BlueprintType)
enum class EEGVillVFXsAnchor : uint8 { Muzzle, Projectile, Target };

/** Isolated source-effect playback. No combat ability, hit or replication state. */
USTRUCT(BlueprintType)
struct FEGVillVFXsLayer
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere,BlueprintReadWrite) TObjectPtr<UNiagaraSystem> System;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) TObjectPtr<UEGSourceEffectDefinition> Samples;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) EEGVillVFXsAnchor Anchor=EEGVillVFXsAnchor::Muzzle;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) float StartTime=0.f;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) float FlightDuration=.3f;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) float EffectScale=1.f;
    /** Native Niagara simulation, independent from sampled source-frame playback. */
    UPROPERTY(EditAnywhere,BlueprintReadWrite) bool bNativeSimulation=false;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,meta=(ClampMin="0.01")) float NativeDuration=1.f;
};
