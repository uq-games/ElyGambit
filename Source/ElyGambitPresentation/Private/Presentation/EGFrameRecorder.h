#pragma once

#include "CoreMinimal.h"
#include "Serialization/Archive.h"

class UEGPresentationWorldSubsystem;
class UEGRunDirectorSubsystem;
class UEGScenePreload;
struct FTextureMemoryStats;

// Development and packaged builds share the same opt-in, local-only measurements.
// One writer per play world. It never loads content or changes streaming settings.
struct FEGFrameRecorder final
{
	static TSharedPtr<FEGFrameRecorder> Open();
	~FEGFrameRecorder();
	void Sample(const UEGPresentationWorldSubsystem& View, const UEGRunDirectorSubsystem& Director,
				const UEGScenePreload* Load);

private:
	// The async delegate may be called from any thread. It never dereferences this recorder or a UObject.
#if PLATFORM_WINDOWS
	struct FVideoAdapter;
	TSharedPtr<FVideoAdapter> VideoAdapter;
#endif
	struct FPackageCalls;
	TSharedPtr<FPackageCalls, ESPMode::ThreadSafe> PackageCalls;
	FDelegateHandle OnAsync, OnSync, OnCompleted;
	void Append(const FString& Text);
	void CheckCapacity(const FTextureMemoryStats& Texture);
	TUniquePtr<FArchive> Output;
	double Last = 0., Started = 0., NextMemory = 0., FlushAt = 0., PreviousGC = 0.;
	FName ProjectMount;
	uint64 Ram = 0, Virtual = 0, Textures = 0, ResidentBytes = 0;
	int32 ProjectTextureCount = 0, MemorySample = 0;
	int64 Pool = 0, Streamed = 0, StreamableFull = -1, Margin = -1, Reserve = -1, Capacity = -1;
	int32 StreamableCount = 0;
	int32 PreviousState = INDEX_NONE, PreviousPhase = INDEX_NONE;
	int32 Verified = -1, Revision = -1, ProviderCount = 0;
	FString Scene, Phase;
};
