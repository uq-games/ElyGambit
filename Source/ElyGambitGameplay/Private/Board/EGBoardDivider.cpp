#include "Board/EGBoardNavigationSubsystem.h"
#include "Board/EGChessBoard.h"
#include "Board/EGChessUnit.h"

bool UEGBoardNavigationSubsystem::RegisterDivider(AActor& Object, AEGChessUnit& Protected, float HalfDepth)
{
	if (!Grid.IsValid() || Object.GetWorld() != GetWorld() || !Protected.IsFighting() || !Find(Protected) ||
		!FMath::IsFinite(HalfDepth) || HalfDepth < 0.f ||
		Dividers.ContainsByPredicate([&](const auto& D) { return D.Owner.Get() == &Object; }))
	{
		return false;
	}
	const auto Transform = Grid->GetActorTransform();
	const double Y = Transform.InverseTransformPosition(Object.GetActorLocation()).Y;
	if (!FMath::IsFinite(Y) || FMath::Abs(Y) + HalfDepth + Protected.Radius() >= Grid->Extent().Y)
	{
		return false;
	}
	Dividers.Add(FDivider{&Object, &Protected, Y, HalfDepth});
	// All relocations, including pushback, obey the same constraints as normal path following.
	for (auto& Agent : Agents)
	{
		auto* Actor = Agent.Unit.Get();
		if (!Actor || !Actor->IsFighting())
		{
			continue;
		}
		Agent.ClearRoute();
		Release(*Actor);
		const auto Position = Actor->GroundPosition();
		if (Allows(Actor->Team(), Position, Actor->Radius()))
		{
			continue;
		}
		const auto Safe = Constrain(Actor->Team(), Position, Actor->Radius());
		if (!Relocate(*Actor, Safe))
		{
			Actor->Warp(TEGWriteKey<UEGBoardNavigationSubsystem>(), Safe);
		}
	}
	return true;
}

void UEGBoardNavigationSubsystem::RemoveDivider(const AActor& Object)
{
	Dividers.RemoveAll([&](const auto& D) { return !D.Owner.IsValid() || D.Owner.Get() == &Object; });
}

bool UEGBoardNavigationSubsystem::SameRegion(FIntPoint Start, FIntPoint Next) const
{
	if (Dividers.IsEmpty())
	{
		return true;
	}
	const double A = (Start.Y + .5) * Grid->CellDepth - Grid->Extent().Y;
	const double B = (Next.Y + .5) * Grid->CellDepth - Grid->Extent().Y;
	for (const auto& D : Dividers)
	{
		if (!D.Owner.IsValid())
		{
			continue;
		}
		if (FMath::Min(A, B) < D.Y + D.Depth && FMath::Max(A, B) > D.Y - D.Depth)
		{
			return false;
		}
	}
	return true;
}

bool UEGBoardNavigationSubsystem::Allows(EEGTeam Side, FVector Position, float Padding) const
{
	if (Dividers.IsEmpty())
	{
		return true;
	}
	return Constrain(Side, Position, Padding).Equals(Position, .01);
}

FVector UEGBoardNavigationSubsystem::Constrain(EEGTeam Side, FVector Position, float Padding) const
{
	if (Dividers.IsEmpty() || !Grid.IsValid())
	{
		return Position;
	}
	const auto Transform = Grid->GetActorTransform();
	auto Local = Transform.InverseTransformPosition(Position);
	for (const auto& D : Dividers)
	{
		if (!D.Owner.IsValid())
		{
			continue;
		}
		const double Extent = D.Depth + Padding;
		Local.Y = Side == EEGTeam::Allies ? FMath::Min(Local.Y, D.Y - Extent) : FMath::Max(Local.Y, D.Y + Extent);
	}
	return Transform.TransformPosition(Local);
}

FVector UEGBoardNavigationSubsystem::Contact(const AEGChessUnit& From, const AEGChessUnit& Target) const
{
	if (Grid.IsValid() && From.Team() != Target.Team())
	{
		for (const auto& D : Dividers)
		{
			if (!D.Owner.IsValid() || D.Protected.Get() != &Target)
			{
				continue;
			}
			const auto Transform = Grid->GetActorTransform();
			auto Local = Transform.InverseTransformPosition(From.GroundPosition());
			Local.Y = D.Y + (From.Team() == EEGTeam::Allies ? -D.Depth : D.Depth);
			return Transform.TransformPosition(Local);
		}
	}
	return Target.GroundPosition();
}
