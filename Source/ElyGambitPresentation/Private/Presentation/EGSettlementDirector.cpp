#include "Presentation/EGSettlementDirector.h"

#include "AbilitySystemComponent.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Board/EGChessBoard.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"
#include "EGGameConfigDataAsset.h"
#include "EGGameplayTags.h"
#include "EGHeroDataAsset.h"
#include "Engine/GameInstance.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Components/AudioComponent.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Presentation/AnimNotify_EGGameplayEvent.h"
#include "Presentation/EGFlightArc.h"
#include "Presentation/EGAudioSubsystem.h"
#include "Presentation/EGAvatarRig.h"
#include "Presentation/EGCombatAnimInstance.h"
#include "Presentation/EGSceneTiming.h"
#include "Run/EGRunDirectorSubsystem.h"
#include "Sound/SoundBase.h"

namespace
{
	void RetireFx(TWeakObjectPtr<UNiagaraComponent>& Component)
	{
		if (auto* Instance = Component.Get())
		{
			Instance->DestroyComponent();
		}
		Component.Reset();
	}
}

AEGSettlementDirector::AEGSettlementDirector()
{
	bReplicates = false;
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Stage")));
	PlayerBody = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("FriendlyMaster"));
	OpponentBody = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("OpposingMaster"));
	for (auto* Mesh : {PlayerBody.Get(), OpponentBody.Get()})
	{
		Mesh->SetupAttachment(RootComponent);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCanEverAffectNavigation(false);
	}
	Payload = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DuelPiece"));
	Payload->SetupAttachment(RootComponent);
	Payload->SetGenerateOverlapEvents(false);
	Payload->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Payload->SetCanEverAffectNavigation(false);
	Payload->SetCastShadow(false);
	Payload->SetVisibility(false);
	Effects = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("CosmeticCues"));
	Effects->SetIsReplicated(false);
	SetActorHiddenInGame(true);
}

bool AEGSettlementDirector::Bind(FMaster& Out, USkeletalMeshComponent& Mesh, UEGHeroDataAsset* Form, FVector Point,
								 FVector Aim)
{
	if (!Form)
	{
		return false;
	}
	const auto& Profile = Form->PresentationProfile;
	Mesh.SetWorldTransform(FTransform((Aim - Point).Rotation() + Profile.PresentationRotation,
									  Point + FVector::UpVector * Profile.PresentationGroundOffset,
									  Profile.MeshScale * (EGGameData::Config()->Title.MasterScale /
														   FMath::Max(.01, FMath::Abs(Profile.MeshScale.Z)))));
	Out.Rig = MakeShared<FEGAvatarRig>();
	Out.Body = &Mesh;
	Out.Form = Form;
	if (!Out.Rig->Bind(Mesh, *Form))
	{
		return false;
	}
	auto* Anim = Cast<UEGCombatAnimInstance>(Mesh.GetAnimInstance());
	if (!Anim || !Anim->IdleClip)
	{
		UE_LOG(LogTemp, Error, TEXT("Missing master idle animation for %s"), *Form->GetName());
		return false;
	}
	Mesh.VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	AddTickPrerequisiteComponent(&Mesh);
	Out.Update(0.f);
	return true;
}

bool AEGSettlementDirector::SetStage(const AEGChessBoard& Board)
{
	auto* Config = EGGameData::Config();
	if (!Config || !GetGameInstance())
	{
		return false;
	}
	Effects->InitAbilityActorInfo(this, this);
	Audio = GetGameInstance()->GetSubsystem<UEGAudioSubsystem>();
	const auto A = Board.Station(true), B = Board.Station(false);
	if (!Bind(Friendly, *PlayerBody, Config->PlayerMaster.Get(), A, B) ||
		!Bind(Hostile, *OpponentBody, Config->EnemyMaster.Get(), B, A))
	{
		return false;
	}
	if (!EvaluateStandby())
	{
		return false;
	}
	PlayerBody->SetHiddenInGame(true, true);
	OpponentBody->SetHiddenInGame(true, true);
	return true;
}

bool AEGSettlementDirector::EvaluateStandby()
{
	for (auto* Master : {&Friendly, &Hostile})
	{
		auto* Body = Master->Body.Get();
		auto* Anim = Body ? Cast<UEGCombatAnimInstance>(Body->GetAnimInstance()) : nullptr;
		if (!Anim || !Master->Form.IsValid())
		{
			return false;
		}
		const auto& Profile = Master->Form->PresentationProfile;
		auto* Clip = Profile.SettlementIdleAnimation.IsValid() ? Profile.SettlementIdleAnimation.Get() : Profile.IdleAnimation.Get();
		if (!Clip)
		{
			return false;
		}
		Anim->SetSourcePose(Clip, Anim->IdleTime, 0);
		Body->TickAnimation(0.f, false);
		Body->RefreshBoneTransforms();
		Master->Update(0.f);
	}
	return true;
}

float AEGSettlementDirector::FMaster::Height() const
{
	if (!Form.IsValid() || !Body.IsValid())
	{
		return 0.f;
	}
	const auto& Profile = Form->PresentationProfile;
	return Profile.PresentationHeight * FMath::Abs(Body->GetComponentScale().Z) /
		   FMath::Max(.01, FMath::Abs(Profile.MeshScale.Z));
}

void AEGSettlementDirector::FMaster::Update(float Seconds)
{
	if (!Rig || !Body.IsValid() || !Form.IsValid())
	{
		return;
	}
	auto* Anim = Cast<UEGCombatAnimInstance>(Body->GetAnimInstance());
	if (!Anim)
	{
		return;
	}
	const auto& Profile = Form->PresentationProfile;
	float Position, Weight;
	auto* Montage = Anim->GetDominantActionMontage(Position, Weight);
	if (Seconds > 0.f && !Body->bHiddenInGame && Anim->PassiveClip && Anim->PassiveClip->GetPlayLength() > 0.f)
	{
		const float Time = FMath::Fmod(Anim->PassiveTime + Seconds, Anim->PassiveClip->GetPlayLength());
		Anim->SetSourcePose(Anim->PassiveClip, Time, 0);
	}
	const bool bAttacking = Montage && Montage == Profile.AttackMontage.Get();
	const auto* Motion = bAttacking
							 ? FEGAvatarRig::Find(Profile, EEGAvatarPose::Action, Profile.AttackMontage.Get())
							 : nullptr;
	// The seated masters carry combat parts only while performing an action.
	if (!Motion)
	{
		Motion = FEGAvatarRig::Find(Profile, EEGAvatarPose::Settlement);
	}
	Rig->Evaluate(Motion, bAttacking ? Position : Anim->PassiveTime);
}

void AEGSettlementDirector::FMaster::PlayClip(UAnimSequence* Clip)
{
	auto* Mesh = Body.Get();
	if (!Mesh || !Clip || !Clip->GetSkeleton() || !Clip->GetSkeleton()->IsCompatibleMesh(Mesh->GetSkeletalMeshAsset()))
	{
		return;
	}
	if (auto* Anim = Mesh->GetAnimInstance())
	{
		Anim->PlaySlotAnimationAsDynamicMontage(Clip, TEXT("DefaultSlot"), .1f, .18f, 1.f, 1);
	}
}

USkeletalMeshComponent* AEGSettlementDirector::StationBody(bool bPlayer) const
{
	return bPlayer ? PlayerBody.Get() : OpponentBody.Get();
}

void AEGSettlementDirector::Expose(bool bPlayer, bool bArrivalEffect)
{
	auto* Body = StationBody(bPlayer);
	if (!Body || !Body->bHiddenInGame)
	{
		return;
	}
	SetActorHiddenInGame(false);
	Body->SetHiddenInGame(false, true);
	if (bArrivalEffect)
	{
		Effect(EGTags::GameplayCueBoardSpawn, Body->GetComponentLocation());
	}
}

void AEGSettlementDirector::Reveal()
{
	Expose(true, true);
	Expose(false, true);
}

void AEGSettlementDirector::Effect(FGameplayTag Tag, const FVector& Point, USceneComponent* Anchor)
{
	FGameplayCueParameters Params;
	Params.Location = Point;
	Params.RawMagnitude = 1.f;
	Params.Instigator = this;
	Params.EffectCauser = this;
	Params.TargetAttachComponent = Anchor;
	Effects->ExecuteGameplayCue(Tag, Params);
}

FVector AEGSettlementDirector::FMaster::Hand() const
{
	const auto Socket = Form->PresentationProfile.ProjectileSocket;
	return Body->GetSocketLocation(Socket);
}

FVector AEGSettlementDirector::FMaster::Torso() const
{
	static const FName Pelvis(TEXT("Bip001-Pelvis"));
	static const FName Spine(TEXT("Bip001-Spine1"));
	if (Body->DoesSocketExist(Pelvis) && Body->DoesSocketExist(Spine))
	{
		// Keep the burst below the leaning head during the first recoil frames.
		return FMath::Lerp(Body->GetSocketLocation(Pelvis), Body->GetSocketLocation(Spine), .26)
			- FVector::UpVector * (Height() * .041);
	}
	return Body->GetComponentLocation() + FVector::UpVector * Height() * .48;
}

void AEGSettlementDirector::FMaster::Release(double Elapsed, double StartRate)
{
	// Only the draw is slowed for the wind-up. Let the existing montage finish
	// and blend its bow out before the last beat, without a stop or a time jump.
	auto* Anim = Body->GetAnimInstance();
	auto* Attack = Form->PresentationProfile.AttackMontage.Get();
	if (Anim && Attack && Attack->RateScale > 0.f && Anim->Montage_IsPlaying(Attack))
	{
		const double Rate = FMath::Lerp(StartRate, 1.12, FMath::SmoothStep(0., .22, Elapsed));
		Anim->Montage_SetPlayRate(Attack, float(Rate / Attack->RateScale));
	}
}

void AEGSettlementDirector::FMaster::Draw(float Rate, float Offset)
{
	if (auto* Anim = Body->GetAnimInstance())
	{
		Anim->Montage_Play(Form->PresentationProfile.AttackMontage.Get(), Rate,
						   EMontagePlayReturnType::MontageLength, Offset);
	}
}

void AEGSettlementDirector::FMaster::Rest()
{
	if (auto* Mesh = Body.Get())
	{
		if (auto* Anim = Mesh->GetAnimInstance())
		{
			Anim->Montage_Stop(.16f);
		}
	}
}

UNiagaraComponent* AEGSettlementDirector::Burst(FName Key, const FVector& Point, const FRotator& Aim, bool bFlight)
{
	auto* Template = Cast<UNiagaraSystem>(EGGameData::Resolve(Key).ResolveObject());
	if (!Template || GetWorld()->bIsTearingDown)
	{
		UE_LOG(LogTemp, Error, TEXT("Settlement system not ready %s"), *Key.ToString());
		return nullptr;
	}
	// Retain only weak handles to this one round. Never inherit a recycled pooled component.
	auto* Effect = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
		GetWorld(), Template, Point, Aim, FVector::OneVector, !bFlight, false, ENCPoolMethod::None, false);
	if (Effect)
	{
		EffectsInScene.Add(Effect);
		Effect->Activate(true);
		UE_LOG(LogTemp, Display, TEXT("EG showdown system=%s at=%s"), *Key.ToString(), *Point.ToCompactString());
	}
	return Effect;
}

bool AEGSettlementDirector::Play(const FEGRoundReceipt& Result)
{
	if (!Result.RoundId.IsValid() || Result.RoundId == Round || !Friendly.Form.IsValid() || !Hostile.Form.IsValid())
	{
		return false;
	}
	Stop();
	auto* Director = GetWorld()->GetSubsystem<UEGRunDirectorSubsystem>();
	if (!Director || Director->Phase() != EEGRunPhase::Settlement ||
		Director->Settlement().RoundId != Result.RoundId)
	{
		return false;
	}
	// The sequence holds editorial marks only. Sample those marks against the authoritative
	// phase clock. A stop, map travel or destroyed sequence player must never simulate a hit.
	auto* Timeline = Cast<ULevelSequence>(EGGameData::Config()->SettlementSequence.Get());
	ShootAt = EGSceneTiming::Marker(Timeline, TEXT("Strike"));
	ImpactAt = EGSceneTiming::Marker(Timeline, TEXT("Impact"));
	RecoverAt = EGSceneTiming::Marker(Timeline, TEXT("Recover"));
	const auto& Rules = EGGameData::Balance();
	if (EGSceneTiming::Marker(Timeline, TEXT("Challenge")) != 0. || ShootAt <= 0. || ImpactAt <= ShootAt ||
		RecoverAt <= ImpactAt || Rules.SettlementRealSeconds <= RecoverAt)
	{
		return false;
	}

	bPlayerWon = Result.bWon;
	auto& Winner = bPlayerWon ? Friendly : Hostile;
	const auto& Loser = bPlayerWon ? Hostile : Friendly;
	const auto& Profile = Winner.Form->PresentationProfile;
	const auto* Montage = Profile.AttackMontage.Get();
	if (!Montage || !Winner.Body->DoesSocketExist(Profile.ProjectileSocket))
	{
		return false;
	}
	double Release = 0.;
	for (const auto& Event : Montage->Notifies)
	{
		const auto* Signal = Cast<UAnimNotify_EGGameplayEvent>(Event.Notify);
		if (Signal && (Signal->EventTag == EGTags::EventAnimLaunch || Signal->EventTag == EGTags::EventAnimHit))
		{
			Release = Event.GetTime();
			break;
		}
	}
	if (Release <= 0. || Montage->RateScale <= 0.f)
	{
		return false;
	}
	// Align this master's authored release with Strike, letting the bow draw cover
	// as much of the preparation beat as its clip allows.
	DrawRate = FMath::Clamp(Release / (.83 * ShootAt), .48, 1.65);
	DrawAt = FMath::Max(0., ShootAt - Release / DrawRate);
	DrawStart = FMath::Max(0., Release - DrawRate * ShootAt);
	PlayRate = float(DrawRate / Montage->RateScale);
	Round = Result.RoundId;
	Current = EEGSettlementState::Hold;
	Age = -Rules.CombatResolveHoldSeconds;
	bDrew = bGathered = bMeasured = bFlashed = bResponse = false;
	To = Loser.Torso();
	if (Result.bFinalElimination)
	{
		KillLight = Burst(TEXT("NS_KillSkywardV3"), Result.LastDefeatPoint);
	}
	UE_LOG(LogTemp, Display,
		   TEXT("EG showdown begin stage=%d win=%d lethal=%d hold=%.3f release=%.3f rate=%.3f start=%.3f"),
		   Result.Stage, Result.bWon, Result.bFinalElimination, -Age, Release, PlayRate, DrawAt);
	return true;
}

void AEGSettlementDirector::Launch()
{
	const auto& Winner = bPlayerWon ? Friendly : Hostile;
	RetireFx(Gather);
	RetireFx(Charge);
	From = Winner.Hand();
	const FName Key = bPlayerWon ? TEXT("SM_Flight_RoseLyre") : TEXT("SM_Flight_VoidMandible");
	if (auto* Piece = Cast<UStaticMesh>(EGGameData::Resolve(Key).ResolveObject()))
	{
		Payload->SetStaticMesh(Piece);
		Payload->SetCustomPrimitiveDataVector4f(0, bPlayerWon ? FVector4f(1.15f, .2f, .55f, 4.f)
															 : FVector4f(.012f, .35f, .2f, 1.25f));
		Payload->SetVisibility(true);
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("Settlement model not ready %s"), *Key.ToString());
	}
	const auto Start = EGFlightArc::Evaluate(From, To, 0., Rise);
	Current = EEGSettlementState::InFlight;
	Flight = Burst(bPlayerWon ? TEXT("NS_CrystalProjectile_R2") : TEXT("NS_CorruptionProjectile_R2"),
				   From, Start.Tangent.Rotation(), true);
	Wake = Burst(bPlayerWon ? TEXT("NS_Showdown_RoseWake") : TEXT("NS_Showdown_ThornWake"),
				 From, FRotator::ZeroRotator, true);
	UE_LOG(LogTemp, Display, TEXT("EG showdown launch t=%.4f hand=%s distance=%.1f"), Age,
		   *Winner.Form->PresentationProfile.ProjectileSocket.ToString(), FVector::Distance(From, To));
	if (Audio.IsValid())
	{
		Audio->Play(TEXT("Cast"), Cast<USoundBase>(EGGameData::Resolve(TEXT("SW_Whoosh")).ResolveObject()),
					EEGAudioBus::Effects, .42f);
	}
}

void AEGSettlementDirector::MoveFlight()
{
	const double Travel = Age - ShootAt;
	const double T = FMath::Clamp(Travel / (ImpactAt - ShootAt), 0., 1.);
	const auto Point = EGFlightArc::Evaluate(From, To, T, Rise);
	const FVector Axis = Point.Tangent.GetSafeNormal(SMALL_NUMBER, FVector::ForwardVector);
	// Expand clear of the hand and contract into the last contact. The R2
	// trail rides behind the facets and terminates exactly at the torso.
	const double Bloom = FMath::SmoothStep(0., .13, T) * (1. - FMath::SmoothStep(.87, 1., T));
	const double Scale = FMath::Max(.005, Bloom * (bPlayerWon ? 1.08 : .92));
	if (Flight.IsValid())
	{
		Flight->SetWorldLocationAndRotation(Point.Location - Axis * (55. * Bloom), Axis.Rotation());
	}
	if (!Payload->GetStaticMesh()) return;
	const auto* PC = GetWorld()->GetFirstPlayerController();
	const auto* Camera = PC ? PC->PlayerCameraManager.Get() : nullptr;
	const FVector Eye = Camera ? (Camera->GetCameraLocation() - Point.Location).GetSafeNormal() : FVector::UpVector;
	const FQuat Aim = bPlayerWon ? EGFlightArc::WingFrame(Axis, Eye, Travel * -73., 26.)
		: EGFlightArc::WingFrame(Axis, Eye, 12., 16.) *
			FQuat(FVector::UpVector, FMath::DegreesToRadians((Travel - .4) * 68.));
	const FVector At = Point.Location - Axis * (Payload->GetStaticMesh()->GetBounds().BoxExtent.X * .14 * Scale);
	Payload->SetWorldTransform(FTransform(Aim, At, FVector(Scale)));
	if (Wake.IsValid())
	{
		static const FName Alignment(TEXT("User.Flight"));
		Wake->SetWorldLocation(At);
		Wake->SetWorldScale3D(FVector(FMath::Max(.01, Bloom)));
		Wake->SetVariableVec3(Alignment, Axis);
	}
	if (!bMeasured && T >= .5)
	{
		bMeasured = true;
		UE_LOG(LogTemp, Display, TEXT("EG showdown apex t=%.4f mesh=%s scale=%.3f normal=%.3f"), Age,
			   *Payload->GetStaticMesh()->GetName(), Scale, FVector::DotProduct(Aim.GetAxisZ(), Eye));
	}
}

void AEGSettlementDirector::ClearFlight()
{
	RetireFx(Flight);
	RetireFx(Wake);
	Payload->SetVisibility(false);
	Payload->SetStaticMesh(nullptr);
}

void AEGSettlementDirector::Strike()
{
	++HitCount;
	Current = EEGSettlementState::Impact;
	ClearFlight();
	CenterHit = Burst(bPlayerWon ? TEXT("NS_CrystalHit_R2") : TEXT("NS_CorruptionHit_R2"), To);
	auto* Outer = Burst(bPlayerWon ? TEXT("NS_Showdown_RoseHit") : TEXT("NS_Showdown_ThornHit"), To);
	if (Outer && bPlayerWon)
	{
		// The far station has less headroom. Frame the tips inside the upper edge.
		Outer->SetWorldScale3D(FVector(.875));
	}
	auto& Loser = bPlayerWon ? Hostile : Friendly;
	Loser.PlayClip(Cast<UAnimSequence>(
		EGGameData::Resolve(bPlayerWon ? TEXT("A_Corruption_Hit") : TEXT("A_Elysia_Hit")).ResolveObject()));
	if (Voice.IsValid())
	{
		Voice->FadeOut(.16f, 0.f);
	}
	if (Audio.IsValid())
	{
		Audio->Play(TEXT("Strike"), Cast<USoundBase>(EGGameData::Resolve(TEXT("SW_impact_star")).ResolveObject()),
					EEGAudioBus::Effects, .5f);
	}
	UE_LOG(LogTemp, Display, TEXT("EG showdown impact t=%.4f count=%d"), Age, HitCount);
}

void AEGSettlementDirector::Advance(double Now)
{
	auto& Winner = bPlayerWon ? Friendly : Hostile;
	Age = Now;
	if (Age < 0.) return;
	if (Current == EEGSettlementState::Hold)
	{
		RetireFx(KillLight);
		Current = EEGSettlementState::Challenge;
		if (Audio.IsValid())
		{
			Voice = Audio->PlayBank(bPlayerWon ? TEXT("ElysiaVictoryVoices") : TEXT("CorruptionVictoryVoices"),
									EEGAudioBus::Voice);
		}
		UE_LOG(LogTemp, Display, TEXT("EG showdown challenge t=%.4f"), Age);
	}
	if (!bDrew && Age >= DrawAt)
	{
		bDrew = true;
		Winner.Draw(PlayRate, float(DrawStart + (Age - DrawAt) * DrawRate));
	}
	if (!bGathered && Age >= ShootAt - .62)
	{
		bGathered = true;
		Gather = Burst(bPlayerWon ? TEXT("NS_Showdown_RoseDraw") : TEXT("NS_Showdown_ThornDraw"), Winner.Hand());
	}
	const auto& Loser = bPlayerWon ? Hostile : Friendly;
	if (Current == EEGSettlementState::Challenge || Current == EEGSettlementState::InFlight)
	{
		To = Loser.Torso();
	}
	if (!bFlashed && Age >= ShootAt - .17)
	{
		bFlashed = true;
		Charge = Burst(bPlayerWon ? TEXT("NS_CrystalFlash_R2") : TEXT("NS_CorruptionFlash_R2"), Winner.Hand());
	}
	if (Current == EEGSettlementState::Challenge)
	{
		if (Gather.IsValid())
		{
			Gather->SetWorldLocation(Winner.Hand());
		}
		if (Charge.IsValid())
		{
			Charge->SetWorldLocation(Winner.Hand());
		}
		if (Age >= ShootAt) Launch();
	}
	if (Current == EEGSettlementState::InFlight)
	{
		Winner.Release(Age - ShootAt, DrawRate);
		MoveFlight();
		if (Age >= ImpactAt) Strike();
	}
	if (CenterHit.IsValid())
	{
		if (Age >= ImpactAt + (bPlayerWon ? .14 : .24))
		{
			RetireFx(CenterHit);
		}
		else
		{
			CenterHit->SetWorldLocation(Loser.Torso());
		}
	}
	if (Current == EEGSettlementState::Impact && !bResponse && Age >= ImpactAt + .25)
	{
		bResponse = true;
		if (Voice.IsValid()) Voice->Stop();
		if (Audio.IsValid())
		{
			Voice = Audio->PlayBank(bPlayerWon ? TEXT("CorruptionDefeatVoices") : TEXT("ElysiaDefeatVoices"),
									EEGAudioBus::Voice);
		}
		UE_LOG(LogTemp, Display, TEXT("EG showdown response t=%.4f"), Age);
	}
	if (Current == EEGSettlementState::Impact && Age >= RecoverAt)
	{
		Current = EEGSettlementState::Recover;
		UE_LOG(LogTemp, Display, TEXT("EG showdown recover t=%.4f"), Age);
	}
}

void AEGSettlementDirector::Tick(float Seconds)
{
	Super::Tick(Seconds);
	if (Round.IsValid())
	{
		const auto* Flow = GetWorld()->GetSubsystem<UEGRunDirectorSubsystem>();
		if (!Flow || Flow->Phase() != EEGRunPhase::Settlement || Flow->Settlement().RoundId != Round)
		{
			Stop();
		}
		else
		{
			Advance(Flow->SettlementElapsed() - EGGameData::Balance().CombatResolveHoldSeconds);
		}
	}
	Friendly.Update(Seconds);
	Hostile.Update(Seconds);
}

bool AEGSettlementDirector::CanSkip() const
{
	return Round.IsValid() && Age >= 2.4 && (Current == EEGSettlementState::Impact ||
											 Current == EEGSettlementState::Recover);
}

float AEGSettlementDirector::ImpactAge() const
{
	return Current == EEGSettlementState::Impact || Current == EEGSettlementState::Recover
		? float(Age - ImpactAt) : -1.f;
}

bool AEGSettlementDirector::Skip()
{
	auto* Director = GetWorld()->GetSubsystem<UEGRunDirectorSubsystem>();
	if (!CanSkip() || !Director || GetWorld()->IsPaused()) return false;
	// FinishSettlement synchronously broadcasts the phase switch, which also clears Round.
	const auto Ticket = Round;
	UE_LOG(LogTemp, Display, TEXT("EG showdown skip t=%.4f"), Age);
	return Director->FinishSettlement(Ticket);
}

void AEGSettlementDirector::Stop()
{
	if (Round.IsValid())
	{
		UE_LOG(LogTemp, Display, TEXT("EG showdown stop t=%.4f"), Age);
		Friendly.Rest();
		Hostile.Rest();
	}
	Round.Invalidate();
	if (Voice.IsValid()) Voice->FadeOut(.10f, 0.f);
	Voice.Reset();
	ClearFlight();
	KillLight.Reset();
	CenterHit.Reset();
	Gather.Reset();
	Charge.Reset();
	for (auto& Active : EffectsInScene)
	{
		if (Active.IsValid()) Active->DestroyComponent();
	}
	EffectsInScene.Reset();
	Current = EEGSettlementState::Waiting;
}

FVector AEGSettlementDirector::Focus() const
{
	return PlayerBody->GetComponentLocation() + FVector::UpVector * Friendly.Height() * .82f;
}
FVector AEGSettlementDirector::Facing() const
{
	return (OpponentBody->GetComponentLocation() - PlayerBody->GetComponentLocation()).GetSafeNormal2D();
}

void AEGSettlementDirector::Address(UAnimSequence* Animation)
{
	Friendly.PlayClip(Animation);
}

void AEGSettlementDirector::EndPlay(EEndPlayReason::Type Reason)
{
	Stop();
	if (Friendly.Rig)
	{
		Friendly.Rig->Release();
	}
	if (Hostile.Rig)
	{
		Hostile.Rig->Release();
	}
	Effects->ClearActorInfo();
	Super::EndPlay(Reason);
}
