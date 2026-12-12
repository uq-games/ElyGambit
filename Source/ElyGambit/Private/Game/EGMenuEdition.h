#pragma once
#include "CoreMinimal.h"
#include "Data/EGRunDefinition.h"

class AEGDemoGameMode;
class FJsonObject;

// Value-only transport. Resolve card and monster keys against the current run, never a URL or asset path.
struct FEGMenuEdition
{
    int32 Id=1, Gold=0, Seconds=0, MonsterLevel=1;
    TArray<FString> Cards;
    TArray<int32> Levels;
    TArray<FIntVector> Formation; // column, row, ordinary monster index
    bool Parse(const FJsonObject& Json);
    bool Resolve(const UEGRunDefinition& Run,TArray<FEGStartingCardGrant>& Grants,FEGStageDefinition& Stage) const;
};
