#pragma once
#include "CoreMinimal.h"
#include "Features/IModularFeature.h"
#include "Features/IModularFeatures.h"
class USkeletalMesh;
class USkeletalMeshComponent;
class USkeleton;
class UAnimSequence;
class UAnimationAsset;
class UNiagaraSystem;

/** Optional editor implementation behind stable presentation reflection entry points.
 * Runtime animation and effects never require this provider to exist.
 */
class ELYGAMBIT_API IEGPresentationAuthoringService : public IModularFeature
{
public:
 static FName FeatureName() { return TEXT("EGPresentationAuthoringService"); }
 static IEGPresentationAuthoringService* Get()
 {
  auto& Features = IModularFeatures::Get();
  return Features.IsModularFeatureAvailable(FeatureName())
   ? &Features.GetModularFeature<IEGPresentationAuthoringService>(FeatureName()) : nullptr;
 }
 virtual ~IEGPresentationAuthoringService() = default;
 virtual void TickPreview(USkeletalMeshComponent* Mesh, float DeltaSeconds) = 0;
 virtual FString AuditMesh(USkeletalMesh* Mesh, bool bIncludeVertices) = 0;
 virtual bool AssignDerivedSkeleton(UObject* Asset, USkeleton* Skeleton) = 0;
 virtual bool CopyBoneAnimation(UAnimSequence* Source, UAnimSequence* Destination) = 0;
 virtual FString ValidateMotion(USkeletalMesh* Mesh, UAnimationAsset* Animation, int32 FPS) = 0;
 virtual FString AuditPrivateSystem(UNiagaraSystem* System) = 0;
 virtual bool GetPreviewView(FVector& Location, FRotator& Rotation) const = 0;
};
