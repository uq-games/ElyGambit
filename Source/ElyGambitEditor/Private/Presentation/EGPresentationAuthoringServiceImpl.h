#pragma once
#include "Presentation/EGPresentationAuthoringService.h"

class FEGPresentationAuthoringService final : public IEGPresentationAuthoringService
{
public:
 void TickPreview(USkeletalMeshComponent* Mesh, float DeltaSeconds) override;
 FString AuditMesh(USkeletalMesh* Mesh, bool bIncludeVertices) override;
 bool AssignDerivedSkeleton(UObject* Asset, USkeleton* Skeleton) override;
 bool CopyBoneAnimation(UAnimSequence* Source, UAnimSequence* Destination) override;
 FString ValidateMotion(USkeletalMesh* Mesh, UAnimationAsset* Animation, int32 FPS) override;
 FString AuditPrivateSystem(UNiagaraSystem* System) override;
 bool GetPreviewView(FVector& Location, FRotator& Rotation) const override;
};
