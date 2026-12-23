#include "Presentation/EGCombatCue.h"
#include "Presentation/EGFlightArc.h"
#include "Presentation/EGStroke.h"

#include "Board/EGChessUnit.h"
#include "Board/EGBoardNavigationSubsystem.h"
#include "Board/EGChessBoard.h"
#include "AbilitySystemComponent.h"
#include "EGGameplayTags.h"
#include "Combat/EGBattleSubsystem.h"
#include "Combat/EGCombatObject.h"
#include "Components/SceneComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Misc/App.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"

namespace
{
	FVector Ground(AActor* Actor)
	{
		if (const auto* Unit = Cast<AEGChessUnit>(Actor))
		{
			return Unit->GroundPosition();
		}
		return Actor->GetActorLocation();
	}

	const FName FlightVector(TEXT("User.Flight"));
	const FName BeamVector(TEXT("User.BeamOffset"));

	// The actor owning the transient Niagara component also owns this cosmetic
	// child. A component never changes the shooter's collision or replication.
	UStaticMeshComponent* CreateFlightMesh(UNiagaraComponent& System, UStaticMesh& Mesh, const FLinearColor& Inlay)
	{
		auto* Body = NewObject<UStaticMeshComponent>(System.GetOwner(), NAME_None, RF_Transient);
		Body->SetMobility(EComponentMobility::Movable);
		Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Body->SetGenerateOverlapEvents(false);
		Body->SetCanEverAffectNavigation(false);
		Body->SetCastShadow(false);
		Body->SetStaticMesh(&Mesh);
		// Packed once per spawn on the shared master. No dynamic material
		// instances, ticked parameters or texture lookup on the projectile.
		Body->SetDefaultCustomPrimitiveDataVector4f(0, FVector4f(Inlay.R, Inlay.G, Inlay.B, Inlay.A));
		Body->SetupAttachment(&System);
		Body->RegisterComponentWithWorld(System.GetWorld());
		return Body;
	}

	bool LaunchPoint(AActor* Actor, const TArray<FName>& Sockets, int32 Index, USceneComponent*& Mesh, FName& Socket)
	{
		const auto* Unit = Cast<AEGChessUnit>(Actor);
		if (!Unit || Sockets.IsEmpty() || !IsValid(Unit->GetMesh()) || !Unit->GetMesh()->IsRegistered())
		{
			return false;
		}
		Mesh = Unit->GetMesh();
		Socket = Sockets[FMath::Max(0, Index) % Sockets.Num()];
		return !Socket.IsNone() && Mesh->DoesSocketExist(Socket);
	}
} // namespace

void UEGCueWorldSubsystem::FPlayback::Unlink()
{
	if (ContactHandle.IsValid())
	{
		const auto* OriginComponent = Anchor.Get();
		if (auto* Shot = OriginComponent ? Cast<AEGCombatProjectile>(OriginComponent->GetOwner()) : nullptr)
		{
			Shot->ForgetContact(ContactHandle);
		}
		ContactHandle.Reset();
	}
	Anchor.Reset();
	bLinked = false;
}

void UEGCueWorldSubsystem::OnContact(const AEGCombatProjectile& Source)
{
	for (FPlayback& Entry : Playback)
	{
		if (!Entry.ContactHandle.IsValid() || Entry.Anchor.Get() != Source.GetRootComponent() ||
			Entry.Round != Source.Round() || !Entry.Body.IsValid() || !Entry.UpdateGeometry()) continue;
		Entry.ContactScale = Entry.Body->GetComponentScale();
		Entry.Unlink();
		Entry.ContactFrame = GFrameCounter;
		Entry.Remaining = Entry.Hold;
		// The dedicated accents touch the surface at the actual victim, even
		// when the long brush stroke had to advance its tail to stay in budget.
		if (auto* Stamp = Entry.ContactTemplate.Get(); Stamp && Entry.Endpoint.IsValid())
		{
			const FVector Surface = Ground(Entry.Endpoint.Get()) + FVector::UpVector * 5.;
			Entry.ContactEffect = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
				GetWorld(), Stamp, Surface, FRotator::ZeroRotator, FVector::OneVector, true, true, ENCPoolMethod::None, false);
		}
		Entry.Endpoint.Reset();
		// A stroke owns a single observer on its own source. Broadcast last,
		// without retaining or iterating the playback array across callbacks.
		OnStrokeImpact.Broadcast(Entry.Notification, Entry.Effect.Get(), Entry.Hold, Entry.ContactEffect.Get());
		return;
	}
}

void UEGCueWorldSubsystem::FPlayback::FadeStroke() const
{
	if (auto* Mesh = Body.Get())
	{
		const double Weight = EGStroke::Fade(1. - Remaining / Hold);
		Mesh->SetWorldScale3D(ContactScale * FVector(1., Weight, FMath::Min(1., Weight)));
	}
}

void UEGCueWorldSubsystem::FPlayback::Release()
{
	Unlink();
	if (auto* Response = ContactEffect.Get()) Response->DeactivateImmediate();
	if (auto* Mesh = Body.Get()) Mesh->DestroyComponent();
}

bool UEGCueWorldSubsystem::FPlayback::HasRequiredState() const
{
	if (!RequiredState.IsValid()) return true;
	const auto* Owner = Cast<AEGChessUnit>(Endpoint.Get());
	const auto* ASC = Owner ? Owner->GetAbilitySystemComponent() : nullptr;
	return ASC && Owner->IsFighting() && Owner->Round() == Round && ASC->HasMatchingGameplayTag(RequiredState);
}

bool UEGCueWorldSubsystem::FPlayback::UpdateGeometry()
{
	auto* Comp = Effect.Get();
	auto* OriginComponent = Anchor.Get();
	if (!Comp || !OriginComponent || !OriginComponent->IsRegistered())
	{
		return false;
	}
	if (Origin == EEGEffectOrigin::Beam)
	{
		const auto* From = Cast<AEGChessUnit>(OriginComponent->GetOwner());
		const auto* To = Cast<AEGChessUnit>(Endpoint.Get());
		if (!From || !To || !To->IsFighting() || (bLiveStart && !From->IsFighting()) ||
			From->Round() != Round || To->Round() != Round)
		{
			return false;
		}
		const FVector Delta = To->GroundPosition() - From->GroundPosition();
		Comp->SetWorldLocation(From->GroundPosition() + LaunchOffset);
		Comp->SetVariableVec3(BeamVector, Delta);
		return !Delta.IsNearlyZero();
	}
	if (Origin == EEGEffectOrigin::Flight)
	{
		FVector At = OriginComponent->GetComponentLocation();
		FVector Direction = OriginComponent->GetForwardVector();
		if (const auto* Shot = Cast<AEGCombatProjectile>(OriginComponent->GetOwner()))
		{
			// Socket correction decays to zero at the authoritative target and arrival time.
			const float Span = FMath::Max(.001f, Shot->Duration() - LaunchAge);
			const float T = FMath::Clamp((Shot->Age() - LaunchAge) / Span, 0.f, 1.f);
			if (Path == EEGShotPath::Ballistic)
			{
				const auto Arc = EGFlightArc::Evaluate(Start, Shot->Aim(), T, 90. + ArcLift);
				At = Arc.Location;
				Direction = Arc.Tangent;
			}
			else
			{
				auto* Mesh = Body.Get();
				if (!Mesh || !Mesh->GetStaticMesh()) return false;
				const auto Stroke = EGStroke::Evaluate(Path, Start, Shot->Aim(), T, SpanLimit, Elapsed * Spin);
				const double Extent = Mesh->GetStaticMesh()->GetBounds().BoxExtent.X;
				if (Extent < 1.) return false;
				const double Scale = Comp->GetComponentScale().X;
				Mesh->SetWorldScale3D(FVector(FMath::Max(.0001, Stroke.Length / (2. * Extent)),
											Stroke.Width * Scale, Scale * FMath::Min(1., Stroke.Width)));
				At = Stroke.Center;
				Direction = Stroke.Axis;
			}
		}
		else
		{
			// Directional (piercing) arrows keep their simulated lane after leaving the hand.
			const double Distance = (At - Start).Size();
			At += LaunchOffset * FMath::Clamp(1. - Distance / 350., 0., 1.);
		}
		Comp->SetWorldLocation(At);
		const FVector Axis = Direction.GetSafeNormal(SMALL_NUMBER, FVector::ForwardVector);
		Comp->SetVariableVec3(FlightVector, Axis);
		if (auto* Mesh = Body.Get())
		{
			// Use the analytic tangent even when a low frame rate skips the apex.
			const double Roll = Elapsed * Spin;
			if (Path == EEGShotPath::Paint)
			{
				Mesh->SetWorldRotation(Axis.ToOrientationQuat());
			}
			else if (BankLimit > 0.f && !bInPlane)
			{
				const auto* Controller = Mesh->GetWorld()->GetFirstPlayerController();
				const auto* Camera = Controller ? Controller->PlayerCameraManager.Get() : nullptr;
				const FVector Eye = Camera ? (Camera->GetCameraLocation() - At).GetSafeNormal() : FVector::UpVector;
				Mesh->SetWorldRotation(EGFlightArc::WingFrame(Axis, Eye, Roll, BankLimit));
			}
			else
			{
				const FQuat Twist(bInPlane ? FVector::UpVector : FVector::ForwardVector, FMath::DegreesToRadians(Roll));
				Mesh->SetWorldRotation(Axis.ToOrientationQuat() * Twist);
			}
		}
	}
	return true;
}

UNiagaraComponent* UEGCueWorldSubsystem::Spawn(AActor& Target, FGameplayTag Cue, const FEGCueAppearance& Look,
											   const FGameplayCueParameters& Params, bool bContinuous)
{
	auto* World = GetWorld();
	if (!Look.System || !World || World->bIsTearingDown || !World->IsGameWorld() || !FApp::CanEverRender())
	{
		return nullptr;
	}
	if (Look.SignetMotion != EEGSignetMotion::None)
	{
		return EmitSignet(Target, Cue, Look, Params);
	}
	// The signet owns its evade burst. Playing the stock flash as well would obscure the silhouette.
	if (Cue == EGTags::GameplayCueCombatEvade)
	{
		const auto* Unit = Cast<AEGChessUnit>(&Target);
		if (Unit && Unit->GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateRewardEvasion))
		{
			return nullptr;
		}
	}
	auto* Instigator = Params.Instigator.IsValid() ? Params.Instigator.Get() : &Target;
	auto* Anchor = Params.TargetAttachComponent.Get();
	const auto* Unit = Cast<AEGChessUnit>(&Target);
	auto* Shot = Anchor ? Cast<AEGCombatProjectile>(Anchor->GetOwner()) : nullptr;
	const bool bStroke = Look.ShotPath != EEGShotPath::Ballistic;
	if (bStroke && (!Shot || !Shot->Source() || Look.Origin != EEGEffectOrigin::Flight || !Look.FlightMesh ||
					!Look.bFollow || bContinuous || Look.SpanLimit <= 0.f || Look.SpanLimit > 1250.f ||
					Look.ContactHold <= 0.f || Look.ContactHold > .25f || Look.WhileActive.IsValid()))
	{
		return nullptr;
	}
	const bool bBeam = Look.Origin == EEGEffectOrigin::Beam;
	const bool bFlight = Look.Origin == EEGEffectOrigin::Flight;
	const bool bWorldAxes = bBeam || bFlight || Look.Origin == EEGEffectOrigin::Weapon;
	USceneComponent* LaunchMesh = nullptr;
	FName Socket = NAME_None;
	FVector Point = Params.Location;
	FRotator Basis = Instigator->GetActorRotation();
	double Magnitude = FMath::Abs(Params.RawMagnitude);
	FVector Offset = FVector::ZeroVector;
	switch (Look.Origin)
	{
		case EEGEffectOrigin::Board:
		{
			const auto* Navigation = World->GetSubsystem<UEGBoardNavigationSubsystem>();
			const auto* Board = Navigation ? Navigation->Board() : nullptr;
			if (!Board) return nullptr;
			Basis = Board->GetActorRotation();
			Magnitude = Board->Extent().X;
			break;
		}
		case EEGEffectOrigin::Weapon:
			if (!LaunchPoint(&Target, Look.Sockets, FMath::RoundToInt(Params.RawMagnitude), Anchor, Socket))
			{
				return nullptr;
			}
			LaunchMesh = Anchor;
			Point = Anchor->GetSocketLocation(Socket);
			break;
		case EEGEffectOrigin::Flight:
		{
			if (!IsValid(Anchor))
			{
				return nullptr;
			}
			Point = Anchor->GetComponentLocation();
			if (Look.ShotPath == EEGShotPath::Paint)
			{
				// Place the lowermost pigment above the board without tilting the brushwork towards the camera.
				Point = Ground(Shot->Source());
				Point.Z += Look.FlightMesh->GetBounds().BoxExtent.Z * Look.Scale + 5.;
			}
			else if (Look.ShotPath == EEGShotPath::Skyfall)
			{
				Point = Shot->Aim() + FVector::UpVector * Look.SpanLimit;
			}
			else if (!Look.Sockets.IsEmpty())
			{
				auto* Actor = Shot && Shot->Launcher() ? Shot->Launcher() : Instigator;
				if (!LaunchPoint(Actor, Look.Sockets, Shot ? Shot->VolleyIndex() : 0, LaunchMesh, Socket))
				{
					return nullptr;
				}
				Offset = LaunchMesh->GetSocketLocation(Socket) - Point;
				Point += Offset;
			}
			break;
		}
		case EEGEffectOrigin::Beam:
			if (!IsValid(Anchor) || !IsValid(Anchor->GetOwner()) || Anchor->GetOwner() == &Target)
			{
				return nullptr;
			}
			Point = Ground(Anchor->GetOwner());
			Offset.Z = Look.Height;
			break;
		case EEGEffectOrigin::Caster:
			Anchor = Instigator->GetRootComponent();
			Point = Ground(Instigator);
			break;
		case EEGEffectOrigin::Floor:
			Point.Z = Ground(&Target).Z;
			break;
		case EEGEffectOrigin::Body:
			Anchor = Target.GetRootComponent();
			Point = Ground(&Target);
			break;
		case EEGEffectOrigin::Attachment:
			if (!IsValid(Anchor))
			{
				Anchor = Target.GetRootComponent();
			}
			Point = Anchor->GetComponentLocation();
			break;
		default:
			break;
	}
	Point.Z += Look.Height;
	if (Point.ContainsNaN())
	{
		return nullptr;
	}
	const auto Scale =
		Look.Scale * (Look.ReferenceRadius > 0.f
						  ? FMath::Clamp(float(Magnitude / Look.ReferenceRadius), .1f, 8.f)
						  : 1.f);
	const FRotator Aim = bWorldAxes ? FRotator::ZeroRotator
						: Anchor && Look.Origin == EEGEffectOrigin::Attachment ? Anchor->GetComponentRotation()
																			   : Basis;
	auto* Template = Look.AlliedSystem && Unit && Unit->Team() == EEGTeam::Allies
						 ? Look.AlliedSystem.Get()
						 : Look.System.Get();
	auto* System = UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, Template, Point, Aim, FVector(Scale), true,
																 false, ENCPoolMethod::None, false);
	if (!System)
	{
		return nullptr;
	}
	const bool bTrack = bBeam || bFlight;
	const bool bAttach = !bTrack && Look.bFollow && IsValid(Anchor) && Anchor->IsRegistered();
	if (bAttach)
	{
		// SpawnSystemAtLocation starts with all three axes absolute. Follow position only.
		// Rotation stays in world space and imported rigs cannot contribute their 100x bone scale.
		System->SetAbsolute(false, true, true);
		if (!System->AttachToComponent(Anchor, FAttachmentTransformRules::KeepWorldTransform, Socket))
		{
			System->DestroyComponent();
			return nullptr;
		}
	}
	FPlayback Entry;
	Entry.Effect = System;
	if (bFlight && Look.FlightMesh)
	{
		Entry.Body = CreateFlightMesh(*System, *Look.FlightMesh, Look.Inlay);
		Entry.Spin = Look.SpinDegreesPerSecond;
		Entry.BankLimit = Look.BankLimitDegrees;
		Entry.ArcLift = Look.ArcLift;
		Entry.Path = Look.ShotPath;
		Entry.ContactTemplate = Look.ContactSystem;
		Entry.SpanLimit = Look.SpanLimit;
		Entry.Hold = Look.ContactHold;
		Entry.bInPlane = Look.bSpinInPlane;
	}
	Entry.Anchor = Anchor;
	Entry.bLinked = bAttach || bTrack;
	Entry.Origin = Look.Origin;
	Entry.Round = Unit ? Unit->Round() : FGuid();
	Entry.Start = bFlight && !Shot ? Point - Offset : Point;
	Entry.LaunchOffset = Offset;
	Entry.Endpoint = &Target;
	Entry.RequiredState = Look.WhileActive;
	Entry.Notification = Cue;
	// The simulation may have stepped past a delayed muzzle time. Start on the muzzle even then.
	Entry.LaunchAge = Shot ? Shot->Age() : 0.f;
	if (const auto* From = bBeam ? Cast<AEGChessUnit>(Anchor->GetOwner()) : nullptr)
	{
		// A lethal hit can legitimately spark a last discharge from an already eliminated unit.
		Entry.bLiveStart = From->IsFighting();
	}
	Entry.Remaining = bContinuous ? -1.f : FMath::Max(.05f, Look.Lifetime);
	if ((bTrack && !Entry.UpdateGeometry()) || !Entry.HasRequiredState())
	{
		Entry.Release();
		System->DestroyComponent();
		return nullptr;
	}
	if (Entry.RequiredState.IsValid())
	{
		for (int32 I = Playback.Num() - 1; I >= 0; --I)
		{
			FPlayback& Existing = Playback[I];
			if (Existing.Endpoint != Entry.Endpoint || Existing.Notification != Cue ||
				Existing.RequiredState != Entry.RequiredState) continue;
			Existing.Release();
			auto* Previous = Existing.Effect.Get();
			Playback.RemoveAtSwap(I);
			if (Previous) Previous->DeactivateImmediate();
		}
	}
	if (bStroke)
	{
		Entry.ContactHandle = Shot->ObserveContact(
			AEGCombatProjectile::FConfirmedContact::FDelegate::CreateUObject(this, &UEGCueWorldSubsystem::OnContact));
	}
	System->Activate(true);
	Playback.Add(Entry);
	OnSpawn.Broadcast(Cue, System, LaunchMesh, Socket);
	return System;
}

void UEGCueWorldSubsystem::Tick(float DeltaSeconds)
{
	if (Playback.IsEmpty())
	{
		return;
	}
	auto* Battle = GetWorld()->GetSubsystem<UEGBattleSubsystem>();
	const bool bSuspended = Battle && Battle->Suspended();
	for (int32 I = Playback.Num() - 1; I >= 0; --I)
	{
		FPlayback& Entry = Playback[I];
		auto* System = Entry.Effect.Get();
		if (!System)
		{
			Entry.Release();
			Playback.RemoveAtSwap(I);
			continue;
		}
		if (bSuspended != Entry.bFrozen)
		{
			Entry.bFrozen = bSuspended;
			System->SetPaused(bSuspended);
			if (auto* Response = Entry.ContactEffect.Get()) Response->SetPaused(bSuspended);
		}
		if (!bSuspended) Entry.Elapsed += DeltaSeconds;
		const bool bResonating = Entry.ContactFrame != MAX_uint64;
		const bool bExpired = bResonating
			? EGStroke::AdvanceContact(Entry.Remaining, Entry.ContactFrame, GFrameCounter, DeltaSeconds, bSuspended)
			: !bSuspended && Entry.Remaining >= 0.f && (Entry.Remaining -= DeltaSeconds) <= 0.f;
		if (bExpired || !Entry.TracksFighters() || !Entry.HasRequiredState() || (Entry.bLinked && (!Entry.Anchor.IsValid() || (!bSuspended && !Entry.UpdateGeometry()))) ||
			(Entry.Round.IsValid() && (!Battle || Entry.Round != Battle->RoundId())))
		{
			Entry.Release();
			Playback.RemoveAtSwap(I);
			System->DeactivateImmediate();
		}
		else if (!bSuspended && Entry.IsHeld())
		{
			Entry.SampleSignet();
		}
		else if (!bSuspended && bResonating)
		{
			Entry.FadeStroke();
		}
	}
}

void UEGCueWorldSubsystem::ClearRound()
{
	auto Old = MoveTemp(Playback);
	for (auto& Entry : Old)
	{
		Entry.Release();
		if (auto* System = Entry.Effect.Get())
		{
			System->DeactivateImmediate();
		}
	}
}

void UEGCueWorldSubsystem::Deinitialize()
{
	OnSpawn.Clear();
	OnStrokeImpact.Clear();
	ClearRound();
	Super::Deinitialize();
}

TStatId UEGCueWorldSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UEGCueWorldSubsystem, STATGROUP_Tickables);
}

bool UEGCombatBurst::OnExecute_Implementation(AActor* Target, const FGameplayCueParameters& Parameters) const
{
	if (!IsValid(Target) || !Target->GetWorld())
	{
		return false;
	}
	if (auto* View = Target->GetWorld()->GetSubsystem<UEGCueWorldSubsystem>())
	{
		return View->Spawn(*Target, GameplayCueTag, Appearance, Parameters, false) != nullptr;
	}
	return false;
}

AEGCombatZone::AEGCombatZone()
{
	bAutoDestroyOnRemove = true;
	bUniqueInstancePerInstigator = true;
	bUniqueInstancePerSourceObject = true;
	bReplicates = false;
}

bool AEGCombatZone::WhileActive_Implementation(AActor* Target, const FGameplayCueParameters& Parameters)
{
	if (!IsValid(Target) || !GetWorld())
	{
		return false;
	}
	Stop();
	if (auto* View = GetWorld()->GetSubsystem<UEGCueWorldSubsystem>())
	{
		Active = View->Spawn(*Target, GameplayCueTag, Appearance, Parameters, true);
	}
	return IsValid(Active);
}

void AEGCombatZone::Stop()
{
	if (IsValid(Active))
	{
		Active->DeactivateImmediate();
	}
	Active = nullptr;
}

bool AEGCombatZone::OnRemove_Implementation(AActor* Target, const FGameplayCueParameters& Parameters)
{
	Stop();
	return Super::OnRemove_Implementation(Target, Parameters);
}

bool AEGCombatZone::Recycle()
{
	Stop();
	return Super::Recycle();
}

void AEGCombatZone::EndPlay(const EEndPlayReason::Type Reason)
{
	Stop();
	Super::EndPlay(Reason);
}
