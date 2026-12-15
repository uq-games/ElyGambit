#include "Combat/EGBattleSubsystem.h"

#include "Board/EGBoardNavigationSubsystem.h"
#include "Board/EGChessBoard.h"
#include "Board/EGChessUnit.h"
#include "Combat/EGUnitAIComponent.h"
#include "Engine/World.h"
#include "Run/EGEconomySubsystem.h"

AEGChessUnit* UEGBattleSubsystem::SpawnTransient(const FEGUnitSpec& Spec)
{
    auto* Board=GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->Board();
    if (!Board || !Spec.IsValid() || !Board->IsCell(Spec.Cell) || GetWorld()->bIsTearingDown) return nullptr;
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    Params.ObjectFlags|=RF_Transient;
    auto* Unit=GetWorld()->SpawnActor<AEGChessUnit>(AEGChessUnit::StaticClass(),Board->CellToWorld(Spec.Cell),
        FRotator::ZeroRotator, Params);
    if (!IsValid(Unit)) return nullptr;
    Unit->SetActorHiddenInGame(true);
    Temporary.Add(Unit);
    return Unit;
}

bool UEGBattleSubsystem::Queue(TEGWriteKey<UEGRunDirectorSubsystem>,const TArray<FEGUnitSpec>& Enemies)
{
    if (Running() || Queued.Num() || Participants.Num() || Enemies.Num()==0) return false;
    for (const auto& Enemy:Enemies)
    {
        if (Enemy.Team!=EEGTeam::Enemies || !SpawnTransient(Enemy))
        {
            Cleanup();
            return false;
        }
        Queued.Add(Enemy);
    }
    return true;
}

void UEGBattleSubsystem::Activate(AEGChessUnit& Unit,FEGUnitSpec Spec)
{
    auto* Grid=GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->Board();
    Spec.RoundId=CurrentRound;
    Unit.OnLeaving.AddUObject(this,&UEGBattleSubsystem::HandleLeaving);
    Unit.StartRound(TEGWriteKey<UEGBattleSubsystem>(),Spec,Grid->CellToWorld(Spec.Cell));
}

void UEGBattleSubsystem::Start(TEGWriteKey<UEGRunDirectorSubsystem>,int32 StageNumber)
{
    check(!CurrentRound.IsValid() && Queued.Num()==Temporary.Num() && Queued.Num()>0);
    CurrentRound=FGuid::NewGuid();
    Number=StageNumber;
    bResolving=false;
    bPaused=false;
    bCheckVictory=false;
    Seconds=0.f;
    auto Allies=GetWorld()->GetSubsystem<UEGEconomySubsystem>()->BoardUnits();
    for (auto* Ally:Allies) Participants.Add(Ally);
    Participants.Append(Temporary);
    for (auto* Ally:Allies) Activate(*Ally,Ally->Spec());
    for (int32 I=0; I<Queued.Num(); ++I) Activate(*Temporary[I],Queued[I]);
    Queued.Reset();
    const auto Opening=Participants;
    for (AEGChessUnit* Unit :Opening) OnEntered.Broadcast(*Unit);
}

void UEGBattleSubsystem::SetSuspended(bool bSuspended)
{
    bPaused=bSuspended;
    if (auto* Nav=GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()) Nav->Halt(bSuspended);
}

void UEGBattleSubsystem::HandleLeaving(AEGChessUnit& Unit)
{
    Participants.Remove(&Unit);
    Temporary.Remove(&Unit);
    bCheckVictory=true;
}

AEGChessUnit* UEGBattleSubsystem::FindUnit(FGuid Id) const
{
    for (AEGChessUnit* Unit :Participants) if (IsValid(Unit) && Unit->Id()==Id) return Unit;
    return nullptr;
}

TArray<AEGChessUnit*> UEGBattleSubsystem::Team(EEGTeam Side,bool bOnlyLiving) const
{
    TArray<AEGChessUnit*> Members;
    for (AEGChessUnit* Unit :Participants)
        if (IsValid(Unit) && Unit->Team()==Side && (!bOnlyLiving || Unit->IsFighting())) Members.Add(Unit);
    return Members;
}

AEGChessUnit* UEGBattleSubsystem::Nearest(const AEGChessUnit& Source,EEGTeam Side,bool bIncludeSource) const
{
    double Best=DBL_MAX;
    AEGChessUnit* Result=nullptr;
    for (AEGChessUnit* Unit :Participants)
    {
        if (!IsValid(Unit) || !Unit->CanBeTargeted() || (!bIncludeSource && &Source==Unit) || Unit->Team()!=Side) continue;
        const auto D=FVector::DistSquared2D(Unit->GroundPosition(),Source.GroundPosition());
        if (D<Best) {Best=D;Result=Unit;}
    }
    return Result;
}

AEGChessUnit* UEGBattleSubsystem::SpawnSummon(AEGChessUnit& Owner,UEGHeroDataAsset& Definition,
    FIntPoint Preferred,TOptional<FEGStatBlock> Overrides)
{
    if (!Running() || !Owner.IsFighting() || Owner.Round()!=CurrentRound || !Participants.Contains(&Owner))
        return nullptr;
    auto* Nav=GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>();
    auto* Grid=Nav->Board();
    if (!Grid || !Grid->IsCell(Preferred)) return nullptr;
    FEGUnitSpec Spec;
    Spec.Id=FGuid::NewGuid();
    Spec.OwnerId=Owner.Id();
    Spec.CreditId=Owner.Spec().CreditId;
    Spec.Team=Owner.Team();
    Spec.Level=Owner.Spec().Level;
    Spec.Definition=&Definition;
    Spec.Stats=Overrides.Get(Definition.EvaluateStats(Spec.Level));
    int32 Best=MAX_int32;
    for (int32 Y=0; Y<Grid->Rows; ++Y)
        for (int32 X=0; X<Grid->Columns; ++X)
        {
            const FIntPoint Candidate(X,Y);
            const int32 Cost=(Preferred-Candidate).SizeSquared();
            if (Cost<Best && Nav->IsOpen(Candidate)) {Spec.Cell=Candidate;Best=Cost;}
        }
    if (Best==MAX_int32) return nullptr;
    auto* Unit=SpawnTransient(Spec);
    if (!Unit) return nullptr;
    Participants.Add(Unit);
    Activate(*Unit,Spec);
    OnEntered.Broadcast(*Unit);
    return Unit;
}

bool UEGBattleSubsystem::Knockout(AEGChessUnit& Unit,FGuid ExpectedRound)
{
    if (!Running() || !Unit.IsFighting() || ExpectedRound!=CurrentRound ||
        Unit.Round()!=CurrentRound || !Participants.Contains(&Unit)) return false;
    Unit.Eliminate(TEGWriteKey<UEGBattleSubsystem>());
    bCheckVictory=true;
    OnEliminated.Broadcast(Unit);
    return true;
}

void UEGBattleSubsystem::Tick(float DeltaTime)
{
    if (!Running() || bPaused || DeltaTime<=0.f) return;
    Seconds+=DeltaTime;
    // Decide on a snapshot. Abilities can add summons and remove actors during their own activation.
    const auto Frame=Participants;
    for (AEGChessUnit* Unit :Frame)
        if (IsValid(Unit) && Unit->IsFighting()) Unit->Brain()->Decide(*this,DeltaTime);
    if (!bCheckVictory) return;
    bCheckVictory=false;
    bool bPlayer=false, bOpponent=false;
    for (AEGChessUnit* Unit :Participants)
    {
        if (!IsValid(Unit) || !Unit->IsFighting() || Unit->Spec().OwnerId.IsValid()) continue;
        if (Unit->Team()==EEGTeam::Allies) bPlayer=true; else bOpponent=true;
    }
    if (!bPlayer || !bOpponent) Resolve(bPlayer && !bOpponent);
}

void UEGBattleSubsystem::Forfeit(TEGWriteKey<UEGRunDirectorSubsystem>)
{
    if (Running()) Resolve(false);
}

void UEGBattleSubsystem::Resolve(bool bWon)
{
    if (!Running()) return;
    bResolving=true;
    FEGRoundReceipt Result;
    Result.RoundId=CurrentRound;
    Result.Stage=Number;
    Result.bWon=bWon;
    Result.Time=Seconds;
    const auto Frame=Participants;
    for (AEGChessUnit* Unit :Frame)
    {
        if (!IsValid(Unit)) continue;
        if (Unit->Team()==EEGTeam::Allies && !Unit->Spec().OwnerId.IsValid())
        {
            if (Unit->IsFighting()) ++Result.Survivors; else ++Result.Fallen;
        }
        Unit->FinishRound(TEGWriteKey<UEGBattleSubsystem>());
    }
    OnResolved.Broadcast(Result);
}

void UEGBattleSubsystem::Cleanup()
{
    bResolving=true;
    SetSuspended(false);
    for (AEGChessUnit* Unit :Participants)
        if (IsValid(Unit)) Unit->OnLeaving.RemoveAll(this);
    const auto Frame=MoveTemp(Participants);
    for (AEGChessUnit* Unit :Frame)
        if (IsValid(Unit)) Unit->FinishRound(TEGWriteKey<UEGBattleSubsystem>());
    auto Old=MoveTemp(Temporary);
    for (AEGChessUnit* Unit :Old) if (IsValid(Unit)) Unit->Destroy();
    Queued.Reset();
    CurrentRound.Invalidate();
    bResolving=false;
    bCheckVictory=false;
    Seconds=0.f;
    Number=0;
}

void UEGBattleSubsystem::Clear(TEGWriteKey<UEGRunDirectorSubsystem>) { Cleanup(); }

void UEGBattleSubsystem::Deinitialize()
{
    OnEntered.Clear();
    OnEliminated.Clear();
    OnResolved.Clear();
    Cleanup();
    Super::Deinitialize();
}

TStatId UEGBattleSubsystem::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UEGBattleSubsystem, STATGROUP_Tickables);
}
