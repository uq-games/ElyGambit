#include "Actor/EGBoard.h"

#include "AbilitySystem/EGAttributeSet.h"
#include "Actor/EGBoardORCA.h"
#include "Character/EGChessUnit.h"
#include "Components/CapsuleComponent.h"
#include "Components/EGBattleContextComponent.h"
#include "Components/EGCombatComponent.h"
#include "Components/EGCorruptionCombatComponent.h"
#include "Engine/World.h"
#include "Game/EGChessGameMode.h"
#include "Placement/EGDeploymentBoard.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

namespace
{
constexpr double MaxMovementSubstep = .05;
constexpr float CongestionSeconds = .35f;
constexpr double ContactTolerance = .1;

struct FMovementBody
{
    TWeakObjectPtr<AEGChessUnit> Owner;
    FVector Start;
    FVector Current;
    double Radius;
};

struct FMovementBounds
{
    explicit FMovementBounds(const AEGDeploymentBoard& Board)
        : Basis(Board.GetActorTransform())
        , HalfExtent(.5 * Board.Columns * Board.CellWidth, .5 * Board.Rows * Board.CellDepth)
        , AxisScale(Basis.GetScaledAxis(EAxis::X).Size(), Basis.GetScaledAxis(EAxis::Y).Size())
    {
        AxisScale.X = FMath::Max(.01, AxisScale.X);
        AxisScale.Y = FMath::Max(.01, AxisScale.Y);
    }

    FVector2D Inset(double Radius) const
    {
        return HalfExtent - FVector2D(Radius / AxisScale.X, Radius / AxisScale.Y);
    }

    FVector Clamp(FVector Point, double Radius) const
    {
        const FVector2D Extent = Inset(Radius).ComponentMax(FVector2D::ZeroVector);
        FVector Local = Basis.InverseTransformPosition(Point);
        Local.X = FMath::Clamp(Local.X, -Extent.X, Extent.X);
        Local.Y = FMath::Clamp(Local.Y, -Extent.Y, Extent.Y);
        FVector Result = Basis.TransformPosition(Local);
        Result.Z = Point.Z;
        return Result;
    }

    FTransform Basis;
    FVector2D HalfExtent;
    FVector2D AxisScale;
};

FVector ConstrainPosition(const FMovementBounds& Bounds,
    TConstArrayView<const UEGCorruptionCombatComponent*> Walls, FVector Point, double Radius)
{
    Point = Bounds.Clamp(Point, Radius);
    for (const UEGCorruptionCombatComponent* Wall : Walls)
        Point = Wall->ConstrainPlayerLocation(Point, Radius);
    return Point;
}

void BuildStaticHalfPlanesForUnit(const FMovementBounds& Bounds, const FEGORCAAgent& Agent,
    const FVector& Position, TConstArrayView<const UEGCorruptionCombatComponent*> Walls,
    double DeltaSeconds, TArray<FEGORCALine>& OutLines)
{
    const double ConstraintDistance = FMath::Max3(100., Agent.Radius, Agent.MaxSpeed * DeltaSeconds);
    const auto AddBoundary = [&](const FVector2D& Inward, double Clearance)
    {
        if (!Inward.IsNearlyZero() && Clearance <= ConstraintDistance)
        {
            // Velocity may approach by at most the available clearance in this step.
            // Zero remains feasible even when external motion left the unit outside.
            OutLines.Add({Inward * (-FMath::Max(0., Clearance) / DeltaSeconds),
                FVector2D(Inward.Y, -Inward.X)});
        }
    };
    const FVector Local = Bounds.Basis.InverseTransformPosition(Position);
    const FVector2D Extent = Bounds.Inset(Agent.Radius);
    const FVector2D X = FVector2D(Bounds.Basis.GetUnitAxis(EAxis::X)).GetSafeNormal();
    const FVector2D Y = FVector2D(Bounds.Basis.GetUnitAxis(EAxis::Y)).GetSafeNormal();
    AddBoundary(-X, (Extent.X - Local.X) * Bounds.AxisScale.X);
    AddBoundary(X, (Extent.X + Local.X) * Bounds.AxisScale.X);
    AddBoundary(-Y, (Extent.Y - Local.Y) * Bounds.AxisScale.Y);
    AddBoundary(Y, (Extent.Y + Local.Y) * Bounds.AxisScale.Y);
    for (const UEGCorruptionCombatComponent* Wall : Walls)
    {
        const FVector Contact = Wall->WallContactPoint(Position);
        const FVector Interior = Wall->ConstrainPlayerLocation(Contact, Agent.Radius);
        const FVector2D Inward = FVector2D(Interior - Contact).GetSafeNormal();
        AddBoundary(Inward, FVector2D::DotProduct(FVector2D(Position - Interior), Inward));
    }
}

bool SegmentsConflict(const FVector2D& Start, const FVector2D& End,
    const FVector2D& OtherStart, const FVector2D& OtherEnd, double SeparationSquared)
{
    const FVector2D Relative = Start - OtherStart;
    const FVector2D RelativeEnd = End - OtherEnd;
    const FVector2D Step = RelativeEnd - Relative;
    const double StartSquared = Relative.SizeSquared();
    const double StartDotStep = FVector2D::DotProduct(Relative, Step);
    // Existing overlaps may separate monotonically, including coincident bodies.
    if (StartSquared < SeparationSquared && RelativeEnd.SizeSquared() > StartSquared && StartDotStep >= 0.)
        return false;
    const double StepSquared = Step.SizeSquared();
    const double NearestTime = StepSquared > UE_SMALL_NUMBER ? FMath::Clamp(-StartDotStep / StepSquared, 0., 1.) : 0.;
    return (Relative + NearestTime * Step).SizeSquared() < SeparationSquared;
}

FVector CommitSafeStep(AEGChessUnit& Unit, const FVector& Start, const FVector2D& SolvedVelocity,
    const FMovementBounds& Bounds, TConstArrayView<const UEGCorruptionCombatComponent*> Walls,
    TConstArrayView<FMovementBody> Bodies, const TArray<AEGChessUnit*>& BodyActors, double Radius, double DeltaSeconds)
{
    const FVector2D Step = SolvedVelocity * DeltaSeconds;
    const double BudgetSquared = Step.SizeSquared();
    if (Step.IsNearlyZero())
        return Start;

    FCollisionQueryParams Query(SCENE_QUERY_STAT(EGBoardCombatMove), false, &Unit);
    // Board bodies are checked explicitly below so that already overlapping bodies can separate.
    for (AEGChessUnit* Actor : BodyActors)
        Query.AddIgnoredActor(Actor);
    const auto* Capsule = Unit.GetCapsuleComponent();
    const FCollisionShape Shape = FCollisionShape::MakeCapsule(
        FMath::Max(1., Capsule->GetScaledCapsuleRadius() - ContactTolerance), Capsule->GetScaledCapsuleHalfHeight());

    const auto TryStep = [&](const FVector2D& Offset)
    {
        const FVector Proposed = Start + FVector(Offset, 0.);
        FVector Candidate = ConstrainPosition(Bounds, Walls, Proposed, Radius);
        if (FVector::DistSquared2D(Start, Candidate) > BudgetSquared + UE_KINDA_SMALL_NUMBER)
        {
            // External movement can leave a unit too far beyond an inset to
            // return in one step. Reduce the intrusion without adding distance.
            const double StartError = FVector::DistSquared2D(Start, ConstrainPosition(Bounds, Walls, Start, Radius));
            if (FVector::DistSquared2D(Proposed, Candidate) >= StartError || StartError <= FMath::Square(ContactTolerance))
                return false;
            Candidate = Proposed;
        }
        if (Candidate.ContainsNaN() || Candidate.Equals(Start, UE_KINDA_SMALL_NUMBER))
            return false;

        const double BoardError = FVector::DistSquared2D(Candidate, Bounds.Clamp(Candidate, Radius));
        const bool bInsideBoard = BoardError <= FMath::Square(ContactTolerance);
        if (!bInsideBoard && BoardError >= FVector::DistSquared2D(Start, Bounds.Clamp(Start, Radius)))
            return false;
        for (const UEGCorruptionCombatComponent* Wall : Walls)
        {
            const double WallError = FVector::DistSquared2D(Candidate, Wall->ConstrainPlayerLocation(Candidate, Radius));
            if (WallError > FMath::Square(ContactTolerance) &&
                WallError >= FVector::DistSquared2D(Start, Wall->ConstrainPlayerLocation(Start, Radius)))
                return false;
        }
        for (const FMovementBody& Body : Bodies)
        {
            if (!Body.Owner.IsValid() || Body.Owner.Get() == &Unit)
                continue;
            const double SeparationSquared = FMath::Square(FMath::Max(0., Radius + Body.Radius - ContactTolerance));
            // Check the actual current position and the relative segment of earlier commits.
            if (SegmentsConflict(FVector2D(Start), FVector2D(Candidate), FVector2D(Body.Current), FVector2D(Body.Current), SeparationSquared) ||
                SegmentsConflict(FVector2D(Start), FVector2D(Candidate), FVector2D(Body.Start), FVector2D(Body.Current), SeparationSquared))
                return false;
        }
        if (!Unit.GetCombat()->IsBoardPathClear(Start, Candidate, nullptr, nullptr, nullptr, nullptr,
                &BodyActors, false, bInsideBoard, true) ||
            Unit.GetWorld()->SweepTestByObjectType(Start, Candidate, Capsule->GetComponentQuat(),
                FCollisionObjectQueryParams(ECC_Pawn), Shape, Query))
            return false;
        return Unit.SetActorLocation(Candidate);
    };

    for (const double Fraction : {1., .75, .5, .25})
        if (TryStep(Step * Fraction))
            return Unit.GetActorLocation();
    for (const double Angle : {-35., 35., -70., 70.})
        if (TryStep(Step.GetRotated(Angle)))
            return Unit.GetActorLocation();
    return Start;
}
}

void AEGBoard::SyncMovementRound(FGuid Round)
{
    if (MovementRound != Round)
    {
        for (const auto& [WeakUnit, Move] : CombatMoves)
            if (auto* Unit = WeakUnit.Get(); Unit && Unit->GetCombat()->ReservedTarget == Move.Target)
                Unit->GetCombat()->ClearChase();
        CombatMoves.Reset();
        MovementRound = Round;
    }
}

bool AEGBoard::TrackCombatMove(AEGChessUnit* Unit, AEGChessUnit* Target, bool bSingleStep)
{
    if (!HasAuthority() || !IsValid(LayoutSource) || !IsValid(Unit))
        return false;
    auto* Combat = Unit->GetCombat();
    if (!Combat || !Combat->CanAct() || !UEGCombatComponent::IsSpaceOccupant(Unit) ||
        !Combat->IsBoardPursuitTargetValid(Target) || Combat->HasReachedBoardPursuitTarget(Target))
    {
        CancelCombatMove(Unit);
        return false;
    }
    const auto* Mode = GetWorld()->GetAuthGameMode<AEGChessGameMode>();
    const auto* Battle = Mode ? Mode->BattleRules.Get() : nullptr;
    SyncMovementRound(Battle ? Battle->GetRoundId() : FGuid());

    FCombatMove& Move = CombatMoves.FindOrAdd(Unit);
    const FVector Position = Unit->GetActorLocation();
    if (Move.Target.Get() != Target || Move.bSingleStep != bSingleStep ||
        FVector::DistSquared(Position, Move.LastLocation) > 25.)
    {
        Combat->ClearChase();
        Move = FCombatMove();
        Move.LastLocation = Position;
    }
    Move.Target = Target;
    Move.RequestFrame = GFrameCounter;
    Move.bSingleStep = bSingleStep;
    return true;
}

void AEGBoard::RequestCombatMove(AEGChessUnit* Unit, AEGChessUnit* Target)
{
    if (!TrackCombatMove(Unit, Target, false))
        return;

    TArray<AEGChessUnit*> Movers;
    for (const auto& [WeakUnit, Move] : CombatMoves)
    {
        auto* Other = WeakUnit.Get();
        if (Other && !Move.bSingleStep && GFrameCounter <= Move.RequestFrame + 1 &&
            Move.StuckSeconds < CongestionSeconds && Other->GetCombat()->CanAct() &&
            Other->GetCombat()->IsBoardPursuitTargetValid(Move.Target.Get()) &&
            !Other->GetCombat()->HasReachedBoardPursuitTarget(Move.Target.Get()))
            Movers.Add(Other);
    }
    Unit->GetCombat()->EnsureBoardChasePlan(Target, &Movers);
}

bool AEGBoard::HasCombatMove(const AEGChessUnit* Unit) const
{
    const FCombatMove* Move = CombatMoves.Find(const_cast<AEGChessUnit*>(Unit));
    return Move && Move->Target.IsValid() && GFrameCounter <= Move->RequestFrame + 1;
}

void AEGBoard::CancelCombatMove(const AEGChessUnit* Unit)
{
    FCombatMove Removed;
    if (CombatMoves.RemoveAndCopyValue(const_cast<AEGChessUnit*>(Unit), Removed) && IsValid(Unit) &&
        Unit->GetCombat()->ReservedTarget == Removed.Target)
        Unit->GetCombat()->ClearChase();
}

bool AEGBoard::StepSingleUnitCombatMove(AEGChessUnit* Unit, AEGChessUnit* Target, float DeltaSeconds)
{
    if (!TrackCombatMove(Unit, Target, true))
        return false;
    auto* Combat = Unit->GetCombat();
    if (!FMath::IsFinite(DeltaSeconds) || DeltaSeconds <= UE_SMALL_NUMBER)
        return Combat->EnsureBoardChasePlan(Target, nullptr);

    const FVector Before = Unit->GetActorLocation();
    StepCombatMovement(DeltaSeconds, Unit);
    return IsValid(Unit) && !Unit->GetActorLocation().Equals(Before, UE_KINDA_SMALL_NUMBER);
}

void AEGBoard::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const auto* Mode = GetWorld()->GetAuthGameMode<AEGChessGameMode>();
    const auto* Battle = Mode ? Mode->BattleRules.Get() : nullptr;
    if (!HasAuthority() || !Battle || !IsValid(LayoutSource))
    {
        CombatMoves.Reset();
        MovementRound.Invalidate();
        return;
    }
    SyncMovementRound(Battle->GetRoundId());
    for (auto It = CombatMoves.CreateIterator(); It; ++It)
    {
        if (!It.Key().IsValid() || GFrameCounter > It.Value().RequestFrame + 1)
        {
            if (auto* Unit = It.Key().Get(); Unit && Unit->GetCombat()->ReservedTarget == It.Value().Target)
                Unit->GetCombat()->ClearChase();
            It.RemoveCurrent();
        }
    }
    if (Battle->IsCombatRunning() && !CombatMoves.IsEmpty())
        StepCombatMovement(DeltaSeconds);
}

void AEGBoard::StepCombatMovement(double DeltaSeconds, AEGChessUnit* SingleUnit)
{
    if (!FMath::IsFinite(DeltaSeconds))
        return;
    for (double Remaining = DeltaSeconds; Remaining > UE_SMALL_NUMBER;)
    {
        if (!IsValid(LayoutSource) || CombatMoves.IsEmpty() || (SingleUnit && !HasCombatMove(SingleUnit)))
            break;
        if (!SingleUnit)
        {
            const auto* Mode = GetWorld()->GetAuthGameMode<AEGChessGameMode>();
            if (!Mode || !Mode->BattleRules || !Mode->BattleRules->IsCombatRunning() ||
                Mode->BattleRules->GetRoundId() != MovementRound)
                break;
        }
        const double Substep = FMath::Min(Remaining, MaxMovementSubstep);
        StepCombatMovementInternal(Substep, SingleUnit);
        Remaining -= Substep;
    }
}

void AEGBoard::StepCombatMovementInternal(double DeltaSeconds, AEGChessUnit* SingleUnit)
{
    TRACE_CPUPROFILER_EVENT_SCOPE(EGBoard_CombatMovementSubstep);
    const auto* Mode = GetWorld()->GetAuthGameMode<AEGChessGameMode>();
    if (!Mode)
        return;

    struct FRequest
    {
        TWeakObjectPtr<AEGChessUnit> Unit;
        TWeakObjectPtr<AEGChessUnit> Target;
        double DistanceSquared;
        double Speed;
        int32 BodyIndex = INDEX_NONE;
    };
    TArray<FRequest> Requests;
    TArray<FRequest> Reached;
    TArray<AEGChessUnit*> FreeMovers;
    const auto SingleCandidates = SingleUnit ? TOptional(SingleUnit->GetCombat()->CandidateSnapshot()) : TOptional<TSharedRef<const FEGCombatantList>>();
    const auto& Candidates = SingleCandidates.IsSet() ? *SingleCandidates.GetValue() : Mode->GetBattleUnits();
    for (auto It = CombatMoves.CreateIterator(); It; ++It)
    {
        auto* Unit = It.Key().Get();
        FCombatMove& Move = It.Value();
        if (Move.bSingleStep != (SingleUnit != nullptr) || (SingleUnit && Unit != SingleUnit))
            continue;
        auto* Target = Move.Target.Get();
        auto* Combat = Unit ? Unit->GetCombat() : nullptr;
        if (!Combat || !Combat->CanAct() || !UEGCombatComponent::IsSpaceOccupant(Unit) ||
            !Combat->IsBoardPursuitTargetValid(Target) ||
            (!SingleUnit && !Candidates.Contains(Unit)))
        {
            if (Combat)
                Combat->ClearChase();
            It.RemoveCurrent();
            continue;
        }

        const FVector Start = Unit->GetActorLocation();
        const double Speed = Unit->GetAttributes()->GetMoveSpeed();
        const FRequest Request{Unit, Target, FVector::DistSquared2D(Start, Target->GetActorLocation()), Speed};
        if (Combat->HasReachedBoardPursuitTarget(Target))
        {
            Reached.Add(Request);
            Combat->ClearChase();
            It.RemoveCurrent();
            continue;
        }
        if (FVector::DistSquared(Start, Move.LastLocation) > 25.)
        {
            Move.Velocity = FVector2D::ZeroVector;
            Move.LastLocation = Start;
            Move.StuckSeconds = 0.f;
            Combat->ClearChase();
        }
        if (!FMath::IsFinite(Speed) || Speed <= 0.)
        {
            Move.Velocity = FVector2D::ZeroVector;
            continue;
        }
        Requests.Add(Request);
        if (Move.StuckSeconds < CongestionSeconds)
            FreeMovers.Add(Unit);
    }

    if (!Requests.IsEmpty())
    {
        Requests.Sort([](const FRequest& A, const FRequest& B)
        {
            if (A.DistanceSquared != B.DistanceSquared)
                return A.DistanceSquared < B.DistanceSquared;
            return A.Unit->GetUniqueID() < B.Unit->GetUniqueID();
        });
        TArray<FMovementBody> Bodies;
        TArray<AEGChessUnit*> BodyActors;
        TArray<const UEGCorruptionCombatComponent*> ActiveWalls;
        const auto AddCandidate = [&](AEGChessUnit* Unit)
        {
            if (!IsValid(Unit) || !IEGCombatant::Execute_IsAlive(Unit))
                return;
            const double Radius = UEGCombatComponent::BlockingRadius(Unit);
            if (UEGCombatComponent::IsSpaceOccupant(Unit))
            {
                BodyActors.Add(Unit);
                const FVector Position = Unit->GetActorLocation();
                Bodies.Add({Unit, Position, Position, Radius});
            }
            if (const auto* Combat = Unit->GetCombat(); Combat && Combat->IsBoardLandingReserved())
            {
                FVector Reserved, UnusedPending;
                Combat->GetBoardLandingCoordinates(Reserved, UnusedPending);
                Bodies.Add({Unit, Reserved, Reserved, Radius});
            }
            if (const auto* Wall = Unit->FindComponentByClass<UEGCorruptionCombatComponent>(); Wall && Wall->IsWallActive())
                ActiveWalls.Add(Wall);
        };
        for (const auto& WeakCandidate : Candidates)
            AddCandidate(WeakCandidate.Get());
        if (SingleUnit)
        {
            if (!Candidates.Contains(SingleUnit))
                AddCandidate(SingleUnit);
            auto* Target = Requests[0].Target.Get();
            if (!Candidates.Contains(Target))
                AddCandidate(Target);
        }

        TArray<FEGORCAAgent> Agents;
        Agents.Reserve(Bodies.Num());
        for (const FMovementBody& Body : Bodies)
        {
            FEGORCAAgent& Agent = Agents.AddDefaulted_GetRef();
            Agent.Position = FVector2D(Body.Start);
            Agent.Radius = Body.Radius;
            Agent.MaxSpeed = 0.;
            Agent.bMovable = false;
            Agent.TieBreakerId = Body.Owner->GetUniqueID();
        }
        TArray<TArray<FEGORCALine>> StaticLines;
        StaticLines.SetNum(Agents.Num());
        const FMovementBounds Bounds(*LayoutSource);
        for (FRequest& Request : Requests)
        {
            auto* Unit = Request.Unit.Get();
            auto* Combat = Unit->GetCombat();
            FCombatMove& Move = CombatMoves.FindChecked(Unit);
            const FVector Position = Unit->GetActorLocation();
            Request.BodyIndex = Bodies.IndexOfByPredicate([Unit](const FMovementBody& Body) { return Body.Owner.Get() == Unit; });
            if (!Agents.IsValidIndex(Request.BodyIndex))
                continue;

            FEGORCAAgent& Agent = Agents[Request.BodyIndex];
            const bool bPlayer = Unit->GetFaction_Implementation() == EEGFaction::Player;
            const TConstArrayView<const UEGCorruptionCombatComponent*> Walls =
                bPlayer ? MakeArrayView(ActiveWalls) : TArrayView<const UEGCorruptionCombatComponent*>();
            const FVector LegalPosition = ConstrainPosition(Bounds, Walls, Position, Agent.Radius);
            const bool bRecovering = !LegalPosition.Equals(Position, ContactTolerance);
            if (Move.StuckSeconds >= CongestionSeconds)
            {
                TArray<AEGChessUnit*> DetourMovers = FreeMovers;
                DetourMovers.RemoveAll([&](const AEGChessUnit* Other)
                {
                    return FVector::DistSquared2D(Position, Other->GetActorLocation()) <= FMath::Square(3. * Agent.Radius);
                });
                if (Combat->bHasContact)
                    Combat->ClearChase();
                Combat->EnsureBoardChasePlan(Request.Target.Get(), &DetourMovers);
                Move.StuckSeconds = 0.f;
            }
            else
                Combat->EnsureBoardChasePlan(Request.Target.Get(), &FreeMovers);

            auto& Route = Combat->ChaseRoute;
            while (!bRecovering && Route.Num() > 1)
            {
                const double CornerDistanceSquared = FVector::DistSquared2D(Position, Route[0]);
                // Avoid turning back to a corner after ORCA has carried the unit around it.
                if (CornerDistanceSquared > .01 &&
                    (CornerDistanceSquared > FMath::Square(Agent.Radius) ||
                     !Combat->IsBoardPathClear(Position, Route[1])))
                    break;
                Route.RemoveAt(0, EAllowShrinking::No);
            }
            if (!bRecovering && Route.IsEmpty())
                continue;

            const FVector2D Offset = FVector2D((bRecovering ? LegalPosition : Route[0]) - Position);
            Agent.PreferredVelocity = (Offset / DeltaSeconds).GetClampedToMaxSize(Request.Speed);
            Agent.bMovable = !Agent.PreferredVelocity.IsNearlyZero();
            if (!Agent.bMovable)
                continue;
            Agent.MaxSpeed = Request.Speed;
            Agent.Velocity = Move.Velocity;
            BuildStaticHalfPlanesForUnit(Bounds, Agent, Position, Walls, DeltaSeconds, StaticLines[Request.BodyIndex]);
        }

        TArray<FVector2D> Solved;
        EGBoardORCA::ComputeVelocities(Agents, StaticLines, DeltaSeconds, Solved);
        for (const FRequest& Request : Requests)
        {
            auto* Unit = Request.Unit.Get();
            auto* Target = Request.Target.Get();
            FCombatMove* Move = CombatMoves.Find(Unit);
            if (!IsValid(Unit) || !Move || Move->Target.Get() != Target || !Unit->GetCombat()->CanAct() ||
                !Unit->GetCombat()->IsBoardPursuitTargetValid(Target) || !Bodies.IsValidIndex(Request.BodyIndex))
                continue;
            auto* Combat = Unit->GetCombat();
            if (Combat->HasReachedBoardPursuitTarget(Target))
                continue;

            auto& Body = Bodies[Request.BodyIndex];
            const FVector Position = Unit->GetActorLocation();
            const bool bPlayer = Unit->GetFaction_Implementation() == EEGFaction::Player;
            const FVector2D Velocity = Solved[Request.BodyIndex];
            Body.Current = CommitSafeStep(*Unit, Position, Velocity, Bounds,
                bPlayer ? MakeArrayView(ActiveWalls) : TArrayView<const UEGCorruptionCombatComponent*>(),
                Bodies, BodyActors, Body.Radius, DeltaSeconds);

            Move = CombatMoves.Find(Unit);
            if (!IsValid(Unit) || !Move || Move->Target.Get() != Target)
                continue;
            Move->Velocity = FVector2D(Body.Current - Position) / DeltaSeconds;
            Move->LastLocation = Body.Current;
            Move->StuckSeconds = Move->Velocity.SizeSquared() < FMath::Square(Request.Speed * .15)
                ? Move->StuckSeconds + DeltaSeconds : 0.f;
            if (!Combat->ChaseRoute.IsEmpty() && FVector::DistSquared2D(Body.Current, Combat->ChaseRoute[0]) <= .01)
                Combat->ChaseRoute.RemoveAt(0, EAllowShrinking::No);
        }

        // A target may close the last gap after its pursuer's own commit.
        for (const FRequest& Request : Requests)
            if (auto* Unit = Request.Unit.Get(); Unit && Unit->GetCombat()->HasReachedBoardPursuitTarget(Request.Target.Get()))
            {
                const FCombatMove* Move = CombatMoves.Find(Unit);
                if (Move && Move->Target == Request.Target)
                {
                    CancelCombatMove(Unit);
                    Reached.Add(Request);
                }
            }
    }

    // GAS activation can synchronously change the roster, round, and request map.
    for (const FRequest& Request : Reached)
        if (auto* Unit = Request.Unit.Get(); Unit && Unit->GetCombat()->CanAct())
            Unit->GetCombat()->OnBoardPursuitReachedTarget(Request.Target.Get());
}
