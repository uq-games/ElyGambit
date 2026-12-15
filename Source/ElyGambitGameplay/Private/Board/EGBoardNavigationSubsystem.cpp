#include "Board/EGBoardNavigationSubsystem.h"
#include "EGGameplayTags.h"
#include "AbilitySystemComponent.h"

#include "Actor/EGBoardORCA.h"
#include "GAS/EGAttributeSet.h"
#include "GAS/EGCombatEffects.h"
#include "Board/EGChessBoard.h"
#include "Board/EGChessUnit.h"

bool UEGBoardNavigationSubsystem::RegisterBoard(AEGChessBoard& InBoard)
{
    if (GetWorld()!=InBoard.GetWorld() || (Grid.IsValid() && Grid.Get()!=&InBoard) ||
        InBoard.Columns < 1 || InBoard.Columns > 64 || InBoard.Rows < 2 || InBoard.Rows > 64 ||
        InBoard.PlayerRows <= 0 || InBoard.PlayerRows*2 > InBoard.Rows ||
        !(InBoard.CellWidth > 0 && InBoard.CellDepth > 0)) return false;
    Grid = &InBoard;
    return true;
}

void UEGBoardNavigationSubsystem::UnregisterBoard(AEGChessBoard& Owner)
{
    if (Grid.Get(true)!=&Owner) return;
    Dividers.Reset();
    Occupied.Reset();
    Agents.Reset();
    Claims.Reset();
    Grid.Reset();
}

void UEGBoardNavigationSubsystem::Deinitialize()
{
    Dividers.Reset();
    Occupied.Reset();
    Agents.Reset();
    Claims.Reset();
    Grid.Reset();
    Super::Deinitialize();
}

FGuid UEGBoardNavigationSubsystem::Occupant(FIntPoint Cell) const
{
    return Occupied.FindRef(Cell);
}

bool UEGBoardNavigationSubsystem::MakeOccupancy(const FEGPartySnapshot& Party, TMap<FIntPoint,FGuid>& Out) const
{
    if (!Grid.IsValid()) return false;
    TMap<FIntPoint,FGuid> Candidate;
    for (const auto& R : Party.Records)
    {
        if (!R.IsDeployed()) continue;
        if (!R.Id.IsValid() || !R.Hero() || R.Devices.Num() != R.Hero()->DeviceOffsets.Num()) return false;
        auto Cells = Grid->Footprint(R.Cell, R.Hero()->PlacementFootprint);
        if (Cells.IsEmpty()) return false;
        for (int32 I=0;I<R.Devices.Num();++I)
        {
            if (R.Devices[I].Slot!=I) return false;
            Cells.Add(R.Devices[I].Cell);
        }
        for (auto Cell : Cells)
        {
            if (!Grid->CanDeploy(Cell) || Candidate.Contains(Cell)) return false;
            Candidate.Add(Cell, R.Id);
        }
    }
    Out = MoveTemp(Candidate);
    return true;
}

void UEGBoardNavigationSubsystem::CommitOccupancy(TEGWriteKey<UEGEconomySubsystem>, TMap<FIntPoint,FGuid>&& Next)
{
    Occupied = MoveTemp(Next);
}

bool UEGBoardNavigationSubsystem::FindPath(FIntPoint Start, FIntPoint Goal, const TSet<FIntPoint>& Blocked,
    TArray<FIntPoint>& Path) const
{
    Path.Reset();
    if (!Grid.IsValid() || !Grid->IsCell(Start) || !Grid->IsCell(Goal) || Blocked.Contains(Goal)) return false;
    const auto Distance = [](FIntPoint A,FIntPoint B)
    {
        const int32 X = FMath::Abs(A.X-B.X), Y = FMath::Abs(A.Y-B.Y);
        return FMath::Max(X,Y)*10 + FMath::Min(X,Y)*4;
    };
    struct FNode
    {
        FIntPoint Parent = FIntPoint::ZeroValue;
        int32 Cost = MAX_int32;
        bool bClosed = false;
    };
    const int32 Columns = Grid->Columns;
    TArray<FNode,TInlineAllocator<64>> Nodes;
    Nodes.SetNum(Columns * Grid->Rows);
    auto Node = [&](FIntPoint C)->FNode& {return Nodes[C.Y * Columns + C.X];};
    auto Clear = [&](FIntPoint C) {return Grid->IsCell(C) && !Blocked.Contains(C) && SameRegion(Start,C);};
    TArray<FIntPoint,TInlineAllocator<64>> Open;
    Open.Add(Start);
    Node(Start).Cost = 0;
    while (!Open.IsEmpty())
    {
        int32 Best = 0;
        for (int32 I=1; I<Open.Num(); ++I)
        {
            if (Node(Open[I]).Cost + Distance(Open[I],Goal) <
                Node(Open[Best]).Cost + Distance(Open[Best],Goal)) Best = I;
        }
        const FIntPoint From = Open[Best];
        Open.RemoveAt(Best);
        if (From==Goal)
        {
            for (FIntPoint Cell = Goal; Cell != Start; Cell = Node(Cell).Parent) Path.Insert(Cell,0);
            return true;
        }
        Node(From).bClosed = true;
        for (int32 Dy=-1; Dy<=1; ++Dy)
            for (int32 Dx=-1; Dx<=1; ++Dx)
            {
                const FIntPoint To = From + FIntPoint(Dx,Dy);
                const bool bDiagonal = Dx!=0 && Dy!=0;
                if (!Clear(To) || Node(To).bClosed) continue;
                if (bDiagonal && (!Clear({To.X,From.Y}) || !Clear({From.X,To.Y}))) continue;
                const int32 Cost = Node(From).Cost + (bDiagonal ? 14 : 10);
                if (Cost >= Node(To).Cost) continue;
                Node(To).Cost = Cost;
                Node(To).Parent = From;
                Open.AddUnique(To);
            }
    }
    return false;
}

bool UEGBoardNavigationSubsystem::IsOpen(FIntPoint Cell, const AEGChessUnit* Ignore) const
{
    if (!Grid.IsValid() || !Grid->IsCell(Cell)) return false;
    if (Ignore && !Allows(Ignore->Team(),Grid->CellToWorld(Cell),Ignore->Radius())) return false;
    if (const auto* Owner = Claims.Find(Cell); Owner && Owner->IsValid() && Owner->Get()!=Ignore) return false;
    for (const auto& Entry : Agents)
    {
        const auto* Other = Entry.Unit.Get();
        FIntPoint At;
        if (Other && Other!=Ignore && Other->IsFighting() && Grid->WorldToCell(Other->GroundPosition(),At) && At==Cell)
            return false;
    }
    return true;
}

bool UEGBoardNavigationSubsystem::Reserve(AEGChessUnit& Unit, FIntPoint Cell)
{
    if (!Find(Unit) || !Unit.IsFighting() || !IsOpen(Cell,&Unit)) return false;
    Release(Unit);
    Claims.Add(Cell,&Unit);
    return true;
}

bool UEGBoardNavigationSubsystem::LandingCell(AEGChessUnit& Unit,FVector Destination,FIntPoint& Result) const
{
    if (!Grid.IsValid() || !Unit.IsFighting() || Destination.ContainsNaN()) return false;
    double Best=DBL_MAX;
    for (int32 Y=0; Y<Grid->Rows; ++Y)
        for (int32 X=0; X<Grid->Columns; ++X)
        {
            const FIntPoint Cell(X,Y);
            const double Cost=FVector::DistSquared2D(Destination,Grid->CellToWorld(Cell));
            if (Cost<Best && IsOpen(Cell,&Unit)) {Best=Cost;Result=Cell;}
        }
    return Best<DBL_MAX;
}

bool UEGBoardNavigationSubsystem::Ride(AEGChessUnit& Rider, AEGChessUnit& Carrier, FVector Start, float Alpha)
{
    if (!Grid.IsValid() || !Carrier.IsFighting() || !Rider.IsFighting() || Rider.Round()!=Carrier.Round() ||
        Rider.Id()!=Carrier.Spec().OwnerId || !Find(Carrier) || Start.ContainsNaN() || !FMath::IsFinite(Alpha) ||
        !Rider.GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateRider)) return false;
    // The carrier is the sole participant in avoidance, reservations and occupancy.
    if (Find(Rider)) UnregisterAgent(Rider);
    const FVector To=Carrier.GroundPosition();
    Rider.Face(To);
    Rider.Warp(TEGWriteKey<UEGBoardNavigationSubsystem>(),FMath::Lerp(Start,To,FMath::Clamp(Alpha,0.f,1.f)));
    return true;
}

bool UEGBoardNavigationSubsystem::Relocate(AEGChessUnit& Unit,FVector Location)
{
    FIntPoint Cell;
    if (!Find(Unit) || !LandingCell(Unit,Location,Cell)) return false;
    Stop(Unit);
    Unit.Warp(TEGWriteKey<UEGBoardNavigationSubsystem>(),Grid->CellToWorld(Cell));
    FEGCombatEffects::Cue(Unit,Unit,EGTags::GameplayCueBoardTeleport,1.f,Unit.GroundPosition());
    return true;
}

void UEGBoardNavigationSubsystem::Release(AEGChessUnit& Unit)
{
    for (auto It=Claims.CreateIterator();It;++It)
        if (!It.Value().IsValid() || It.Value().Get()==&Unit) It.RemoveCurrent();
}

UEGBoardNavigationSubsystem::FAgent* UEGBoardNavigationSubsystem::Find(AEGChessUnit& Unit)
{
    return Agents.FindByPredicate([&](const FAgent& Entry){return Entry.Unit.Get()==&Unit;});
}

void UEGBoardNavigationSubsystem::RegisterAgent(AEGChessUnit& Unit)
{
    if (Find(Unit) || !Unit.IsFighting() || Unit.GetWorld() != GetWorld()) return;
    auto& Agent = Agents.AddDefaulted_GetRef();
    Agent.Unit = &Unit;
    Agent.LastProgress = Unit.GroundPosition();
}

void UEGBoardNavigationSubsystem::UnregisterAgent(AEGChessUnit& Unit)
{
    Release(Unit);
    Agents.RemoveAll([&](const FAgent& Entry){return !Entry.Unit.IsValid() || Entry.Unit.Get()==&Unit;});
}

void UEGBoardNavigationSubsystem::Pursue(AEGChessUnit& Unit, AEGChessUnit& Target, float StopDistance)
{
    if (&Unit==&Target || Unit.Round()!=Target.Round() || !Target.CanBeTargeted()) { Stop(Unit); return; }
    if (auto* Agent = Find(Unit))
    {
        if (Agent->Target.Get()!=&Target) Agent->Stalled = 0;
        Agent->Target = &Target;
        Agent->bTracking = true;
        Agent->Range = FMath::Max(StopDistance,Unit.Radius()+Target.Radius());
        Agent->bActive = true;
    }
}

void UEGBoardNavigationSubsystem::MoveTo(AEGChessUnit& Unit,FVector Position,float StopDistance)
{
    if (auto* Agent = Find(Unit); Agent && Grid.IsValid() && !Position.ContainsNaN())
    {
        Agent->Target.Reset();
        Agent->Goal = Grid->ClampToSurface(Position,Unit.Radius());
        Agent->Range = FMath::Max(0.f,StopDistance);
        Agent->bTracking = false;
        Agent->bActive = true;
    }
}

void UEGBoardNavigationSubsystem::Stop(AEGChessUnit& Unit)
{
    if (auto* Agent = Find(Unit))
    {
        Agent->Target.Reset();
        Agent->bActive = false;
        Agent->Stalled = 0;
    }
    Release(Unit);
}

FVector UEGBoardNavigationSubsystem::Preferred(FAgent& Agent, AEGChessUnit& Unit, float Dt) const
{
    if (!Agent.bActive || !Unit.CanMove()) return FVector::ZeroVector;
    if (Agent.bTracking)
    {
        if (!Agent.Target.IsValid() || !Agent.Target->CanBeTargeted()) { Agent.bActive=false; return FVector::ZeroVector; }
        Agent.Goal = Contact(Unit,*Agent.Target.Get());
    }
    const FVector Origin = Unit.GroundPosition();
    FVector Delta = Agent.Goal-Origin;
    const double Gap = Delta.Size2D() - Agent.Range;
    if (Gap < 1.) { Agent.Stalled=0; return FVector::ZeroVector; }
    if (FVector::DistSquared2D(Origin,Agent.LastProgress) > FMath::Square(Unit.Radius()*.3))
    {
        Agent.LastProgress=Origin;
        Agent.Stalled=0;
    }
    else Agent.Stalled += Dt;

    // ORCA is local. A stationary device or several units in a doorway may need a grid detour.
    FIntPoint Start, End;
    if (Grid->WorldToCell(Origin,Start) && Grid->WorldToCell(Agent.Goal,End) && Start!=End)
    {
        TSet<FIntPoint> Blocked;
        for (const auto& Other : Agents)
        {
            AEGChessUnit* Actor = Other.Unit.Get();
            if (!Actor || Actor==&Unit || Actor==Agent.Target.Get()) continue;
            FIntPoint Cell;
            if ((!Actor->CanMove() || Agent.Stalled > .35f) && Grid->WorldToCell(Actor->GroundPosition(),Cell) &&
                Cell!=Start && Cell!=End) Blocked.Add(Cell);
        }
        for (const auto& Claim : Claims)
            if (Claim.Value.IsValid() && Claim.Value.Get()!=&Unit && Claim.Key!=End && Claim.Key!=Start)
                Blocked.Add(Claim.Key);
        if (Blocked.Num())
        {
            TArray<FIntPoint> Path;
            if (FindPath(Start,End,Blocked,Path) && Path.Num()>1)
                Delta = Grid->CellToWorld(Path[0])-Origin;
        }
    }
    FVector Direction = Delta.GetSafeNormal2D();
    if (Agent.Stalled > .65f)
    {
        const float Side = (Unit.Id().A & 1u) ? 1.f : -1.f;
        Direction = (Direction+FVector(-Direction.Y,Direction.X,0)*Side*.65).GetSafeNormal2D();
    }
    return Direction*FMath::Min(double(Unit.Attributes().GetMoveSpeed()),Gap/Dt);
}

void UEGBoardNavigationSubsystem::Step(float DeltaTime)
{
    TArray<FEGORCAAgent> Data;
    Data.Reserve(Agents.Num());
    TArray<TArray<FEGORCALine>> Walls;
    Walls.SetNum(Agents.Num());
    const auto Extent = Grid->Extent();
    const auto Transform = Grid->GetActorTransform();
    for (int32 I=0; I<Agents.Num(); ++I)
    {
        auto& Entry = Agents[I];
        auto& Actor = *Entry.Unit.Get();
        auto& A = Data.AddDefaulted_GetRef();
        A.Position = FVector2D(Transform.InverseTransformPosition(Actor.GroundPosition()));
        A.Velocity = FVector2D(Transform.InverseTransformVectorNoScale(Actor.Motion()));
        A.PreferredVelocity = FVector2D(Transform.InverseTransformVectorNoScale(Preferred(Entry,Actor,DeltaTime)));
        A.Radius = Actor.Radius();
        A.bMovable = Actor.CanMove() && Entry.bActive && !A.PreferredVelocity.IsNearlyZero();
        A.MaxSpeed = A.bMovable ? Actor.Attributes().GetMoveSpeed() : 0.;
        A.TieBreakerId = I+1;
        const auto Limit = Extent - FVector2D(A.Radius,A.Radius);
        const double T = FMath::Max(.12,double(DeltaTime));
        Walls[I].Add({FVector2D((Limit.X-A.Position.X)/T,0), FVector2D(0,1)});
        Walls[I].Add({FVector2D((-Limit.X-A.Position.X)/T,0), FVector2D(0,-1)});
        Walls[I].Add({FVector2D(0,(Limit.Y-A.Position.Y)/T), FVector2D(-1,0)});
        Walls[I].Add({FVector2D(0,(-Limit.Y-A.Position.Y)/T), FVector2D(1,0)});
        for (const auto& Divider:Dividers)
        {
            if (!Divider.Owner.IsValid()) continue;
            const double Sign=Actor.Team()==EEGTeam::Allies ? 1. : -1.;
            const double LimitY=Divider.Y-Sign*(Divider.Depth+A.Radius);
            Walls[I].Add({FVector2D(0,(LimitY-A.Position.Y)/T), FVector2D(-Sign,0)});
        }
    }
    TArray<FVector2D> Velocity;
    EGBoardORCA::ComputeVelocities(Data,Walls,DeltaTime,Velocity);
    for (int32 I=0; I<Agents.Num(); ++I)
    {
        auto& Actor = *Agents[I].Unit.Get();
        const FVector V = Transform.TransformVectorNoScale(FVector(Velocity[I],0));
        const auto Destination = Grid->ClampToSurface(Actor.GroundPosition()+V*DeltaTime,Actor.Radius());
        const auto Safe=Constrain(Actor.Team(),Destination,Actor.Radius());
        Actor.Advance(TEGWriteKey<UEGBoardNavigationSubsystem>(),Safe,(Safe-Actor.GroundPosition())/DeltaTime);
    }
}

void UEGBoardNavigationSubsystem::Tick(float DeltaTime)
{
    if (bHalted || !Grid.IsValid() || DeltaTime<=0.f || Agents.IsEmpty()) return;
    Dividers.RemoveAll([](const auto& D){return !D.Owner.IsValid();});
    Agents.RemoveAll([](const auto& A){ return !A.Unit.IsValid() || !A.Unit->IsFighting(); });
    for (auto It=Claims.CreateIterator();It;++It)
        if (!It.Value().IsValid() || !It.Value()->IsFighting()) It.RemoveCurrent();
    const int32 Steps=FMath::Clamp(FMath::CeilToInt(DeltaTime/.033f),1,8);
    for (int32 I=0; I<Steps && Agents.Num(); ++I) Step(DeltaTime/Steps);
}

TStatId UEGBoardNavigationSubsystem::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UEGBoardNavigationSubsystem, STATGROUP_Tickables);
}
