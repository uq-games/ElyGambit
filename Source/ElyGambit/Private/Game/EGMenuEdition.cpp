#include "Game/EGMenuEdition.h"
#include "Game/EGDemoGameMode.h"
#include "Data/EGCardDefinition.h"
#include "Data/EGHeroDefinition.h"
#include "Dom/JsonObject.h"
#include "Placement/EGBoardScene.h"
#include "Placement/EGDeploymentBoard.h"

namespace
{
bool ReadWhole(const TSharedPtr<FJsonValue>& Value,int32 Low,int32 High,int32& Out)
{
    double Number;
    if(!Value || Value->Type!=EJson::Number || !Value->TryGetNumber(Number) ||
       !(Number>=Low && Number<=High) || Number!=int32(Number)) return false;
    Out=int32(Number);
    return true;
}
}

bool FEGMenuEdition::Parse(const FJsonObject& Json)
{
    if(!ReadWhole(Json.TryGetField(TEXT("id")),1,999,Id)) return false;
    if(Id==1) return !Json.HasField(TEXT("cards")) && !Json.HasField(TEXT("formation")) && !Json.HasField(TEXT("gold"));
    const TArray<TSharedPtr<FJsonValue>> *Items=nullptr,*Enemies=nullptr;
    if(!ReadWhole(Json.TryGetField(TEXT("gold")),1,30,Gold) ||
       !ReadWhole(Json.TryGetField(TEXT("seconds")),15,60,Seconds) ||
       !ReadWhole(Json.TryGetField(TEXT("level")),1,5,MonsterLevel) ||
       !Json.TryGetArrayField(TEXT("cards"),Items) || Items->Num()<2 || Items->Num()>4 ||
       !Json.TryGetArrayField(TEXT("formation"),Enemies) || Enemies->Num()<2 || Enemies->Num()>7) return false;
    for(const auto& Item:*Items)
    {
        const TArray<TSharedPtr<FJsonValue>>* Pair=nullptr;
        FString Key;
        int32 Level;
        if(!Item->TryGetArray(Pair) || Pair->Num()!=2 || !(*Pair)[0]->TryGetString(Key) ||
           Key.Len()>16 || Cards.Contains(Key) || !ReadWhole((*Pair)[1],1,5,Level)) return false;
        Cards.Add(Key);
        Levels.Add(Level);
    }
    for(const auto& Entry:*Enemies)
    {
        const TArray<TSharedPtr<FJsonValue>>* Triple=nullptr;
        FIntVector P;
        if(!Entry->TryGetArray(Triple) || Triple->Num()!=3 || !ReadWhole((*Triple)[0],0,6,P.X) ||
           !ReadWhole((*Triple)[1],4,6,P.Y) || !ReadWhole((*Triple)[2],0,3,P.Z)) return false;
        Formation.Add(P);
    }
    return true;
}

bool FEGMenuEdition::Resolve(const UEGRunDefinition& Run,TArray<FEGStartingCardGrant>& Grants,FEGStageDefinition& Stage) const
{
    if(!Run.bSevenStageRules || !Run.bRoundShopRules || Run.Stages.IsEmpty() || !Run.StartingCard) return false;
    Stage=Run.Stages[0];
    if(Id==1) return true;
    if(Cards.IsEmpty() || Levels.Num()!=Cards.Num() || (Run.CardRules.HandLimit>0 && Cards.Num()>Run.CardRules.HandLimit)) return false;
    for(int32 i=0;i<Cards.Num();++i)
    {
        auto* Found=Run.CardPool.FindByPredicate([&](const auto& C)
        {
            return C && C->HeroDefinition && StaticEnum<EEGHeroKind>()->GetNameStringByValue(int64(C->HeroDefinition->HeroKind))==Cards[i];
        });
        if(!Found || (i==0 && *Found!=Run.StartingCard)) return false;
        auto& Grant=Grants.AddDefaulted_GetRef();
        Grant.Card=*Found;
        Grant.InitialLevel=Levels[i];
    }
    Stage.StageBattleTimeLimit=Seconds;
    Stage.Enemies.Reset();
    TSet<FIntPoint> Used;
    if(Stage.bHasHighCorruptionEnemy) Used.Add(Stage.HighCorruptionEnemy.Cell);
    for(const auto& P:Formation)
    {
        const FIntPoint Cell(P.X,P.Y);
        if(Used.Contains(Cell) || !Stage.OrdinaryMonsterDefinitions.IsValidIndex(P.Z) || !Stage.OrdinaryMonsterDefinitions[P.Z]) return false;
        Used.Add(Cell);
        auto& Enemy=Stage.Enemies.AddDefaulted_GetRef();
        Enemy.Cell=Cell;
        Enemy.Level=MonsterLevel;
        Enemy.Definition=Stage.OrdinaryMonsterDefinitions[P.Z];
    }
    return Stage.Enemies.IsValidIndex(Stage.LowCorruptionRemoveIndex);
}

bool AEGDemoGameMode::StartMenuEdition(const FEGMenuEdition& Edition)
{
    if(!HasAuthority() || GetNetMode()!=NM_Standalone || !bOpeningPending || bOpeningLoadRequested ||
       !FParse::Param(FCommandLine::Get(),TEXT("EGMenuLive")) || !Scene || !RunDefinition ||
       RunDefinition->GetOuter()!=this) return false;
    if(Edition.Id==1) return RequestOpeningStart();
    auto& Run=*RunDefinition;
    FEGStageDefinition Stage;
    TArray<FEGStartingCardGrant> Grants;
    if(!Edition.Resolve(Run,Grants,Stage)) return false;
    const int32 Gold=Run.StartingGold, Count=Run.StartingCards;
    const bool Explicit=Run.bUseExplicitStartingCards;
    Swap(Run.Stages[0],Stage);
    Swap(Run.ExplicitStartingCards,Grants);
    Run.bUseExplicitStartingCards=true;
    Run.StartingCards=Run.ExplicitStartingCards.Num();
    Run.StartingGold=Edition.Gold;
    FString Error;
    if(Run.ValidateConfiguration(Scene->Board,Error) && RequestOpeningStart()) return true;
    Swap(Run.Stages[0],Stage);
    Swap(Run.ExplicitStartingCards,Grants);
    Run.bUseExplicitStartingCards=Explicit;
    Run.StartingGold=Gold;
    Run.StartingCards=Count;
    return false;
}
