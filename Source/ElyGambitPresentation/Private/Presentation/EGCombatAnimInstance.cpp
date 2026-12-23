#include "Presentation/EGCombatAnimInstance.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimMontage.h"
#include "Board/EGChessUnit.h"
#include "Components/SkeletalMeshComponent.h"
#include "EGGameplayTags.h"
#include "EGHeroDataAsset.h"
#include "Presentation/EGAvatarRig.h"

void UEGCombatAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
	RootMotionMode = ERootMotionMode::IgnoreRootMotion;
	if (auto* Unit = Cast<AEGChessUnit>(GetOwningActor());
		Unit && Unit->Spec().Definition && Unit->GetMesh() == GetSkelMeshComponent())
	{
		Configure(*Unit->Spec().Definition);
	}
}

void UEGCombatAnimInstance::NativeUninitializeAnimation()
{
	Definition = nullptr;
	IdleClip = WalkClip = RunClip = HitClip = DeathClip = PassiveClip = nullptr;
	Super::NativeUninitializeAnimation();
}

void UEGCombatAnimInstance::Configure(const UEGHeroDataAsset& Form)
{
	Definition = &Form;
	const auto& Rig = Form.PresentationProfile;
	IdleClip = Rig.IdleAnimation.Get();
	WalkClip = Rig.WalkAnimation.Get();
	RunClip = Rig.RunAnimation.Get();
	HitClip = Rig.HitAnimation.Get();
	DeathClip = Rig.DeathAnimation.Get();
	IdleTime = WalkTime = RunTime = HitTime = DeathTime = 0;
	ResetSourcePose();
}

UAnimMontage* UEGCombatAnimInstance::GetDominantActionMontage(float& OutPosition, float& OutWeight) const
{
	OutPosition = OutWeight = 0.f;
	UAnimMontage* Result = nullptr;
	// Newer instances win ties. An outgoing action can still drive the visible hands.
	for (const FAnimMontageInstance* Instance : MontageInstances)
	{
		if (!Instance || !Instance->Montage || (!Instance->IsActive() && Instance->GetWeight() <= .15f))
		{
			continue;
		}
		if (!Result || Instance->GetWeight() >= OutWeight)
		{
			Result = Instance->Montage;
			OutWeight = Instance->GetWeight();
			OutPosition = Instance->GetPosition();
		}
	}
	return Result;
}

void UEGCombatAnimInstance::React()
{
	// A pose supplied as the base form's fallback is not a reaction. Replaying it
	// after transformation would change the skeleton pose under the new equipment.
	if (HitClip && HitClip != IdleClip && Definition &&
		HitClip != Definition->PresentationProfile.IdleAnimation.Get() &&
		!bDead && !bExternalPose && !IsAnyMontagePlaying())
	{
		bHit = true;
	}
}

void UEGCombatAnimInstance::ResetSourcePose()
{
	bDead = bHit = bWalk = bRun = bExternalPose = false;
	bIdle = true;
	PassiveAge = PassiveTime = OutgoingBlendRemaining = 0.f;
	SourceState = OutgoingState = INDEX_NONE;
	PassiveClip = IdleClip;
}

void UEGCombatAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	if (!Definition || bExternalPose)
	{
		return;
	}
	const auto& Rig = Definition->PresentationProfile;
	if (const auto* Unit = Cast<AEGChessUnit>(GetOwningActor()))
	{
		const auto* Abilities = Unit->GetAbilitySystemComponent();
		bReviving = Abilities->HasMatchingGameplayTag(EGTags::StateReviving);
		FormIndex = Abilities->HasMatchingGameplayTag(EGTags::StateFormHerrscherOrigin)
						? 2
						: (Abilities->HasMatchingGameplayTag(EGTags::StateFormEnhanced) ? 1 : 0);
		bDead = Unit->IsEliminated();
		Speed = Unit->Motion().Size2D();
		const auto Pose = Unit->Mode() == EEGUnitMode::Preparation	? EEGAvatarPose::Planning
						  : Unit->Mode() == EEGUnitMode::Settlement ? EEGAvatarPose::Settlement
																	: EEGAvatarPose::Idle;
		const auto* Motion = FEGAvatarRig::Find(Rig, Pose, nullptr, Abilities);
		UAnimSequence* Idle = Motion && Motion->Passive.IsValid() ? Motion->Passive.Get()
							  : Pose == EEGAvatarPose::Settlement && Rig.SettlementIdleAnimation.IsValid()
								  ? Rig.SettlementIdleAnimation.Get()
								  : Rig.IdleAnimation.Get();
		if (Idle && Idle != IdleClip)
		{
			IdleClip = Idle;
			if (SourceState == 0)
			{
				PassiveAge = 0.f;
			}
		}
	}
	if (bDead)
	{
		bHit = false;
	}
	// A levitating form keeps its matching stance and weapon (including its transformed
	// form). Playing a generic idle flourish as a gait restarts the spin on each short move.
	bIdle = !bDead && !bHit && (Speed < 1.f || Rig.GlidePitch != 0.f);
	bRun = !bIdle && !bDead && !bHit && RunClip && Speed >= Rig.RunAnimationMinSpeed;
	bWalk = !bIdle && !bDead && !bHit && !bRun;
	const float Reference = bRun ? Rig.RunReferenceSpeed : Rig.WalkReferenceSpeed;
	LocomotionRate = !bIdle && Reference > 1.f ? FMath::Clamp(Speed / Reference, .35f, 1.8f) : 1.f;
	{
		const int32 NewState = bDead ? 3 : bHit ? 4 : bRun ? 2 : bWalk ? 1 : 0;
		UAnimSequence* NextClip = NewState == 3	  ? DeathClip.Get()
								  : NewState == 4 ? HitClip.Get()
								  : NewState == 2 ? RunClip.Get()
								  : NewState == 1 ? WalkClip.Get()
												  : IdleClip.Get();
		if (!NextClip)
		{
			NextClip = IdleClip.Get();
		}
		if (NewState != SourceState)
		{
			// Both evaluators contribute during the graph's transition. Keep the
			// outgoing clip advancing while the new state fades in.
			OutgoingState = NewState == 3 ? INDEX_NONE : SourceState;
			OutgoingTime = PassiveTime;
			OutgoingRate = PassiveRate;
			OutgoingBlendRemaining = .12f;

			// Walk and run share a cyclic gait. Map the outgoing normalized phase to
			// the incoming clip so a speed threshold does not always restart a stride.
			const float PreviousLength = PassiveClip ? PassiveClip->GetPlayLength() : 0.f;
			const float NextLength = NextClip ? NextClip->GetPlayLength() : 0.f;
			const bool bGaitChange = (SourceState == 1 || SourceState == 2) && (NewState == 1 || NewState == 2);
			PassiveAge = bGaitChange && PreviousLength > SMALL_NUMBER && NextLength > SMALL_NUMBER
							 ? FMath::Fmod(PassiveTime, PreviousLength) / PreviousLength * NextLength
							 : 0.f;
			SourceState = NewState;
		}
		const float Delta = FMath::IsFinite(DeltaSeconds) ? FMath::Max(0.f, DeltaSeconds) : 0.f;
		if (OutgoingState != INDEX_NONE && OutgoingBlendRemaining > 0.f)
		{
			UAnimSequence* OutgoingClip = OutgoingState == 3   ? DeathClip.Get()
										  : OutgoingState == 4 ? HitClip.Get()
										  : OutgoingState == 2 ? RunClip.Get()
										  : OutgoingState == 1 ? WalkClip.Get()
															   : IdleClip.Get();
			const float OutgoingLength = OutgoingClip ? OutgoingClip->GetPlayLength() : 0.f;
			if (OutgoingLength > SMALL_NUMBER)
			{
				OutgoingTime += Delta * OutgoingRate;
				const float Sample = OutgoingState == 3 || OutgoingState == 4
										 ? FMath::Min(OutgoingTime, OutgoingLength)
										 : FMath::Fmod(OutgoingTime, OutgoingLength);
				SetStateSample(OutgoingClip, Sample, OutgoingState);
			}
			OutgoingBlendRemaining = FMath::Max(0.f, OutgoingBlendRemaining - Delta);
			if (OutgoingBlendRemaining <= 0.f)
			{
				OutgoingState = INDEX_NONE;
			}
		}
		PassiveRate = NewState == 1 || NewState == 2 ? LocomotionRate : 1.f;
		PassiveAge += Delta * PassiveRate;
		PassiveClip = NextClip;
		const float Length = PassiveClip ? PassiveClip->GetPlayLength() : 0.f;
		PassiveTime = Length > SMALL_NUMBER ? (NewState == 3 || NewState == 4 ? FMath::Min(PassiveAge, Length)
																			  : FMath::Fmod(PassiveAge, Length))
											: 0.f;
		SetStateSample(PassiveClip, PassiveTime, NewState);
		if (NewState == 4 && PassiveAge >= FMath::Min(.22f, Length))
		{
			bHit = false;
			PassiveAge = 0;
		}
	}
}
void UEGCombatAnimInstance::SetSourcePose(UAnimSequence* Clip, float Time, int32 State)
{
	if (!bExternalPose)
	{
		OutgoingState = INDEX_NONE;
		OutgoingBlendRemaining = 0.f;
	}
	bExternalPose = true;
	PassiveClip = Clip;
	PassiveTime = FMath::Max(0.f, Time);
	SourceState = State;
	SetStateSample(Clip, PassiveTime, State);
	bDead = State == 3;
	bHit = State == 4;
	bIdle = State == 0;
	bWalk = State == 1;
	bRun = State == 2;
}
void UEGCombatAnimInstance::SetStateSample(UAnimSequence* Clip, float Time, int32 State)
{
	switch (State)
	{
		case 1:
			WalkClip = Clip;
			WalkTime = Time;
			break;
		case 2:
			RunClip = Clip;
			RunTime = Time;
			break;
		case 3:
			DeathClip = Clip;
			DeathTime = Time;
			break;
		case 4:
			HitClip = Clip;
			HitTime = Time;
			break;
		default:
			IdleClip = Clip;
			IdleTime = Time;
			break;
	}
}

void UEGCombatPartAnimInstance::SamplePart(UAnimSequence* Clip, float Time)
{
	SourceClip = Clip;
	SourceTime = FMath::Max(Time, 0.f);
}

void UEGBowAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	BowDraw = 0;
	StringOffset = LimbOffset = FVector::ZeroVector;
	auto* Bow = GetSkelMeshComponent();
	auto* Body = Bow ? Cast<USkeletalMeshComponent>(Bow->GetAttachParent()) : nullptr;
	auto* BodyAnim = Body ? Body->GetAnimInstance() : nullptr;
	if (Bow)
	{
		TArray<USceneComponent*> Parts;
		Bow->GetChildrenComponents(false, Parts);
		for (auto* Part : Parts)
		{
			if (Part->ComponentHasTag(TEXT("EGNockedArrow")))
			{
				Part->SetVisibility(BodyAnim && BodyAnim->GetCurveValue(TEXT("ArrowVisible")) > .5f);
			}
		}
	}
	if (!BodyAnim)
	{
		return;
	}
	BowDraw = FMath::Clamp(BodyAnim->GetCurveValue(TEXT("BowDraw")), 0.f, 1.f);
	LimbOffset = FVector(-8.f * BowDraw, 0, 0);
	if (BowDraw <= 0)
	{
		return;
	}
	// This is an acyclic body -> bow read after Body's tick prerequisite, including post-process.
	const FVector Hand = Body->GetSocketLocation(TEXT("StringHandSocket"));
	const FVector LocalHand = Bow->GetComponentTransform().InverseTransformPosition(Hand);
	const FVector Rest = Bow->GetSocketTransform(TEXT("ArrowNockRestSocket"), RTS_Component).GetLocation();
	StringOffset = (LocalHand - Rest) * BowDraw;
}
