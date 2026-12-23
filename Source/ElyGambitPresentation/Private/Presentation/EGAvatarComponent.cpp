#include "Presentation/EGAvatarComponent.h"

#include "AbilitySystemComponent.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Board/EGChessUnit.h"
#include "Components/CapsuleComponent.h"
#include "Combat/EGBattleSubsystem.h"
#include "Components/SkeletalMeshComponent.h"
#include "EGGameplayTags.h"
#include "EGHeroDataAsset.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GAS/EGGameplayAbility.h"
#include "Presentation/AnimNotify_EGGameplayEvent.h"
#include "Presentation/EGAudioSubsystem.h"
#include "Presentation/EGAvatarRig.h"
#include "Presentation/EGCombatAnimInstance.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "NiagaraComponent.h"
#include "Abilities/GA_VillV.h"
#include "Sound/SoundConcurrency.h"

namespace
{
	FGameplayTagContainer AvatarEvents()
	{
		FGameplayTagContainer Events(EGTags::EventAnim);
		Events.AddTag(EGTags::EventDeviceFire);
		return Events;
	}
} // namespace

UEGAvatarComponent::UEGAvatarComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

UEGAvatarComponent* UEGAvatarComponent::Observe(AEGChessUnit& Owner)
{
	if (auto* Existing = Owner.FindComponentByClass<UEGAvatarComponent>())
	{
		return Existing;
	}
	auto* View = NewObject<UEGAvatarComponent>(&Owner, NAME_None, RF_Transient);
	Owner.AddInstanceComponent(View);
	View->Model = &Owner;
	View->Rig = MakeShared<FEGAvatarRig>();
	View->AddTickPrerequisiteComponent(Owner.GetMesh());
	View->RegisterComponent();
	Owner.OnChanged.AddUObject(View, &ThisClass::HandleChange);
	Owner.OnLeaving.AddUObject(View, &ThisClass::OnDepart);
	auto* ASC = Owner.GetAbilitySystemComponent();
	View->EventHandle = ASC->AddGameplayEventTagContainerDelegate(
		AvatarEvents(), FGameplayEventTagMulticastDelegate::FDelegate::CreateUObject(View, &ThisClass::OnAnimEvent));
	ASC->OnAbilityEnded.AddUObject(View, &ThisClass::OnEnded);
	if (auto* Battle = Owner.GetWorld()->GetSubsystem<UEGBattleSubsystem>())
	{
		Battle->OnAction.AddUObject(View, &ThisClass::OnAction);
	}
	if (Owner.Spec().Definition)
	{
		View->Refresh();
	}
	return View;
}

void UEGAvatarComponent::OnDepart(AEGChessUnit& Owner)
{
	if (!Rig)
	{
		return;
	}
	Owner.OnChanged.RemoveAll(this);
	Owner.OnLeaving.RemoveAll(this);
	auto* ASC = Owner.GetAbilitySystemComponent();
	if (EventHandle.IsValid())
	{
		ASC->RemoveGameplayEventTagContainerDelegate(AvatarEvents(), EventHandle);
	}
	ASC->OnAbilityEnded.RemoveAll(this);
	if (auto* Battle = Owner.GetWorld()->GetSubsystem<UEGBattleSubsystem>())
	{
		Battle->OnAction.RemoveAll(this);
	}
	EventHandle.Reset();
	ClearFeedback(*Owner.GetMesh());
	Rig->Release();
	Rig.Reset();
	Definition = nullptr;
	Entrance = nullptr;
	Model.Reset();
}

void UEGAvatarComponent::EndPlay(EEndPlayReason::Type Reason)
{
	if (auto* Unit = Model.Get())
	{
		OnDepart(*Unit);
	}
	Super::EndPlay(Reason);
}

UEGAudioSubsystem* UEGAvatarComponent::Sound() const
{
	auto* Game = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	return Game ? Game->GetSubsystem<UEGAudioSubsystem>() : nullptr;
}

void UEGAvatarComponent::HandleChange(AEGChessUnit& Actor)
{
	Refresh();
}

bool UEGAvatarComponent::Ready() const
{
	return Rig.IsValid() && Definition && Model.IsValid() && Definition == Model->Spec().Definition &&
		   IsValid(Cast<UEGCombatAnimInstance>(Model->GetMesh()->GetAnimInstance()));
}

int32 UEGAvatarComponent::VisibleParts() const
{
	return Rig ? Rig->NumVisibleParts() : 0;
}

void UEGAvatarComponent::BoardCue(FGameplayTag Cue)
{
	auto* Unit = Model.Get();
	if (!Unit || !Cue.IsValid())
	{
		return;
	}
	FGameplayCueParameters Params;
	Params.Instigator = Unit;
	Params.EffectCauser = Unit;
	Params.SourceObject = Definition;
	Params.Location = Unit->GroundPosition();
	Params.RawMagnitude = Definition->PresentationProfile.BoardModelScale;
	Unit->GetAbilitySystemComponent()->ExecuteGameplayCue(Cue, Params);
}

bool UEGAvatarComponent::Refresh()
{
	auto* Unit = Model.Get();
	if (!Unit || !Rig || !Unit->Spec().Definition || Unit->IsActorBeingDestroyed())
	{
		return false;
	}
	const auto& Profile = Unit->Spec().Definition->PresentationProfile;
	auto* Body = Unit->GetMesh();
	const bool bFormChanged = Definition != Unit->Spec().Definition;
	const bool bMoved = Cell != Unit->Spec().Cell;
	const bool bUpgraded = Level > 0 && Unit->Spec().Level > Level;
	const bool bTransition = PreviousMode != Unit->Mode();
	const bool bEnter = bFormChanged || Level == 0;
	if (!Ready())
	{
		ClearFeedback(*Body);
		if (!Profile.Mesh.IsValid() || !Profile.AnimationClass.IsValid())
		{
			return false;
		}
		if (Definition)
		{
			for (FName Bone : Definition->PresentationProfile.HiddenPresentationBones)
			{
				if (Body->GetBoneIndex(Bone) != INDEX_NONE)
				{
					Body->UnHideBoneByName(Bone);
				}
			}
		}
		Definition = nullptr;
		RestZ = -Unit->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() +
				Profile.PresentationGroundOffset * Profile.BoardModelScale;
		Body->SetRelativeTransform(FTransform(Profile.PresentationRotation, FVector(0., 0., RestZ),
											  Profile.MeshScale * Profile.BoardModelScale));
		if (!Rig->Bind(*Body, *Unit->Spec().Definition, this))
		{
			return false;
		}
		Definition = Unit->Spec().Definition;
		Unit->GetAbilitySystemComponent()->RefreshAbilityActorInfo();
	}
	auto* Anim = CastChecked<UEGCombatAnimInstance>(Body->GetAnimInstance());
	if (bTransition || bEnter)
	{
		ClearFeedback(*Body);
		if (Entrance)
		{
			Anim->Montage_Stop(.05f, Entrance);
		}
		Entrance = nullptr;
		if (!Unit->IsEliminated())
		{
			Anim->Configure(*Definition);
		}
	}
	const bool bDead = Unit->IsEliminated();
	if (!bDead || !bWasDead)
	{
		DeathElapsed = 0.f;
	}
	if (Unit->Mode() == EEGUnitMode::Preparation)
	{
		if (bUpgraded)
		{
			BoardCue(EGTags::GameplayCueBoardMerge);
		}
		else if (bMoved || bEnter)
		{
			BoardCue(EGTags::GameplayCueBoardDeploy);
		}
		if (bEnter && !bUpgraded)
		{
			if (auto* Clip = Profile.Entrance.Get())
			{
				Entrance = Anim->PlaySlotAnimationAsDynamicMontage(Clip, TEXT("DefaultSlot"), .05f, .15f);
			}
			if (auto* Audio = Sound(); Audio && Profile.PreparationEntranceVoice.IsValid())
			{
				Audio->Play(TEXT("Entrance"), Profile.PreparationEntranceVoice.Get(), EEGAudioBus::Voice, .6f, Unit);
			}
		}
	}
	else if (Unit->IsFighting())
	{
		if (bEnter || bTransition)
		{
			BoardCue(EGTags::GameplayCueBoardSpawn);
		}
	}
	PreviousMode = Unit->Mode();
	Cell = Unit->Spec().Cell;
	Level = Unit->Spec().Level;
	bWasDead = bDead;
	UpdateParts(0.f);
	return true;
}

void UEGAvatarComponent::ClearFeedback(USkeletalMeshComponent& Body)
{
	if (Veil && Body.GetOverlayMaterial() == Veil)
	{
		Body.SetOverlayMaterial(nullptr);
	}
	if (bFading)
	{
		Body.SetScalarParameterValueOnMaterials(TEXT("Opacity"), 1.f);
		Body.SetScalarParameterValueOnMaterials(TEXT("InkAlpha"), 1.f);
	}
	for (const auto& Trail : Trails)
	{
		if (auto* Effect = Trail.Effect.Get()) Effect->DestroyComponent();
	}
	Trails.Reset();
	Veil = nullptr;
	bFading = bBright = false;
	Glide = Pulse = TrailDelay = 0.f;
}

void UEGAvatarComponent::React(bool bHeavy)
{
	if (!Ready() || Model->IsEliminated())
	{
		return;
	}
	auto* Body = Model->GetMesh();
	CastChecked<UEGCombatAnimInstance>(Body->GetAnimInstance())->React();
	if (Pulse <= 0.f || (bHeavy && !bBright))
	{
		Pulse = .10f;
		bBright = bHeavy;
	}
	if (bHeavy && !Body->GetOverlayMaterial())
	{
		if (!Veil && Definition->PresentationProfile.HitVeil.IsValid())
		{
			Veil = UMaterialInstanceDynamic::Create(Definition->PresentationProfile.HitVeil.Get(), this);
		}
		if (Veil)
		{
			Veil->SetScalarParameterValue(TEXT("HitFlash"), .36f);
			Body->SetOverlayMaterial(Veil);
		}
	}
}

void UEGAvatarComponent::UpdateFeedback(float Seconds, AEGChessUnit& Unit)
{
	auto* Body = Unit.GetMesh();
	const auto& Profile = Definition->PresentationProfile;
	const bool bAlive = !Unit.IsEliminated();
	const bool bGliding = bAlive && Unit.IsFighting() && Profile.GlidePitch != 0.f && Unit.Motion().Size2D() > 1.f;
	Glide = FMath::Lerp(Glide, bGliding ? 1.f : 0.f, 1.f - FMath::Exp(-13.f * Seconds));
	// The same system can be authored as a persistent field. Bound its detached glints
	// independently, even if that system never reports OnSystemFinished.
	for (int32 I = Trails.Num() - 1; I >= 0; --I)
	{
		auto* Effect = Trails[I].Effect.Get();
		if (!Effect || (Trails[I].Age += Seconds) >= .76f || !bAlive)
		{
			if (Effect) Effect->DestroyComponent();
			Trails.RemoveAtSwap(I);
		}
	}
	TrailDelay = FMath::Max(0.f, TrailDelay - Seconds);
	if (bGliding && TrailDelay <= 0.f && FApp::CanEverRender())
	{
		TrailDelay = .20f;
		if (const auto* Path = Profile.Effects.Find(TEXT("Glide")))
		{
			if (auto* Trail = Cast<UNiagaraSystem>(Path->Get()))
			{
				if (auto* Star = UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), Trail,
					Unit.GroundPosition() + FVector(0, 0, 24), Unit.GetActorRotation(), FVector(.38), true, true))
				{
					Trails.Add(FTrail{Star, 0.f});
				}
			}
		}
	}
	Pulse = bAlive ? FMath::Max(0.f, Pulse - Seconds) : 0.f;
	const float P = Pulse * 10.f;
	if (Veil && Body->GetOverlayMaterial() == Veil)
	{
		Veil->SetScalarParameterValue(TEXT("HitFlash"), .36f * P * P);
		if (Pulse <= 0.f)
		{
			Body->SetOverlayMaterial(nullptr);
		}
	}
	const float Scale = 1.f + (bBright ? .037f : .012f) * P * FMath::Sin(P * 2.f * PI);
	const float Lift = bAlive ? (Profile.HoverHeight + Profile.HoverAmplitude *
		FMath::Sin(2.f * PI * Profile.HoverFrequency * MotionTime) + Glide * Profile.GlideLift) : 0.f;
	FVector Position(0., 0., RestZ + Lift * Profile.BoardModelScale);
	FRotator Lean(-Glide * Profile.GlidePitch, 0., 0.);
	const FVector DisplayScale = Profile.MeshScale * Profile.BoardModelScale * Scale;
	if (bAlive && Unit.IsFighting())
	{
		const auto* Motion = FEGAvatarRig::Find(Profile, EEGAvatarPose::Idle, nullptr, Unit.GetAbilitySystemComponent());
		if (Motion && Motion->RequiredState.IsValid())
		{
			// Ride() faces the travel direction, while the emplacement can slew separately.
			// Resolve the seat in the hull's frame without moving either gameplay actor.
			FRotator Carrier = FRotator::ZeroRotator;
			if (Unit.GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateRider))
			{
				const auto* Pilot = UGA_VillV_Pilot::Get(Unit);
				if (const auto* Device = Pilot ? Pilot->Mount() : nullptr)
				{
					Carrier.Yaw = FRotator::NormalizeAxis(Device->GetActorRotation().Yaw - Unit.GetActorRotation().Yaw);
					// Recoil is baked into the chassis's virtual rider. Sample the previous evaluated
					// poses and limit correction while a new stance is blending in.
					const FName Pivot = Motion->StancePivot;
					if (!Pivot.IsNone() && Device->GetMesh()->DoesSocketExist(Pivot) && Body->DoesSocketExist(Pivot))
					{
						const FVector Seat = Unit.GetActorTransform().InverseTransformPosition(
							Device->GetMesh()->GetSocketLocation(Pivot));
						const FVector Hip = Body->GetSocketTransform(Pivot, RTS_Component).GetLocation();
						const FRotator Facing(0., Carrier.Yaw + Motion->StanceYaw, 0.);
						const auto PivotPose = FTransform(Facing.Quaternion() * Profile.PresentationRotation.Quaternion(),
														 Position, DisplayScale);
						Position += (Seat - PivotPose.TransformPosition(Hip)).GetClampedToMaxSize(36.);
					}
				}
			}
			Position += Carrier.RotateVector(Motion->StanceTranslation);
			Lean.Yaw = Carrier.Yaw + Motion->StanceYaw;
		}
	}
	const FTransform Desired(Lean.Quaternion() * Profile.PresentationRotation.Quaternion(), Position,
							 DisplayScale);
	if (!Body->GetRelativeTransform().Equals(Desired))
	{
		Body->SetRelativeTransform(Desired);
	}
}

void UEGAvatarComponent::OnAnimEvent(FGameplayTag Event, const FGameplayEventData* Data)
{
	if (!Data || !Ready() || Data->Instigator.Get() != Model.Get())
	{
		return;
	}
	auto* Unit = Model.Get();
	auto* ASC = Unit->GetAbilitySystemComponent();
	if (Event == EGTags::EventDeviceFire)
	{
		auto* Clip = Definition->PresentationProfile.AttackAnimation.Get();
		auto* Graph = Unit->GetMesh()->GetAnimInstance();
		if (Graph && Clip && Unit->IsFighting())
		{
			Graph->PlaySlotAnimationAsDynamicMontage(Clip, TEXT("DefaultSlot"), .035f, .08f);
		}
		return;
	}
	auto* CastAction = Cast<UEGGameplayAbility>(ASC->GetAnimatingAbility());
	if (!CastAction || !CastAction->ActiveClip() || CastAction->ActiveClip() != Data->OptionalObject.Get())
	{
		return;
	}
	auto* Marker = Cast<UAnimNotify_EGGameplayEvent>(Data->OptionalObject2.Get());
	if (!Marker)
	{
		return;
	}
	const auto& Profile = Definition->PresentationProfile;
	if (Event == EGTags::EventAnimTrail)
	{
		BoardCue(Profile.AccentCue);
	}
	auto* Audio = Sound();
	if (!Audio)
	{
		return;
	}
	const bool bSkill = CastAction->IsUltimate();
	if (Marker->AudioNode.IsNone())
	{
		return;
	}
	int32 Index = Profile.AttackSequence.IndexOfByPredicate(
		[CastAction](const auto& Source) { return Source.Montage.Get() == CastAction->ActiveClip(); });
	if (Index == INDEX_NONE)
	{
		Index = CastAction->Stroke();
	}
	for (const auto& Entry : Profile.AudioEvents)
	{
		if (Entry.bOnRelease || Entry.bUltimate != bSkill || Entry.Node != Marker->AudioNode ||
			(Entry.AttackIndex != INDEX_NONE && Entry.AttackIndex != Index))
		{
			continue;
		}
		const auto* Focus = CastAction->Target();
		Audio->PlayAction(*Unit, Entry, Entry.bAtTarget && Focus ? Focus->GroundPosition() : Unit->GroundPosition());
	}
}

void UEGAvatarComponent::OnAction(AEGChessUnit& Owner, FGameplayTag Action)
{
	if (&Owner != Model.Get() || !Ready())
	{
		return;
	}
	auto* Audio = Sound();
	const auto* CastAction = Cast<UEGGameplayAbility>(Owner.GetAbilitySystemComponent()->GetAnimatingAbility());
	if (!Audio || !CastAction || CastAction->Action() != Action)
	{
		return;
	}
	const auto& Profile = Definition->PresentationProfile;
	const bool bSkill = CastAction->IsUltimate();
	if (!Profile.bUseEventAudio || Profile.AudioEvents.IsEmpty())
	{
		Audio->Play(bSkill ? TEXT("Skill") : TEXT("Attack"),
					bSkill ? Profile.SkillSound.Get() : Profile.AttackSound.Get(), EEGAudioBus::Effects,
					Profile.CombatAudioVolume, &Owner, true, Owner.GroundPosition(), Profile.AudioAttenuation.Get(),
					Profile.AudioConcurrency.Get());
		return;
	}
	for (const auto& Event : Profile.AudioEvents)
	{
		if (Event.bOnRelease && Event.bUltimate == bSkill &&
			(Event.AttackIndex < 0 || Event.AttackIndex == CastAction->Stroke()))
		{
			Audio->PlayAction(Owner, Event, Event.bAtTarget ? CastAction->AimPoint() : Owner.GroundPosition());
		}
	}
}

void UEGAvatarComponent::OnEnded(const FAbilityEndedData& End)
{
	if (End.bWasCancelled && Model.IsValid() && Cast<UEGGameplayAbility>(End.AbilityThatEnded))
	{
		if (auto* Audio = Sound())
		{
			Audio->Cancel(*Model.Get());
		}
	}
}

void UEGAvatarComponent::UpdateParts(float Seconds)
{
	if (!Ready())
	{
		return;
	}
	auto* Unit = Model.Get();
	auto* Body = Unit->GetMesh();
	auto* Anim = CastChecked<UEGCombatAnimInstance>(Body->GetAnimInstance());
	const auto& Profile = Definition->PresentationProfile;
	auto* ASC = Unit->GetAbilitySystemComponent();
	MotionTime += Seconds;
	if (Unit->IsEliminated())
	{
		DeathElapsed += Seconds;
	}
	UpdateFeedback(Seconds, *Unit);
	float Position, Weight;
	auto* Montage = Anim->GetDominantActionMontage(Position, Weight);
	EEGAvatarPose Pose = EEGAvatarPose::Idle;
	if (Unit->IsEliminated())
	{
		Pose = EEGAvatarPose::Death;
	}
	else if (Montage)
	{
		Pose = Montage == Entrance ? EEGAvatarPose::Arrival : EEGAvatarPose::Action;
	}
	else if (Unit->Mode() == EEGUnitMode::Preparation)
	{
		Pose = EEGAvatarPose::Planning;
	}
	else if (Unit->Mode() == EEGUnitMode::Settlement)
	{
		Pose = EEGAvatarPose::Settlement;
	}
	else if (Anim->bHit)
	{
		Pose = EEGAvatarPose::Hit;
	}
	else if (Anim->bRun)
	{
		Pose = EEGAvatarPose::Run;
	}
	else if (Anim->bWalk)
	{
		Pose = EEGAvatarPose::Walk;
	}
	const auto* Motion = FEGAvatarRig::Find(Profile, Pose, Montage, ASC);
	if (!Motion)
	{
		Motion = FEGAvatarRig::Find(Profile, EEGAvatarPose::Idle, nullptr, ASC);
	}
	const bool bVisible =
		!Unit->IsEliminated() || Profile.DeathVisualHideDelay < 0 || DeathElapsed < Profile.DeathVisualHideDelay;
	Rig->Evaluate(Motion, Pose == EEGAvatarPose::Action || Pose == EEGAvatarPose::Arrival ? Position : Anim->PassiveTime, bVisible);
	// Evaluate may replace every slot when switching from movement to the death track.
	// Apply dissolution to the final material instances, including the first death frame.
	const bool bAlive = !Unit->IsEliminated();
	if (Profile.bFadeOnDeath && (!bAlive || bFading))
	{
		const float Opacity = bAlive ? 1.f : 1.f - FMath::SmoothStep(.015f, .765f, DeathElapsed);
		Body->SetScalarParameterValueOnMaterials(TEXT("Opacity"), Opacity);
		Body->SetScalarParameterValueOnMaterials(TEXT("InkAlpha"), Opacity * Opacity);
		bFading = !bAlive;
	}
}

void UEGAvatarComponent::TickComponent(float Seconds, ELevelTick Type, FActorComponentTickFunction* Tick)
{
	Super::TickComponent(Seconds, Type, Tick);
	UpdateParts(Seconds);
}
