#include "Combat/EGBattleSubsystem.h"

#include "Board/EGBoardNavigationSubsystem.h"
#include "Board/EGChessBoard.h"
#include "EGGameConfigDataAsset.h"
#include "Engine/World.h"

bool UEGBattleSubsystem::PlanEncounter(const UEGRunDataAsset& Run,int32 Stage,int32 Corruption,
    const FEGPartySnapshot& Party,FRandomStream& Random,TArray<FEGUnitSpec>& Out) const
{
    const auto* Row=Run.Stage(Stage);
    const auto* Formation=Run.Formation(Stage);
    const auto* Board=GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->Board();
    if (!Row || !Formation || !Board) return false;
    const auto& Rules=EGGameData::Balance();
    auto Stream=Random;
    auto SpawnPoints=Formation->Enemies;
    const bool bLow=Corruption<Rules.LowCorruption, bHigh=Corruption>Rules.HighCorruption;
    if (Row->Encounter!=EEGEncounterType::Boss)
    {
        if (bLow && SpawnPoints.IsValidIndex(Formation->RemoveIndex)) SpawnPoints.RemoveAt(Formation->RemoveIndex);
        if (bHigh) SpawnPoints.Add(Formation->Extra);
    }
    TArray<const FEGUnitRecord*> Candidates;
    for (const auto& Entry:Party.Records)
        if (Entry.IsDeployed() && Entry.Hero()) Candidates.Add(&Entry);
    if (!Candidates.Num() || !SpawnPoints.Num()) return false;
    TArray<const FEGUnitRecord*> Pool=Candidates;
    TArray<FEGUnitSpec> Plan;
    TSet<FIntPoint> Occupied;
    for (const auto& Point:SpawnPoints)
    {
        if (!Board->IsCell(Point.Cell) || Point.Cell.Y<Board->Rows-Board->PlayerRows || Occupied.Contains(Point.Cell))
            return false;
        Occupied.Add(Point.Cell);
    }

    for (const auto& Point:SpawnPoints)
    {
        FEGUnitSpec Enemy;
        Enemy.Id=Enemy.CreditId=FGuid::NewGuid();
        Enemy.Team=EEGTeam::Enemies;
        Enemy.Cell=Point.Cell;
        Enemy.Level=Row->Level;
        Enemy.bEliteCopy=Point.Pawn==EEGEncounterPawn::Copy;
        if (Enemy.bEliteCopy)
        {
            if (Pool.Num()==0) Pool=Candidates;
            const int32 Pick=Stream.RandHelper(Pool.Num());
            const auto& Source=*Pool[Pick];
            Pool.RemoveAt(Pick);
            Enemy.Definition=Source.Hero();
            Enemy.bAwakened=Source.IsAwakened();
            const int32 Bonus=bLow ? Rules.CopyLevelBonusLow : bHigh ? Rules.CopyLevelBonusHigh : Rules.CopyLevelBonusMid;
            const int32 Upper=FMath::Max3(Source.Level,Rules.CopyLevelCap,Row->CopyMinimumLevel);
            Enemy.Level=int32(FMath::Clamp<int64>(int64(Source.Level)+Row->CopyExtraLevel+Bonus,Row->CopyMinimumLevel,Upper));
        }
        else Enemy.Definition=Run.Enemies.FindRef(Point.Pawn);
        if (!Enemy.Definition) return false;
        Enemy.Stats=Enemy.Definition->EvaluateStats(Enemy.Level,
            Enemy.bEliteCopy ? Row->CopyHealthScale : Row->HealthScale,
            Enemy.bEliteCopy ? Row->CopyAttackScale : Row->AttackScale);
        if (!Enemy.IsValid()) return false;
        Plan.Add(Enemy);
        for (int32 I=0; I<Enemy.Definition->DeviceOffsets.Num(); ++I)
        {
            if (!Enemy.Definition->SummonUnits.IsValidIndex(I)) return false;
            auto* Device=Enemy.Definition->SummonUnits[I].Get();
            if (!Device) return false;
            int32 Best=MAX_int32;
            FIntPoint Cell=FIntPoint::ZeroValue;
            const auto Desired=Enemy.Cell-Enemy.Definition->DeviceOffsets[I];
            for (int32 Y=Board->Rows-Board->PlayerRows; Y<Board->Rows; ++Y)
                for (int32 X=0; X<Board->Columns; ++X)
                {
                    const FIntPoint Available(X,Y);
                    const int32 Cost=(Desired-Available).SizeSquared();
                    if (Cost<Best && !Occupied.Contains(Available)) { Cell=Available; Best=Cost; }
                }
            if (Best==MAX_int32) return false;
            Occupied.Add(Cell);
            FEGUnitSpec Part=Enemy;
            Part.OwnerId=Enemy.Id;
            Part.Id=FGuid::NewGuid();
            Part.Definition=Device;
            Part.Cell=Cell;
            Part.Part=I;
            Part.Stats=Device->EvaluateStats(Part.Level);
            Plan.Add(Part);
        }
    }
    Out=MoveTemp(Plan);
    Random=Stream;
    return true;
}
