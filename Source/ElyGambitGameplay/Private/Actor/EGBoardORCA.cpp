#include "Actor/EGBoardORCA.h"

namespace
{
constexpr double Epsilon = 1.e-7;
using FConstraintArray = TArray<FEGORCALine, TInlineAllocator<32>>;

double Det(const FVector2D& A, const FVector2D& B)
{
    return A.X * B.Y - A.Y * B.X;
}

FVector2D RightOf(const FVector2D& Vector)
{
    return FVector2D(Vector.Y, -Vector.X);
}

double Violation(const FEGORCALine& Line, const FVector2D& Velocity)
{
    return Det(Line.Direction, Line.Point - Velocity);
}

FEGORCALine BuildNeighborLine(const FEGORCAAgent& Agent, const FEGORCAAgent& Other,
    double DeltaTime, double Horizon)
{
    const FVector2D Displacement = Other.Position - Agent.Position;
    const FVector2D RelativeVelocity = Agent.Velocity - Other.Velocity;
    const double DistanceSquared = Displacement.SizeSquared();
    const double Radius = Agent.Radius + Other.Radius;
    const double RadiusSquared = FMath::Square(Radius);
    FEGORCALine Line;
    FVector2D Correction;

    if (DistanceSquared > RadiusSquared)
    {
        const FVector2D CutoffOffset = RelativeVelocity - Displacement / Horizon;
        const double Projection = FVector2D::DotProduct(CutoffOffset, Displacement);
        if (Projection < 0. && FMath::Square(Projection) > RadiusSquared * CutoffOffset.SizeSquared())
        {
            const double Length = CutoffOffset.Size();
            const FVector2D Normal = CutoffOffset / Length;
            Line.Direction = RightOf(Normal);
            Correction = Normal * (Radius / Horizon - Length);
        }
        else
        {
            const double Leg = FMath::Sqrt(DistanceSquared - RadiusSquared);
            const FVector2D Right = RightOf(Displacement);
            Line.Direction = Det(Displacement, CutoffOffset) > 0.
                ? (Leg * Displacement - Radius * Right) / DistanceSquared
                : (-Leg * Displacement - Radius * Right) / DistanceSquared;
            Correction = Line.Direction * FVector2D::DotProduct(RelativeVelocity, Line.Direction) - RelativeVelocity;
        }
    }
    else
    {
        const double InverseStep = 1. / FMath::Max(DeltaTime, .001);
        const FVector2D StepOffset = RelativeVelocity - Displacement * InverseStep;
        const double Length = StepOffset.Size();
        FVector2D Normal = Length > Epsilon ? StepOffset / Length : -Displacement.GetSafeNormal();
        if (Normal.IsNearlyZero())
            Normal = FVector2D(Agent.TieBreakerId < Other.TieBreakerId ? -1. : 1., 0.);
        Line.Direction = RightOf(Normal);
        Correction = Normal * (Radius * InverseStep - Length);
    }

    Line.Point = Agent.Velocity + Correction * (Other.bMovable ? .5 : 1.);
    return Line;
}

// Intersect the violated line with the speed circle and the preceding half-planes.
bool LinearProgram1(TConstArrayView<FEGORCALine> Lines, int32 Index, double Speed,
    const FVector2D& Preferred, bool bOptimizeDirection, FVector2D& Result)
{
    const FEGORCALine& Line = Lines[Index];
    const double Along = FVector2D::DotProduct(Line.Point, Line.Direction);
    const double Discriminant = FMath::Square(Speed) + FMath::Square(Along) - Line.Point.SizeSquared();
    if (Discriminant < -Epsilon)
        return false;

    const double HalfChord = FMath::Sqrt(FMath::Max(0., Discriminant));
    double Min = -Along - HalfChord;
    double Max = -Along + HalfChord;
    for (int32 Prior = 0; Prior < Index; ++Prior)
    {
        const double Slope = Det(Lines[Prior].Direction, Line.Direction);
        const double Offset = Violation(Lines[Prior], Line.Point);
        if (FMath::Abs(Slope) <= Epsilon)
        {
            if (Offset > Epsilon)
                return false;
            continue;
        }

        const double Intersection = Offset / Slope;
        if (Slope > 0.)
            Min = FMath::Max(Min, Intersection);
        else
            Max = FMath::Min(Max, Intersection);
        if (Min > Max)
            return false;
    }

    const double AlongLine = bOptimizeDirection
        ? (FVector2D::DotProduct(Preferred, Line.Direction) >= 0. ? Max : Min)
        : FMath::Clamp(FVector2D::DotProduct(Preferred - Line.Point, Line.Direction), Min, Max);
    Result = Line.Point + AlongLine * Line.Direction;
    return true;
}

int32 LinearProgram2(TConstArrayView<FEGORCALine> Lines, double Speed, const FVector2D& Preferred,
    bool bOptimizeDirection, FVector2D& Result)
{
    Result = bOptimizeDirection ? Speed * Preferred : Preferred.GetClampedToMaxSize(Speed);
    for (int32 Index = 0; Index < Lines.Num(); ++Index)
    {
        if (Violation(Lines[Index], Result) > Epsilon &&
            !LinearProgram1(Lines, Index, Speed, Preferred, bOptimizeDirection, Result))
            return Index;
    }
    return Lines.Num();
}

// Minimize the largest agent-line violation while keeping every board/wall line hard.
void LinearProgram3(TConstArrayView<FEGORCALine> Lines, int32 FirstFailure, int32 NumStatic,
    double Speed, FVector2D& Result)
{
    double WorstViolation = 0.;
    FConstraintArray Projected;
    for (int32 Index = FirstFailure; Index < Lines.Num(); ++Index)
    {
        const FEGORCALine& Current = Lines[Index];
        if (Violation(Current, Result) <= WorstViolation + Epsilon)
            continue;

        Projected.Reset();
        Projected.Append(Lines.GetData(), NumStatic);
        for (int32 Prior = NumStatic; Prior < Index; ++Prior)
        {
            const FEGORCALine& Other = Lines[Prior];
            const double Crossing = Det(Current.Direction, Other.Direction);
            FVector2D Point;
            if (FMath::Abs(Crossing) > Epsilon)
            {
                Point = Current.Point + Current.Direction *
                    (Det(Other.Direction, Current.Point - Other.Point) / Crossing);
            }
            else
            {
                if (FVector2D::DotProduct(Current.Direction, Other.Direction) > 0.)
                    continue;
                Point = (Current.Point + Other.Point) * .5;
            }
            Projected.Add({Point, (Other.Direction - Current.Direction).GetSafeNormal()});
        }

        FVector2D Candidate;
        if (LinearProgram2(Projected, Speed, -RightOf(Current.Direction), true, Candidate) == Projected.Num())
            Result = Candidate;
        WorstViolation = Violation(Current, Result);
    }
}
}

void EGBoardORCA::ComputeVelocities(const TArray<FEGORCAAgent>& Agents,
    const TArray<TArray<FEGORCALine>>& PerAgentStaticLines, double DeltaTime,
    TArray<FVector2D>& OutVelocities, double TimeHorizon, double TimeHorizonObst)
{
    OutVelocities.Init(FVector2D::ZeroVector, Agents.Num());
    TimeHorizon = FMath::Max(.001, TimeHorizon);
    TimeHorizonObst = FMath::Max(.001, TimeHorizonObst);
    FConstraintArray Lines;
    for (int32 Index = 0; Index < Agents.Num(); ++Index)
    {
        const FEGORCAAgent& Agent = Agents[Index];
        if (!Agent.bMovable || Agent.MaxSpeed <= 0.)
            continue;

        Lines.Reset();
        if (PerAgentStaticLines.IsValidIndex(Index))
            Lines.Append(PerAgentStaticLines[Index]);
        const int32 NumStatic = Lines.Num();
        const FVector2D Heading = Agent.PreferredVelocity.GetSafeNormal();
        bool bHeadOn = false;
        for (int32 OtherIndex = 0; OtherIndex < Agents.Num(); ++OtherIndex)
        {
            if (Index == OtherIndex)
                continue;

            const FEGORCAAgent& Other = Agents[OtherIndex];
            const FVector2D Displacement = Other.Position - Agent.Position;
            const double DistanceSquared = Displacement.SizeSquared();
            if (Other.bMovable && DistanceSquared < FMath::Square(4.5 * Agent.Radius) &&
                FVector2D::DotProduct(Heading, Displacement.GetSafeNormal()) > .94 &&
                FVector2D::DotProduct(Heading, Other.PreferredVelocity.GetSafeNormal()) < -.90)
                bHeadOn = true;

            const double NeighborDistance = Agent.Radius + Other.Radius +
                (Agent.MaxSpeed + (Other.bMovable ? Other.MaxSpeed : 0.)) * TimeHorizon + 50.;
            if (DistanceSquared <= FMath::Square(NeighborDistance))
            {
                Lines.Add(BuildNeighborLine(Agent, Other, DeltaTime,
                    Other.bMovable ? TimeHorizon : TimeHorizonObst));
            }
        }

        const FVector2D Preferred = bHeadOn
            ? .9988 * Agent.PreferredVelocity + .049 * RightOf(Agent.PreferredVelocity)
            : Agent.PreferredVelocity;
        FVector2D& Result = OutVelocities[Index];
        const int32 Failure = LinearProgram2(Lines, Agent.MaxSpeed, Preferred, false, Result);
        if (Failure >= NumStatic && Failure < Lines.Num())
            LinearProgram3(Lines, Failure, NumStatic, Agent.MaxSpeed, Result);
        Result = Failure < NumStatic || Result.ContainsNaN()
            ? FVector2D::ZeroVector : Result.GetClampedToMaxSize(Agent.MaxSpeed);
    }
}
