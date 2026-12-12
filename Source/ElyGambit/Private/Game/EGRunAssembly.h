#pragma once

#include "CoreMinimal.h"
#include "Game/EGDemoGameMode.h"

/** Resolve one startup definition without changing the source asset. */
namespace EGRunAssembly
{
 bool Resolve(EEGRunAssemblyMode Mode, UObject* Outer, UEGRunDefinition* Seed,
     const FString& LevelName, UEGRunDefinition*& OutRun, FString& OutError);
}
