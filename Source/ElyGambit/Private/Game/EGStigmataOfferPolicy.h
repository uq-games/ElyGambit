#pragma once

#include "CoreMinimal.h"
#include "Types/EGChessTypes.h"

/** Value snapshot assembled by the run coordinator at the offer boundary. */
struct FEGStigmataOfferContext
{
 int32 Stage=0;
 TArray<FName> CatalogIds;
 TSet<FName> OwnedIds;
 TSet<EEGHeroKind> Held;
 TSet<EEGHeroKind> Deployed;
 TSet<EEGHeroKind> AvailableForms;
};

/** No object ownership or side effects: the caller owns the random stream. */
namespace EGStigmataOfferPolicy
{
 TArray<FName> Generate(const FEGStigmataOfferContext& Context, FRandomStream& Random);
}
