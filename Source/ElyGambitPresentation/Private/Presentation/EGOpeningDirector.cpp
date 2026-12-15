#include "Presentation/EGOpeningDirector.h"

#include "Algo/BinarySearch.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Animation/SkeletalMeshActor.h"
#include "Board/EGChessBoard.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EGGameConfigDataAsset.h"
#include "EGHeroDataAsset.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "LevelSequenceActor.h"
#include "Presentation/EGAvatarRig.h"
#include "Presentation/EGCombatAnimInstance.h"
#include "Presentation/EGSceneTiming.h"
#include "Presentation/EGSettlementDirector.h"
#include "Run/EGRunDirectorSubsystem.h"

namespace
{
	void Retire(TObjectPtr<ASkeletalMeshActor>& Actor)
	{
		if (IsValid(Actor) && !Actor->GetWorld()->bIsTearingDown)
		{
			Actor->Destroy();
		}
		Actor = nullptr;
	}

	bool Outside(const USkeletalMeshComponent* Body, const ACameraActor& View)
	{
		if (!Body || !Body->IsRegistered() || Body->Bounds.SphereRadius <= 0.)
		{
			return false;
		}
		const auto* Lens = View.GetCameraComponent();
		const FVector Eye = View.GetActorTransform().InverseTransformPosition(Body->Bounds.Origin);
		const double Radius = Body->Bounds.SphereRadius + 80.;
		if (Eye.X + Radius < 0.)
		{
			return true;
		}
		const double H = FMath::Tan(FMath::DegreesToRadians(Lens->FieldOfView * .5));
		const double V = H / FMath::Max(1., double(Lens->AspectRatio));
		auto ClearPlane = [&](double Coordinate, double Slope)
		{ return FMath::Abs(Coordinate) > FMath::Max(0., Eye.X) * Slope + Radius * FMath::Sqrt(1. + Slope * Slope); };
		return ClearPlane(Eye.Y, H) || ClearPlane(Eye.Z, V);
	}

	// Stay below the branches until the view is lined up with the open south end.
	float UnderCanopy(float Alpha)
	{
		return FMath::SmoothStep(.13f, .245f, Alpha) * (1.f - FMath::SmoothStep(.80f, .98f, Alpha));
	}

	// The fixed world-space title pose, a single clockwise orbit and the original gentle descent.
	void OpeningOrbitCamera(const FVector& Start, const FVector& Target, const FVector& Center,
							const FQuat& StartRotation, const FQuat& TargetRotation, float Alpha, FVector& OutLocation,
							FQuat& OutRotation)
	{
		// Integrate a smooth velocity ramp so the middle arc has a steady angular speed.
		const auto Window = [](float A, float B, float T) { return FMath::SmoothStep(A, B, T); };
		const float U = FMath::Clamp((Alpha - .055f) / .775f, 0.f, 1.f);
		constexpr float Ramp = .26f;
		const auto Integral = [](float T) { return T * T * T * (1.f - .5f * T); };
		const float Progress = U < Ramp			? Ramp * Integral(U / Ramp) / (1.f - Ramp)
							   : U > 1.f - Ramp ? 1.f - Ramp * Integral((1.f - U) / Ramp) / (1.f - Ramp)
												: (U - .5f * Ramp) / (1.f - Ramp);
		const FVector2D From(Start.X - Center.X, Start.Y - Center.Y);
		const FVector2D To(Target.X - Center.X, Target.Y - Center.Y);
		const double StartAngle = FMath::Atan2(From.Y, From.X);
		double Turn = FMath::FindDeltaAngleRadians(StartAngle, FMath::Atan2(To.Y, To.X));
		if (Turn > 0.)
		{
			Turn -= 2. * UE_DOUBLE_PI;
		}
		const double Angle = StartAngle + Turn * Progress;
		const double Outside = FMath::Max(From.Size(), To.Size()) + 200.;
		const double FramingRadius = FMath::Lerp(FMath::Lerp(From.Size(), Outside, Window(.01f, .32f, Progress)),
												 To.Size(), Window(.70f, 1.f, Progress));
		const float Landing = Window(.735f, 1.f, Alpha);
		const float Lift = .86f * Window(0.f, .335f, Alpha) + .14f * Window(0.f, .735f, Alpha);
		const double FramingHeight = FMath::Lerp(Start.Z, Target.Z + 700., Lift) - 700. * Landing;
		// The canopy extends over the centre of the playable grid. Moving inward
		// clears the columns, but the camera must also travel below the foliage.
		const double Inside = Window(.093f, .21f, Alpha) * (1. - Window(.69f, .935f, Alpha));
		const double EntryRadius = FMath::Min(From.Size(), To.Size());
		const double Radius = FMath::Lerp(FramingRadius, EntryRadius * .375, Inside);
		const double Height = FMath::Lerp(FramingHeight, Center.Z + EntryRadius * .64, double(UnderCanopy(Alpha)));
		OutLocation = FVector(Center.X + Radius * FMath::Cos(Angle), Center.Y + Radius * FMath::Sin(Angle), Height);
		// Keep the horizon level. The close-up and the final gameplay lens are
		// authoritative at their endpoints, including any designer-authored roll.
		const FRotator Look = (Center - OutLocation).Rotation();
		const FRotator Aim = FMath::Lerp(StartRotation.Rotator(), Look, Window(.005f, .16f, Alpha));
		OutRotation = FMath::Lerp(Aim, TargetRotation.Rotator(), Landing).Quaternion();
		if (Alpha <= 0.f)
		{
			OutLocation = Start;
			OutRotation = StartRotation;
		}
		if (Alpha >= 1.f)
		{
			OutLocation = Target;
			OutRotation = TargetRotation;
		}
	}
} // namespace

ASkeletalMeshActor* UEGOpeningDirector::CreateDouble(UWorld& World, UEGHeroDataAsset* Form, UAnimSequence* Clip,
													 FVector Location, FVector Facing, float Yaw, float Rate)
{
	if (!Form || !Clip || !Clip->GetSkeleton())
	{
		return nullptr;
	}
	const auto& Profile = Form->PresentationProfile;
	if (!Profile.Mesh.IsValid() || !Clip->GetSkeleton()->IsCompatibleMesh(Profile.Mesh.Get()))
	{
		return nullptr;
	}
	auto* Actor = World.SpawnActor<ASkeletalMeshActor>();
	if (!Actor)
	{
		return nullptr;
	}
	Actor->SetActorEnableCollision(false);
	auto* Body = Actor->GetSkeletalMeshComponent();
	Body->SetMobility(EComponentMobility::Movable);
	const FRotator Aim =
		(Facing - Location).GetSafeNormal2D().Rotation() + Profile.PresentationRotation + FRotator(0, Yaw, 0);
	Actor->SetActorTransform(
		FTransform(Aim, Location, Profile.MeshScale / FMath::Max(.01, FMath::Abs(Profile.MeshScale.Z))));
	FEGAvatarRig Rig;
	if (!Rig.Bind(*Body, *Form))
	{
		Actor->Destroy();
		return nullptr;
	}
	// Evaluate the same AnimGraph as a unit, with the authored standing clip and no action attachments.
	auto* Graph = CastChecked<UEGCombatAnimInstance>(Body->GetAnimInstance());
	Graph->IdleClip = Clip;
	Graph->ResetSourcePose();
	Body->GlobalAnimRateScale = Rate;
	Actor->Tags.Add(TEXT("EG.TitleDouble"));
	return Actor;
}

bool UEGOpeningDirector::ShowTitle(AEGChessBoard& Board)
{
	auto* World = Board.GetWorld();
	const auto* Data = EGGameData::Config();
	if (Current != EEGOpeningState::Dormant || !World || !World->GetFirstPlayerController() || !Data)
	{
		return false;
	}
	const auto& Scene = Data->Title;
	if (!Scene.Landing.IsValid())
	{
		return false;
	}
	const UStaticMeshComponent* Landing = nullptr;
	for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
	{
		auto* Mesh = It->GetStaticMeshComponent();
		if (Mesh && Mesh->GetStaticMesh() == Scene.Landing.Get())
		{
			if (Landing)
			{
				return false;
			}
			Landing = Mesh;
		}
	}
	if (!Landing)
	{
		return false;
	}
	auto Place = [&](FVector Spot)
	{ return Landing->GetComponentTransform().TransformPosition(Spot / Scene.ReferenceScale); };
	const FVector A = Place(Scene.PlayerSpot), B = Place(Scene.RivalSpot);
	PlayerDouble = CreateDouble(*World, Data->PlayerMaster.Get(), Scene.PlayerIdle.Get(), A, B, 0.f, Scene.IdleRate);
	RivalDouble =
		CreateDouble(*World, Data->EnemyMaster.Get(), Scene.RivalIdle.Get(), B, A, Scene.RivalYaw, Scene.IdleRate);
	Moving = World->SpawnActor<ACameraActor>();
	if (!Moving || !PlayerDouble || !RivalDouble)
	{
		Cancel();
		return false;
	}
	Moving->Tags.Add(TEXT("EG.MenuCamera"));
	auto* Lens = Moving->GetCameraComponent();
	Lens->SetFieldOfView(Scene.FieldOfView);
	Lens->SetConstraintAspectRatio(true);
	Lens->AspectRatio = 16.f / 9.f;
	Lens->PostProcessSettings.bOverride_ColorSaturation = true;
	Lens->PostProcessSettings.ColorSaturation = FVector4(.90, .90, .94, 1.);
	Lens->PostProcessSettings.bOverride_VignetteIntensity = true;
	Lens->PostProcessSettings.VignetteIntensity = .28f;
	Lens->PostProcessSettings.bOverride_BloomIntensity = true;
	Lens->PostProcessSettings.BloomIntensity = .18f;
	const FVector Eye = Place(Scene.CameraEye);
	FirstView = FTransform((Place(Scene.CameraTarget) - Eye).Rotation(), Eye);
	Moving->SetActorTransform(FirstView);
	World->GetFirstPlayerController()->SetViewTarget(Moving);
	Current = EEGOpeningState::Title;
	UE_LOG(LogTemp, Display, TEXT("EG title ready on authored landing. Eye=%s FOV=%.1f rate=%.2f"), *Eye.ToString(),
		   Lens->FieldOfView, Scene.IdleRate);
	return true;
}

bool UEGOpeningDirector::Begin(AEGChessBoard& Board, ACameraActor& Tactical, AEGSettlementDirector& Stage,
							   ULevelSequence* Timeline, FGuid Campaign)
{
	if (Current != EEGOpeningState::Title || !Campaign.IsValid() || !Timeline || !Moving)
	{
		return false;
	}
	ShowAt = EGSceneTiming::Marker(Timeline, TEXT("Reveal"));
	SettleAt = EGSceneTiming::Marker(Timeline, TEXT("Settle"));
	if (ShowAt <= 0. || SettleAt <= ShowAt)
	{
		return false;
	}
	Masters = &Stage;
	if (!PrepareWalk(Board, EGGameData::Config()->Title))
	{
		return false;
	}
	FMovieSceneSequencePlaybackSettings Settings;
	Settings.bDisableCameraCuts = true;
	ALevelSequenceActor* Spawned = nullptr;
	Player = ULevelSequencePlayer::CreateLevelSequencePlayer(Board.GetWorld(), Timeline, Settings, Spawned);
	SequenceActor = Spawned;
	if (!Player || Player->GetDuration().AsSeconds() < SettleAt)
	{
		return false;
	}
	Destination = &Tactical;
	Focus = Board.GetActorLocation();
	Run = Campaign;
	Current = EEGOpeningState::Orbit;
	Player->OnFinished.AddDynamic(this, &ThisClass::Complete);
	Player->OnStop.AddDynamic(this, &ThisClass::Complete);
	Player->Play();
	return true;
}

void UEGOpeningDirector::MoveCamera(double Time)
{
	const auto* End = Destination.Get();
	const float Alpha = FMath::Clamp(float(Time / SettleAt), 0.f, 1.f);
	FVector Eye;
	FQuat Rotation;
	OpeningOrbitCamera(FirstView.GetLocation(), End->GetActorLocation(), Focus, FirstView.GetRotation(),
					   End->GetActorQuat(), Alpha, Eye, Rotation);
	Moving->SetActorLocationAndRotation(Eye, Rotation);
	auto* Lens = Moving->GetCameraComponent();
	const auto* Target = End->GetCameraComponent();
	const float FramingFOV =
		FMath::Lerp(EGGameData::Config()->Title.FieldOfView, Target->FieldOfView, FMath::SmoothStep(0.f, 1.f, Alpha));
	// Widen the moving lens while the lower arc is close to the board.
	Lens->SetFieldOfView(FMath::Lerp(FramingFOV, FMath::Max(FramingFOV, 94.f), UnderCanopy(Alpha)));
	if (Alpha >= .86f)
	{
		Lens->SetConstraintAspectRatio(Target->bConstrainAspectRatio);
		Lens->PostProcessSettings = Target->PostProcessSettings;
		Lens->PostProcessBlendWeight = Target->PostProcessBlendWeight * FMath::SmoothStep(.86f, 1.f, Alpha);
	}
	else
	{
		Lens->PostProcessBlendWeight = 1.f - FMath::SmoothStep(.12f, .86f, Alpha);
	}
}

bool UEGOpeningDirector::PrepareWalk(AEGChessBoard& Board, const FEGTitleScene& Scene)
{
	auto* Body = Masters->StationBody(false);
	Station = Body->GetComponentTransform();
	for (auto* Clip : {Scene.Approach.Get(), Scene.ApproachStop.Get()})
	{
		if (!Clip || Clip->GetPlayLength() <= 0.f || !Clip->GetSkeleton() ||
			!Clip->GetSkeleton()->IsCompatibleMesh(Body->GetSkeletalMeshAsset()))
		{
			return false;
		}
	}
	auto Landing = [&](float Offset)
	{
		auto Point = Board.GetActorTransform().TransformPosition(FVector(0, Board.Extent().Y + Offset, 0));
		Point.Z = Station.GetLocation().Z;
		return Point;
	};
	const FVector Start = Landing(Scene.LandingOffset), Curve = Landing(Scene.ApproachOffset);
	const FVector Final = Station.GetLocation() - Curve;
	const FVector Stop =
		Station.GetLocation() - Final.GetSafeNormal2D() * FMath::Min(double(Scene.BrakeDistance), Final.Size2D() * .7);
	// Arc-length samples avoid sliding feet through the bend at the inner rail.
	constexpr int32 Samples = 64;
	for (int32 Step = 0; Step <= Samples; ++Step)
	{
		const double T = double(Step) / Samples;
		const FVector Point = FMath::Lerp(FMath::Lerp(Start, Curve, T), FMath::Lerp(Curve, Stop, T), T);
		Distances.Add(Step ? Distances.Last() + FVector::Dist2D(Path.Last(), Point) : 0.);
		Path.Add(Point);
	}
	Body->SetWorldLocationAndRotation(Start,
									  (Curve - Start).Rotation() +
										  EGGameData::Config()->EnemyMaster->PresentationProfile.PresentationRotation);
	return Body->GetAnimInstance() && Distances.Last() > 0.;
}

bool UEGOpeningDirector::Walk(double Time, const FEGTitleScene& Scene)
{
	auto* Body = Masters->StationBody(false);
	auto* Graph = Body->GetAnimInstance();
	if (!Graph)
	{
		return false;
	}
	const auto Yaw = EGGameData::Config()->EnemyMaster->PresentationProfile.PresentationRotation;
	const double Speed = Scene.StepSpeed * Scene.MasterScale;
	const double Travel = Distances.Last() / Speed;
	if (Current == EEGOpeningState::Orbit)
	{
		// No on-camera rescaling. The near and far actors both have to clear the frustum.
		if (!Outside(RivalDouble->GetSkeletalMeshComponent(), *Moving) || !Outside(Body, *Moving))
		{
			return true;
		}
		const int32 Loops = FMath::CeilToInt(Travel / Scene.Approach->GetPlayLength()) + 2;
		if (!Graph->PlaySlotAnimationAsDynamicMontage(Scene.Approach.Get(), TEXT("DefaultSlot"), .2f, .2f, 1.f, Loops))
		{
			return false;
		}
		Retire(RivalDouble);
		Masters->Expose(false, false);
		WalkStart = Time;
		Current = EEGOpeningState::Walking;
		UE_LOG(LogTemp, Display, TEXT("EG title handoff elapsed=%.3f source=outside destination=outside scale=%.2f"),
			   Time, Body->GetComponentScale().Z);
	}
	const double Elapsed = Time - WalkStart;
	if (Current == EEGOpeningState::Walking)
	{
		const double Distance = FMath::Min(Elapsed * Speed, Distances.Last());
		const int32 Step = FMath::Clamp(Algo::LowerBound(Distances, Distance), 1, Distances.Num() - 1);
		const double T = (Distance - Distances[Step - 1]) / FMath::Max(.001, Distances[Step] - Distances[Step - 1]);
		Body->SetWorldLocationAndRotation(FMath::Lerp(Path[Step - 1], Path[Step], T),
										  (Path[Step] - Path[Step - 1]).Rotation() + Yaw);
		if (Elapsed < Travel)
		{
			return true;
		}
		auto* Stop = Scene.ApproachStop.Get();
		if (!Graph->PlaySlotAnimationAsDynamicMontage(Stop, TEXT("DefaultSlot"), .7f, .4f,
													  Stop->GetPlayLength() / Scene.BrakeSeconds))
		{
			return false;
		}
		Current = EEGOpeningState::Braking;
	}
	if (Current == EEGOpeningState::Braking)
	{
		auto* Stop = Scene.ApproachStop.Get();
		const double Seconds = Elapsed - Travel;
		const float Alpha = FMath::Clamp(float(Seconds / Scene.BrakeSeconds), 0.f, 1.f);
		static const FName Curve(TEXT("OpeningApproachProgress"));
		const float Motion = Stop->HasCurveData(Curve, false)
								 ? FMath::Clamp(Stop->EvaluateCurveData(
													Curve, FAnimExtractContext(Alpha * Stop->GetPlayLength()), false),
												0.f, 1.f)
								 : Alpha;
		const auto Tangent = (Station.GetLocation() - Path.Last()).Rotation();
		const auto Aim =
			FQuat::Slerp((Tangent + Yaw).Quaternion(), Tangent.Quaternion(), EGSceneTiming::Blend(Seconds, 0., .7));
		const auto Face = FQuat::Slerp(Aim, Station.GetRotation(),
									   EGSceneTiming::Blend(Seconds, Scene.BrakeSeconds - .4, Scene.BrakeSeconds));
		Body->SetWorldLocationAndRotation(FMath::Lerp(Path.Last(), Station.GetLocation(), Motion), Face);
		if (Alpha >= 1.f)
		{
			Body->SetWorldTransform(Station);
			Current = EEGOpeningState::Settling;
			UE_LOG(LogTemp, Display, TEXT("EG title walk complete elapsed=%.3f"), Time);
		}
	}
	return true;
}

void UEGOpeningDirector::Advance()
{
	if (!Player || !Moving || !Destination.IsValid() || !Masters.IsValid())
	{
		return;
	}
	const double Seconds = Player->GetCurrentTime().AsSeconds();
	MoveCamera(Seconds);
	if (Seconds < ShowAt)
	{
		return;
	}
	if (PlayerDouble && Outside(PlayerDouble->GetSkeletalMeshComponent(), *Moving))
	{
		Retire(PlayerDouble);
		Masters->Expose(true, !Outside(Masters->StationBody(true), *Moving));
	}
	if (Current != EEGOpeningState::Settling && !Walk(Seconds, EGGameData::Config()->Title))
	{
		UE_LOG(LogTemp, Error, TEXT("The opening walk montage could not play"));
		Dock();
	}
}

void UEGOpeningDirector::Dock()
{
	Retire(PlayerDouble);
	Retire(RivalDouble);
	if (Masters.IsValid())
	{
		auto* Body = Masters->StationBody(false);
		if (auto* Graph = Body->GetAnimInstance())
		{
			Graph->Montage_Stop(0.f);
		}
		Body->SetWorldTransform(Station);
		Masters->Reveal();
	}
	Current = EEGOpeningState::Settling;
}

void UEGOpeningDirector::ResetPlayer()
{
	if (IsValid(Player))
	{
		Player->OnFinished.RemoveAll(this);
		Player->OnStop.RemoveAll(this);
		if (Player->IsPlaying())
		{
			Player->Stop();
		}
	}
	Player = nullptr;
	Retire(PlayerDouble);
	Retire(RivalDouble);
	if (IsValid(Moving) && !Moving->GetWorld()->bIsTearingDown)
	{
		if (auto* PC = Moving->GetWorld()->GetFirstPlayerController();
			PC && PC->GetViewTarget() == Moving && Destination.IsValid())
		{
			PC->SetViewTarget(Destination.Get());
		}
		Moving->Destroy();
	}
	Moving = nullptr;
	// OnFinished fires from RunLatentActions. Leave the sequence's tick manager alive until it unwinds.
	if (IsValid(SequenceActor) && !SequenceActor->GetWorld()->bIsTearingDown)
	{
		SequenceActor->SetLifeSpan(.05f);
	}
	SequenceActor = nullptr;
	Destination.Reset();
	Masters.Reset();
	Path.Reset();
	Distances.Reset();
}

void UEGOpeningDirector::Complete()
{
	if (!Run.IsValid())
	{
		return;
	}
	// A LevelSequenceActor can stop during EndPlay before world subsystems get their shutdown callback.
	// Leave teardown to Cancel. A torn-down session must never advance to preparation.
	if (const UWorld* OwnerWorld = GetTypedOuter<UWorld>(); !OwnerWorld || OwnerWorld->bIsTearingDown)
	{
		Run.Invalidate();
		Current = EEGOpeningState::Cancelled;
		return;
	}
	if (Current != EEGOpeningState::Settling || PlayerDouble || RivalDouble)
	{
		UE_LOG(LogTemp, Error, TEXT("Opening ended before both masters reached their stations"));
		Dock();
	}
	Current = EEGOpeningState::Complete;
	const auto Id = Run;
	Run.Invalidate();
	auto* World = Destination.IsValid() ? Destination->GetWorld() : nullptr;
	ResetPlayer();
	if (World && !World->bIsTearingDown)
	{
		if (auto* Director = World->GetSubsystem<UEGRunDirectorSubsystem>())
		{
			Director->FinishOpening(Id);
		}
	}
}

bool UEGOpeningDirector::Skip()
{
	if (!Player || !Run.IsValid())
	{
		return false;
	}
	Dock();
	Complete();
	return true;
}

void UEGOpeningDirector::Cancel()
{
	Current = EEGOpeningState::Cancelled;
	Run.Invalidate();
	ResetPlayer();
}
