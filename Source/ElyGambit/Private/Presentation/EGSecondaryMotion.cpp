#include "Presentation/EGSecondaryMotion.h"
#include "Presentation/EGPresentationAuthoringService.h"
#include "AnimNode_KawaiiPhysics.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/AnimationAsset.h"
#include "Animation/Skeleton.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "UObject/UnrealType.h"

void UEGSecondaryMotionAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
	bWasEnabled = bSecondaryMotionEnabled;
	PreviousStrengths = FVector(BreastStrength, GluteStrength, ClothingStrength);
	LastUpdateTime = -1.;
}

void UEGSecondaryMotionAnimInstance::ResetSecondaryMotion()
{
	ResetDynamics(ETeleportType::ResetPhysics);
}

void UEGSecondaryMotionAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	// NativeUpdate runs before parallel graph evaluation; never mutate nodes from an actor tick.
	const double Now = FPlatformTime::Seconds();
	const FVector Strengths(BreastStrength, GluteStrength, ClothingStrength);
	const bool bGroupToggled = (PreviousStrengths.X <= 0.) != (Strengths.X <= 0.)
		|| (PreviousStrengths.Y <= 0.) != (Strengths.Y <= 0.) || (PreviousStrengths.Z <= 0.) != (Strengths.Z <= 0.);
	if (bWasEnabled != bSecondaryMotionEnabled || bGroupToggled || DeltaSeconds > .1f || (LastUpdateTime >= 0. && Now - LastUpdateTime > .25))
		ResetSecondaryMotion();
	PreviousStrengths = Strengths;
	bWasEnabled = bSecondaryMotionEnabled;
	LastUpdateTime = Now;
	for (TFieldIterator<FStructProperty> It(GetClass()); It; ++It)
	{
		if (It->Struct != FAnimNode_KawaiiPhysics::StaticStruct()) continue;
		auto* Node = It->ContainerPtrToValuePtr<FAnimNode_KawaiiPhysics>(this);
		const FString Root = Node->RootBone.BoneName.ToString();
		const float Strength = Root.Contains(TEXT("Breast")) ? BreastStrength : Root.Contains(TEXT("EG_Glute")) ? GluteStrength : ClothingStrength;
		Node->Alpha = bSecondaryMotionEnabled && FMath::IsFinite(Strength) ? FMath::Clamp(Strength, 0.f, 1.f) : 0.f;
	}
}

bool UEGSecondaryMotionLibrary::SetSecondaryMotion(USkeletalMeshComponent* Mesh, bool bEnabled, float Breast, float Glute, float Clothing)
{
	auto* Instance = Mesh ? Cast<UEGSecondaryMotionAnimInstance>(Mesh->GetPostProcessInstance()) : nullptr;
	if (!Instance || !FMath::IsFinite(Breast) || !FMath::IsFinite(Glute) || !FMath::IsFinite(Clothing)) return false;
	Instance->bSecondaryMotionEnabled = bEnabled;
	Instance->BreastStrength = FMath::Clamp(Breast, 0.f, 1.f);
	Instance->GluteStrength = FMath::Clamp(Glute, 0.f, 1.f);
	Instance->ClothingStrength = FMath::Clamp(Clothing, 0.f, 1.f);
	return true;
}

void UEGSecondaryMotionLibrary::ResetSecondaryMotion(USkeletalMeshComponent* Mesh)
{
	if (auto* Instance = Mesh ? Cast<UEGSecondaryMotionAnimInstance>(Mesh->GetPostProcessInstance()) : nullptr)
		Instance->ResetSecondaryMotion();
}

void UEGSecondaryMotionLibrary::TickPreview(USkeletalMeshComponent* Mesh, float DeltaSeconds)
{
 auto* Service = IEGPresentationAuthoringService::Get();
 if (Service) Service->TickPreview(Mesh,DeltaSeconds);
}

FString UEGSecondaryMotionLibrary::AuditMesh(USkeletalMesh* Mesh, bool bIncludeVertices)
{
 auto* Service = IEGPresentationAuthoringService::Get();
 return Service ? Service->AuditMesh(Mesh,bIncludeVertices) : TEXT("{\"error\":\"editor_only\"}");
}

bool UEGSecondaryMotionLibrary::AssignDerivedSkeleton(UObject* Asset, USkeleton* Skeleton)
{
 auto* Service = IEGPresentationAuthoringService::Get();
 return Service ? Service->AssignDerivedSkeleton(Asset,Skeleton) : false;
}

bool UEGSecondaryMotionLibrary::CopyBoneAnimation(UAnimSequence* Source, UAnimSequence* Destination)
{
 auto* Service = IEGPresentationAuthoringService::Get();
 return Service ? Service->CopyBoneAnimation(Source,Destination) : false;
}

FString UEGSecondaryMotionLibrary::ValidateMotion(USkeletalMesh* Mesh, UAnimationAsset* Animation, int32 FPS)
{
 auto* Service = IEGPresentationAuthoringService::Get();
 return Service ? Service->ValidateMotion(Mesh,Animation,FPS) : TEXT("{\"error\":\"editor_only\"}");
}
