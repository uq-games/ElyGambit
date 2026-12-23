#include "Board/EGUnitSpawnBatch.h"

#include "Board/EGChessBoard.h"
#include "Board/EGChessUnit.h"
#include "Engine/World.h"

AEGChessUnit* FEGUnitSpawnBatch::Spawn(const FEGUnitSpec& Spec)
{
	UWorld* World = Board.GetWorld();
	if (!World || World->bIsTearingDown || !Spec.IsValid() || !Board.IsCell(Spec.Cell))
	{
		return nullptr;
	}
	UClass* Class = AEGChessUnit::ClassFor(*Spec.Definition);
	if (!Class)
	{
		return nullptr;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.ObjectFlags |= RF_Transient;
	auto* Unit = World->SpawnActor<AEGChessUnit>(Class, Board.CellToWorld(Spec.Cell), FRotator::ZeroRotator, Params);
	if (!IsValid(Unit))
	{
		return nullptr;
	}
	Created.Add(Unit);
	Unit->SetActorHiddenInGame(true);
	return Unit;
}

FEGUnitSpawnBatch::~FEGUnitSpawnBatch()
{
	for (const auto& Actor : Created)
	{
		if (auto* Unit = Actor.Get())
		{
			Unit->Destroy();
		}
	}
}
