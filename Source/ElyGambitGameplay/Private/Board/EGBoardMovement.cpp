#include "Board/EGBoardNavigationSubsystem.h"

#include "Actor/EGBoardORCA.h"
#include "Board/EGChessBoard.h"
#include "Board/EGChessUnit.h"
#include "GAS/EGAttributeSet.h"

namespace
{
	FVector PreferredVelocity(FVector Delta, float Range, float Speed, float Dt)
	{
		const double Gap = Delta.Size2D() - Range;
		return Gap <= .01 ? FVector::ZeroVector : Delta.GetSafeNormal2D() * FMath::Min(double(Speed), Gap / Dt);
	}

	void AddBoardEdges(const FEGORCAAgent& Agent, const FVector2D& Extent, double Horizon,
					   EGBoardORCA::FConstraints& Lines)
	{
		const auto Limit = Extent - FVector2D(Agent.Radius, Agent.Radius);
		Lines.Add({FVector2D((Limit.X - Agent.Position.X) / Horizon, 0), FVector2D(0, 1)});
		Lines.Add({FVector2D((-Limit.X - Agent.Position.X) / Horizon, 0), FVector2D(0, -1)});
		Lines.Add({FVector2D(0, (Limit.Y - Agent.Position.Y) / Horizon), FVector2D(-1, 0)});
		Lines.Add({FVector2D(0, (-Limit.Y - Agent.Position.Y) / Horizon), FVector2D(1, 0)});
	}
} // namespace

void UEGBoardNavigationSubsystem::Step(float DeltaTime)
{
	// Each velocity is solved from the same snapshot before any pawn advances.
	TArray<FEGORCAAgent, TInlineAllocator<24>> Data;
	Data.Reserve(Agents.Num());
	const auto Extent = Grid->Extent();
	const auto Transform = Grid->GetActorTransform();
	for (auto& Entry : Agents)
	{
		const auto& Actor = *Entry.Unit.Get();
		const bool bCanMove = Entry.bActive && Actor.CanMove();
		if (Entry.Next != FIntPoint::NoneValue && !bCanMove)
		{
			// Paused steps retain their edge, but release distant attack positions.
			Entry.Destination = FIntPoint::NoneValue;
		}
		auto& A = Data.AddDefaulted_GetRef();
		const auto Position = Actor.GroundPosition();
		A.Position = FVector2D(Transform.InverseTransformPosition(Position));
		A.Velocity = FVector2D(Transform.InverseTransformVectorNoScale(Actor.Motion()));
		A.Radius = Actor.Radius();
		A.TieBreakerId = Data.Num();
		const float Speed = bCanMove ? Actor.Attributes().GetMoveSpeed() : 0.f;
		if (bCanMove)
		{
			const auto Preferred = PreferredVelocity(Entry.Goal - Position, Entry.Range, Speed, DeltaTime);
			A.PreferredVelocity = FVector2D(Transform.InverseTransformVectorNoScale(Preferred));
		}
		A.bMovable = bCanMove && !A.PreferredVelocity.IsNearlyZero();
		A.MaxSpeed = A.bMovable ? Speed : 0.;
	}

	// The solver reuses one line buffer for all agents. Static units remain
	// obstacles to neighbours without allocating or constructing their own walls.
	const double Horizon = FMath::Max(.12, double(DeltaTime));
	TArray<FVector2D, TInlineAllocator<24>> Velocity;
	Velocity.SetNumUninitialized(Data.Num());
	EGBoardORCA::Solve(Data, DeltaTime, Velocity,
					   [&](int32 I, EGBoardORCA::FConstraints& Lines)
					   {
						   const auto& A = Data[I];
						   AddBoardEdges(A, Extent, Horizon, Lines);
						   for (const auto& Divider : Dividers)
						   {
							   if (!Divider.Owner.IsValid())
							   {
								   continue;
							   }
							   const double Sign = Agents[I].Unit->Team() == EEGTeam::Allies ? 1. : -1.;
							   const double LimitY = Divider.Y - Sign * (Divider.Depth + A.Radius);
							   Lines.Add({FVector2D(0, (LimitY - A.Position.Y) / Horizon), FVector2D(-Sign, 0)});
						   }
					   });

	for (int32 I = 0; I < Agents.Num(); ++I)
	{
		const auto Body = Agents[I].Unit;
		auto& Actor = *Body.Get();
		const auto Next = Agents[I].Next;
		const bool bStep = Next != FIntPoint::NoneValue;
		if (bStep)
		{
			// Reserved edges cannot cross. Constrain avoidance to braking along this edge.
			const FVector2D Desired = Data[I].PreferredVelocity;
			const FVector2D Forward = Desired.GetSafeNormal();
			Velocity[I] = Forward * FMath::Clamp(FVector2D::DotProduct(Velocity[I], Forward), 0., Desired.Size());
		}
		const FVector V = Transform.TransformVectorNoScale(FVector(Velocity[I], 0));
		const auto Destination = Grid->ClampToSurface(Actor.GroundPosition() + V * DeltaTime, Actor.Radius());
		const auto Safe = Constrain(Actor.Team(), Destination, Actor.Radius());
		Actor.Advance(TEGWriteKey<UEGBoardNavigationSubsystem>(), Safe, (Safe - Actor.GroundPosition()) / DeltaTime);
		// Transform callbacks can unregister an agent and invalidate array references.
		if (Agents.Num() != Data.Num() || !Body.IsValid() || Agents[I].Unit != Body || !Grid.IsValid())
		{
			return;
		}
		auto& Entry = Agents[I];
		if (bStep && Entry.Next == Next && FVector::DistSquared2D(Actor.GroundPosition(), Entry.Goal) < .01)
		{
			if (Entry.Destination == Entry.Next)
			{
				Entry.Destination = FIntPoint::NoneValue;
			}
			Entry.From = Entry.Next = FIntPoint::NoneValue;
			Entry.bActive = false;
		}
	}
}

void UEGBoardNavigationSubsystem::Tick(float DeltaTime)
{
	if (bHalted || !Grid.IsValid() || !FMath::IsFinite(DeltaTime) || DeltaTime <= 0.f || Agents.IsEmpty())
	{
		return;
	}
	Dividers.RemoveAll([](const auto& D) { return !D.Owner.IsValid(); });
	Agents.RemoveAll([](const auto& A) { return !A.Unit.IsValid() || !A.Unit->IsFighting(); });
	for (auto It = Claims.CreateIterator(); It; ++It)
	{
		if (!It.Value().IsValid() || !It.Value()->IsFighting())
		{
			It.RemoveCurrent();
		}
	}
	const int32 Steps = FMath::Clamp(FMath::CeilToInt(DeltaTime / .033f), 1, 8);
	for (int32 I = 0; I < Steps && !bHalted && Grid.IsValid() && !Agents.IsEmpty(); ++I)
	{
		Step(DeltaTime / Steps);
	}
}

TStatId UEGBoardNavigationSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UEGBoardNavigationSubsystem, STATGROUP_Tickables);
}
