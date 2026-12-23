#pragma once

#include "CoreMinimal.h"

class AEGChessBoard;
class AEGChessUnit;
struct FEGUnitSpec;

/**
 * Synchronous allocation for a formation or summon. The world owns spawned
 * actors. Until commit this scope rolls back only the actors it created,
 * never the existing pieces reused by the caller.
 */
class FEGUnitSpawnBatch final : private FNoncopyable
{
public:
	explicit FEGUnitSpawnBatch(AEGChessBoard& InBoard) : Board(InBoard) {}
	~FEGUnitSpawnBatch();
	AEGChessUnit* Spawn(const FEGUnitSpec& Spec);
	void Commit() { Created.Reset(); }

private:
	AEGChessBoard& Board;
	TArray<TWeakObjectPtr<AEGChessUnit>, TInlineAllocator<8>> Created;
};
