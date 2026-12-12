#pragma once

#include "CoreMinimal.h"
#include "UObject/SoftObjectPath.h"

class AEGChessUnit;
class UEGHeroDefinition;
class UNiagaraSystem;
class UWorld;

struct ELYGAMBIT_API FEGCorruptionManifestation
{
 static TArray<FSoftObjectPath> GetPreloadPaths();
 static UNiagaraSystem* LoadRevealSystem();
 static UNiagaraSystem* LoadDissolveSystem();
 static FVector GroundPoint(const UWorld& World, FVector UnitCenter);
 static float Radius(const UEGHeroDefinition& Definition);
 static void PresentEncounterCopy(AEGChessUnit& Unit, FGuid Round);
};
