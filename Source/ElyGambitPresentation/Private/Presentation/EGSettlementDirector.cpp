#include "Presentation/EGSettlementDirector.h"

#include "AbilitySystemComponent.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Board/EGChessBoard.h"
#include "Components/SkeletalMeshComponent.h"
#include "EGGameConfigDataAsset.h"
#include "EGGameplayTags.h"
#include "EGHeroDataAsset.h"
#include "Engine/GameInstance.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "LevelSequenceActor.h"
#include "Presentation/EGAudioSubsystem.h"
#include "Presentation/EGAvatarRig.h"
#include "Presentation/EGCombatAnimInstance.h"
#include "Presentation/EGSceneTiming.h"
#include "Run/EGRunDirectorSubsystem.h"
#include "Sound/SoundBase.h"

AEGSettlementDirector::AEGSettlementDirector()
{
	bReplicates = false;
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Stage")));
	PlayerBody = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("FriendlyMaster"));
	OpponentBody = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("OpposingMaster"));
	Projectile = CreateDefaultSubobject<USceneComponent>(TEXT("Flight"));
	for (auto* Mesh : {PlayerBody.Get(), OpponentBody.Get()})
	{
		Mesh->SetupAttachment(RootComponent);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCanEverAffectNavigation(false);
	}
	Projectile->SetupAttachment(RootComponent);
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
	AddTickPrerequisiteComponent(&Mesh);
	Out.Update(false);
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
	PlayerBody->SetHiddenInGame(true, true);
	OpponentBody->SetHiddenInGame(true, true);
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

void AEGSettlementDirector::FMaster::Update(bool bAttacking)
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
	auto* Montage = Anim->GetCurrentActiveMontage();
	const auto* Motion = Montage && bAttacking
							 ? FEGAvatarRig::Find(Profile, EEGAvatarPose::Action, Profile.AttackMontage.Get())
							 : nullptr;
	// The seated masters carry combat parts only while performing an action.
	if (!Motion && !bAttacking)
	{
		Motion = FEGAvatarRig::Find(Profile, EEGAvatarPose::Settlement);
	}
	Rig->Evaluate(Motion, Montage ? Anim->Montage_GetPosition(Montage) : Anim->PassiveTime);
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

bool AEGSettlementDirector::Play(const FEGRoundReceipt& Result)
{
	if (!Result.RoundId.IsValid() || Result.RoundId == Round || !Friendly.Form.IsValid() || !Hostile.Form.IsValid())
	{
		return false;
	}
	Stop();
	auto* Timeline = Cast<ULevelSequence>(EGGameData::Config()->SettlementSequence.Get());
	ShootAt = EGSceneTiming::Marker(Timeline, TEXT("Strike"));
	ImpactAt = EGSceneTiming::Marker(Timeline, TEXT("Impact"));
	RecoverAt = EGSceneTiming::Marker(Timeline, TEXT("Recover"));
	if (ShootAt < 0. || ImpactAt <= ShootAt || RecoverAt <= ImpactAt)
	{
		return false;
	}
	ALevelSequenceActor* Spawned = nullptr;
	FMovieSceneSequencePlaybackSettings Settings;
	Settings.bDisableCameraCuts = true;
	Sequence = ULevelSequencePlayer::CreateLevelSequencePlayer(GetWorld(), Timeline, Settings, Spawned);
	SequenceActor = Spawned;
	if (!Sequence)
	{
		return false;
	}
	Sequence->OnFinished.AddDynamic(this, &ThisClass::Complete);
	Sequence->OnStop.AddDynamic(this, &ThisClass::Complete);
	Round = Result.RoundId;
	bPlayerWon = Result.bWon;
	Current = EEGSettlementState::Challenge;
	auto& Winner = bPlayerWon ? Friendly : Hostile;
	auto& Loser = bPlayerWon ? Hostile : Friendly;
	From = Winner.Body->GetComponentLocation() + FVector::UpVector * Winner.Height() * .58;
	To = Loser.Body->GetComponentLocation() + FVector::UpVector * Loser.Height() * .52;
	Winner.PlayClip(
		bPlayerWon
			? Winner.Form->PresentationProfile.AttackAnimation.Get()
			: Cast<UAnimSequence>(EGGameData::Resolve(TEXT("A_Corruption_SummonWall_BoardCandidate")).ResolveObject()));
	if (Audio.IsValid())
	{
		Audio->PlayBank(bPlayerWon ? TEXT("ElysiaVictoryVoices") : TEXT("CorruptionVictoryVoices"), EEGAudioBus::Voice);
	}
	Sequence->Play();
	return true;
}

void AEGSettlementDirector::Launch()
{
	if (Current != EEGSettlementState::Challenge)
	{
		return;
	}
	Current = EEGSettlementState::InFlight;
	Projectile->SetWorldLocationAndRotation(From, (To - From).Rotation());
	Effect(EGTags::GameplayCueCombatProjectile, From, Projectile);
	if (Audio.IsValid())
	{
		Audio->Play(TEXT("Cast"), Cast<USoundBase>(EGGameData::Resolve(TEXT("SW_Whoosh")).ResolveObject()),
					EEGAudioBus::Effects, .42f);
	}
}

void AEGSettlementDirector::Strike()
{
	if (Current != EEGSettlementState::InFlight)
	{
		return;
	}
	++HitCount;
	Current = EEGSettlementState::Impact;
	Projectile->SetWorldLocation(To);
	Effect(EGTags::GameplayCueCombatHitCrit, To);
	auto& Loser = bPlayerWon ? Hostile : Friendly;
	Loser.PlayClip(Cast<UAnimSequence>(
		EGGameData::Resolve(bPlayerWon ? TEXT("A_Corruption_Hit") : TEXT("A_Elysia_Hit")).ResolveObject()));
	if (Audio.IsValid())
	{
		Audio->Play(TEXT("Strike"), Cast<USoundBase>(EGGameData::Resolve(TEXT("SW_impact_star")).ResolveObject()),
					EEGAudioBus::Effects, .5f);
		Audio->PlayBank(bPlayerWon ? TEXT("CorruptionDefeatVoices") : TEXT("ElysiaDefeatVoices"), EEGAudioBus::Voice);
	}
}

void AEGSettlementDirector::Tick(float Seconds)
{
	Super::Tick(Seconds);
	if (Sequence && Round.IsValid())
	{
		const double Now = Sequence->GetCurrentTime().AsSeconds();
		if (Now >= ShootAt)
		{
			Launch();
		}
		if (Current == EEGSettlementState::InFlight)
		{
			const double Alpha = FMath::Clamp((Now - ShootAt) / (ImpactAt - ShootAt), 0., 1.);
			Projectile->SetWorldLocation(FMath::Lerp(From, To, Alpha) +
										 FVector::UpVector * FMath::Sin(Alpha * PI) * 255.);
		}
		if (Now >= ImpactAt)
		{
			Strike();
		}
		if (Now >= RecoverAt && Current == EEGSettlementState::Impact)
		{
			Current = EEGSettlementState::Recover;
		}
	}
	Friendly.Update(bPlayerWon && Round.IsValid());
	Hostile.Update(!bPlayerWon && Round.IsValid());
}

void AEGSettlementDirector::ReleasePlayer()
{
	if (IsValid(Sequence))
	{
		Sequence->OnFinished.RemoveAll(this);
		Sequence->OnStop.RemoveAll(this);
		if (Sequence->IsPlaying())
		{
			Sequence->Stop();
		}
	}
	Sequence = nullptr;
	if (IsValid(SequenceActor) && !GetWorld()->bIsTearingDown)
	{
		SequenceActor->SetLifeSpan(.02f);
	}
	SequenceActor = nullptr;
}

void AEGSettlementDirector::Complete()
{
	if (!Round.IsValid() || Current == EEGSettlementState::Complete)
	{
		return;
	}
	Launch();
	Strike();
	Current = EEGSettlementState::Complete;
	const auto Finished = Round;
	Round.Invalidate();
	ReleasePlayer();
	if (!GetWorld()->bIsTearingDown)
	{
		if (auto* Director = GetWorld()->GetSubsystem<UEGRunDirectorSubsystem>())
		{
			Director->FinishSettlement(Finished);
		}
	}
}

bool AEGSettlementDirector::Skip()
{
	if (!Round.IsValid() || !Sequence)
	{
		return false;
	}
	Complete();
	return true;
}

void AEGSettlementDirector::Stop()
{
	Round.Invalidate();
	ReleasePlayer();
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
