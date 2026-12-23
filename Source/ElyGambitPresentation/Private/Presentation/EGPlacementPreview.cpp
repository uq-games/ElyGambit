#include "Presentation/EGPresentationWorldSubsystem.h"

#include "Board/EGChessBoard.h"
#include "Board/EGChessUnit.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EGGameConfigDataAsset.h"
#include "EGHeroDataAsset.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Game/EGChessPlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Presentation/EGAvatarRig.h"
#include "Presentation/EGCombatAnimInstance.h"
#include "Run/EGRunDirectorSubsystem.h"

void UEGPresentationWorldSubsystem::SetPreviewController(AEGChessPlayerController* Player)
{
	if (PreviewController.Get() == Player && !PreviewController.IsStale())
	{
		return;
	}
	if (auto* Old = PreviewController.Get())
	{
		Old->OnDrag.RemoveAll(this);
	}
	ClearPreview();
	PreviewController = Player;
	if (Player)
	{
		Player->OnDrag.AddUObject(this, &ThisClass::PreviewDrop);
	}
}

void UEGPresentationWorldSubsystem::TickPreview(float DeltaSeconds)
{
	SetPreviewController(Cast<AEGChessPlayerController>(GetWorld()->GetFirstPlayerController()));
	if (MergeFocus.IsStale())
	{
		HighlightMerge(nullptr, false);
	}
	if (MergeRing.IsValid() && MergeLight.IsValid() && Grid.IsValid())
	{
		const double Pulse = .5 + .5 * FMath::Sin(GetWorld()->GetTimeSeconds() * 6.);
		const double Size = Grid->CellWidth * .01 * MergeSize * (.97 + .06 * Pulse);
		MergeRing->SetWorldScale3D(FVector(Size, Size, 1.));
		MergeRing->AddWorldRotation(FRotator(0., DeltaSeconds * 68., 0.));
		MergeLight->SetIntensity((6400.f + 4000.f * Pulse) * MergeSize);
	}
	if (auto* Ghost = PreviewActor.Get(); Ghost && !Ghost->IsHidden() && PreviewRig)
	{
		auto* Body = PreviewBody.Get();
		auto* Anim = Body ? Cast<UEGCombatAnimInstance>(Body->GetAnimInstance()) : nullptr;
		if (Anim && PreviewHero.IsValid())
		{
			PreviewRig->Evaluate(FEGAvatarRig::Find(PreviewHero->PresentationProfile, EEGAvatarPose::Idle),
								 Anim->PassiveTime);
		}
	}
}

AEGChessUnit* UEGPresentationWorldSubsystem::ActiveMerge() const
{
	return MergeFocus.Get();
}

void UEGPresentationWorldSubsystem::HighlightMerge(AEGChessUnit* Target, bool bNear)
{
	MergeSize = bNear ? 1.22f : 1.f;
	if (Target && MergeFocus.Get() == Target && MergeRing.IsValid() && MergeLight.IsValid())
	{
		return;
	}
	if (MergeLight.IsValid())
	{
		MergeLight->DestroyComponent();
	}
	if (MergeRing.IsValid())
	{
		MergeRing->DestroyComponent();
	}
	MergeRing.Reset();
	MergeLight.Reset();
	MergeFocus = Target;
	if (!Target)
	{
		return;
	}
	auto* Ring = NewObject<UStaticMeshComponent>(Target, NAME_None, RF_Transient);
	Ring->SetStaticMesh(EGGameData::Load<UStaticMesh>(TEXT("Plane")));
	Ring->SetCanEverAffectNavigation(false);
	Ring->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Ring->SetCastShadow(false);
	Ring->SetMaterial(0, EGGameData::Load<UMaterialInterface>(TEXT("MI_ChessPlacementRing")));
	Ring->SetWorldLocation(Target->GroundPosition() + FVector(0, 0, 12));
	Ring->SetTranslucentSortPriority(5);
	Ring->RegisterComponent();
	if (auto* Tint = Ring->CreateDynamicMaterialInstance(0))
	{
		Tint->SetVectorParameterValue(TEXT("Tint"), FLinearColor(4.f, 1.8f, .38f));
	}
	MergeRing = Ring;
	auto* Rim = NewObject<UPointLightComponent>(Target, NAME_None, RF_Transient);
	Rim->SetWorldLocation(Target->GroundPosition() + FVector(85, -85, 290));
	Rim->SetCastShadows(false);
	Rim->SetAttenuationRadius(390.f);
	Rim->SetLightColor(FLinearColor(1.f, .22f, .64f));
	Rim->SetIntensity(6800.f);
	Rim->RegisterComponent();
	MergeLight = Rim;
}

void UEGPresentationWorldSubsystem::ClearPreview()
{
	HighlightMerge(nullptr, false);
	ReleaseGhost();
}

void UEGPresentationWorldSubsystem::ReleaseGhost()
{
	if (PreviewRig)
	{
		PreviewRig->Release();
		PreviewRig.Reset();
	}
	if (auto* Actor = PreviewActor.Get())
	{
		Actor->Destroy();
	}
	PreviewActor.Reset();
	PreviewHero.Reset();
	PreviewBody.Reset();
}

void UEGPresentationWorldSubsystem::PreviewDrop(const FEGDragPreview* Preview)
{
	// Controller and economy have already resolved the pointer and the source.
	// No actor or inventory record is retained by the drag notification.
	if (!Preview || bClosed || !Grid.IsValid() || !PreviewController.IsValid() || !PreviewController->IsDragging() ||
		!Director || !Director->CanEditBoard())
	{
		ClearPreview();
		return;
	}
	if (Preview->IsMerge())
	{
		ReleaseGhost();
		HighlightMerge(Preview->MergeUnit.Get(), Preview->OverTarget());
		return;
	}

	HighlightMerge(nullptr, false);
	const auto* Hero = Preview->Hero.Get();
	if (!Hero || !Grid->IsCell(Preview->Intent.Cell))
	{
		if (auto* Actor = PreviewActor.Get())
		{
			Actor->SetActorHiddenInGame(true);
		}
		return;
	}
	ShowGhost(*Hero, Preview->Ground + Grid->GetActorUpVector() * 8.);
}

void UEGPresentationWorldSubsystem::ShowGhost(const UEGHeroDataAsset& Hero, FVector Ground)
{
	if (auto* Actor = PreviewActor.Get(); Actor && PreviewHero.Get() == &Hero && PreviewBody.IsValid() && PreviewRig)
	{
		Actor->SetActorHiddenInGame(false);
		Actor->SetActorLocation(Ground);
		return;
	}
	ReleaseGhost();
	// Transient visual only. Never spawn a unit, reserve occupancy or register an ASC.
	FActorSpawnParameters Spawn;
	Spawn.ObjectFlags |= RF_Transient;
	auto* Ghost = GetWorld()->SpawnActor<AActor>(Spawn);
	if (!Ghost)
	{
		return;
	}
	PreviewActor = Ghost;
	auto* Pivot = NewObject<USceneComponent>(Ghost, NAME_None, RF_Transient);
	Ghost->SetRootComponent(Pivot);
	Pivot->RegisterComponent();
	Ghost->SetActorLocationAndRotation(Ground, FRotator(0., 90., 0.));
	auto* Body = NewObject<USkeletalMeshComponent>(Ghost, NAME_None, RF_Transient);
	Body->SetupAttachment(Pivot);
	const auto& Profile = Hero.PresentationProfile;
	const double Height = (Profile.PresentationGroundOffset + Profile.HoverHeight) * Profile.BoardModelScale;
	Body->SetRelativeTransform(
		FTransform(Profile.PresentationRotation, FVector(0, 0, Height), Profile.MeshScale * Profile.BoardModelScale));
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetCanEverAffectNavigation(false);
	Body->RegisterComponent();
	PreviewHero = &Hero;
	PreviewBody = Body;
	PreviewRig = MakeShared<FEGAvatarRig>();
	if (!PreviewRig->Bind(*Body, Hero))
	{
		ReleaseGhost();
		return;
	}
	PreviewRig->Evaluate(FEGAvatarRig::Find(Profile, EEGAvatarPose::Idle), 0.f);
}
