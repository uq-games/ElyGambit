#include "Presentation/EGFrameRecorder.h"

#include "ContentStreaming.h"
#include "DynamicRHI.h"
#include "Engine/GameViewportClient.h"
#include "Engine/GameInstance.h"
#include "EGLivePatchProvider.h"
#include "Engine/StreamableRenderAsset.h"
#include "Engine/Texture2D.h"
#include "EGGameConfigDataAsset.h"
#include "Misc/PackageName.h"
#include "Misc/CoreDelegates.h"
#include "UObject/UObjectGlobals.h"
#include <atomic>
#include <utility>
#include "UObject/Package.h"
#include "HAL/IConsoleManager.h"
#include "Misc/ConfigCacheIni.h"
#include "UObject/UObjectIterator.h"
#include "UObject/GarbageCollection.h"
#include "Engine/World.h"
#include "Game/EGChessPlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMemory.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "Presentation/EGPresentationWorldSubsystem.h"
#include "Presentation/EGScenePreload.h"
#include "RHI.h"
#include "RHIGlobals.h"
#include "Run/EGRunDirectorSubsystem.h"
#include "UnrealClient.h"

#if PLATFORM_WINDOWS
#include "ID3D12DynamicRHI.h"
#include "Templates/RefCounting.h"

// FD3D12DynamicRHI omits the cached memory-stat refresh without STATS or
// CSV_PROFILER_STATS. Query the same process-local DXGI segment directly. The
// device belongs to the RHI; only the adapter interface is retained, per recording.
struct FEGFrameRecorder::FVideoAdapter
{
	TRefCountPtr<IDXGIAdapter3> Adapter;

	FVideoAdapter()
	{
		if (!IsRHID3D12()) return;
		ID3D12Device* Device = GetID3D12DynamicRHI()->RHIGetDevice(0);
		if (!Device || Device->GetNodeCount() != 1) return;
		TRefCountPtr<IDXGIFactory4> Factory;
		if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(Factory.GetInitReference())))) return;
		if (FAILED(Factory->EnumAdapterByLuid(Device->GetAdapterLuid(), IID_PPV_ARGS(Adapter.GetInitReference()))))
			Adapter.SafeRelease();
	}

	bool Read(FRHIMemoryStats& Memory) const
	{
		DXGI_QUERY_VIDEO_MEMORY_INFO Info{};
		if (!Adapter || FAILED(Adapter->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &Info)) ||
			Info.Budget == 0 || Info.CurrentUsage == 0) return false;
		Memory.UsedLocal = Info.CurrentUsage;
		Memory.BudgetLocal = Info.Budget;
		// Same excess-byte convention as UE::DXGIUtilities::GetD3DMemoryStats.
		Memory.DemotedLocal = Info.CurrentUsage > Info.Budget ? Info.CurrentUsage - Info.Budget : 0;
		return true;
	}
};
#endif

struct FEGFrameRecorder::FPackageCalls
{
	FString Prefix;
	std::atomic<int32> Async{0};
	int32 Sync = 0;
	int32 Completed = 0;
	int32 SyncCompleted = 0;
};

FEGFrameRecorder::~FEGFrameRecorder()
{
	if (OnSync.IsValid()) FCoreDelegates::OnSyncLoadPackage.Remove(OnSync);
	if (OnAsync.IsValid()) FCoreDelegates::GetOnAsyncLoadPackage().Remove(OnAsync);
#if WITH_EDITOR || UE_ENABLE_ASSET_READ_LOGGER
	if (OnCompleted.IsValid()) FCoreUObjectDelegates::OnEndLoadPackage.Remove(OnCompleted);
#endif
}

TSharedPtr<FEGFrameRecorder> FEGFrameRecorder::Open()
{
	if (!FParse::Param(FCommandLine::Get(), TEXT("EGMeasure")) || !GDynamicRHI || GUsingNullRHI)
	{
		return nullptr;
	}

	FString Folder = FPaths::ProjectSavedDir() / TEXT("Performance");
#if WITH_EDITOR
	FParse::Value(FCommandLine::Get(), TEXT("EGContractOutput="), Folder);
#endif
	const auto Name = FString::Printf(TEXT("RunFrames-%u-%lld.csv"), FPlatformProcess::GetCurrentProcessId(),
									  FDateTime::UtcNow().GetTicks());
	auto Record = MakeShared<FEGFrameRecorder>();
	IFileManager::Get().MakeDirectory(*Folder, true);
	Record->Output.Reset(IFileManager::Get().CreateFileWriter(*(Folder / Name), FILEWRITE_AllowRead | FILEWRITE_NoReplaceExisting));
	if (!Record->Output)
	{
		UE_LOG(LogTemp, Error, TEXT("Unable to create performance receipt %s"), *Name);
		return nullptr;
	}
	Record->Started = FPlatformTime::Seconds();
#if PLATFORM_WINDOWS
	Record->VideoAdapter = MakeShared<FVideoAdapter>();
#endif
	Record->PreviousGC = GetLastGCTime();
	Record->ProjectMount = FPackageName::GetPackageMountPoint(EGGameData::BoardMapName().ToString());
	// Query the mounted root once. Avoid asset lookup and mount-table locks inside the loading path.
	const auto Calls = MakeShared<FPackageCalls, ESPMode::ThreadSafe>();
	Record->PackageCalls = Calls;
	Calls->Prefix = FPackageName::GetPackageMountPoint(EGGameData::BoardMapName().ToString(), false).ToString();
	Record->OnAsync = FCoreDelegates::GetOnAsyncLoadPackage().AddLambda([Calls](FStringView Path)
	{
		if (Path.StartsWith(Calls->Prefix, ESearchCase::IgnoreCase)) Calls->Async.fetch_add(1, std::memory_order_relaxed);
	});
	Record->OnSync = FCoreDelegates::OnSyncLoadPackage.AddLambda([Calls](const FString& Path)
	{
		check(IsInGameThread());
		if (Path.StartsWith(Calls->Prefix, ESearchCase::IgnoreCase)) ++Calls->Sync;
	});
#if WITH_EDITOR || UE_ENABLE_ASSET_READ_LOGGER
	Record->OnCompleted = FCoreUObjectDelegates::OnEndLoadPackage.AddLambda([Calls](const FEndLoadPackageContext& Event)
	{
		check(IsInGameThread());
		for (const UPackage* Package : Event.LoadedPackages)
		{
			if (!Package || !Package->GetName().StartsWith(Calls->Prefix, ESearchCase::IgnoreCase)) continue;
			++Calls->Completed;
			if (Event.bSynchronous) ++Calls->SyncCompleted;
		}
	});
#endif
	int32 Margin = 0;
	if (GConfig->GetInt(TEXT("TextureStreaming"), TEXT("MemoryMargin"), Margin, GEngineIni))
	{
		Record->Margin = int64(Margin) * 1024 * 1024;
	}
	Record->Append(TEXT("frame,utc_ticks,time,ms,stage,phase,scene,width,height,drag,paused,load_ms,requests,paths,prepared,")
				   TEXT("streaming,over_bytes,pool_bytes,rhi_texture_bytes,used_local,budget_local,demoted,ram,virtual,impacts,")
				   TEXT("stats,required,streamed_bytes,streamable_full,streamable_count,margin,reserve,capacity,")
				   TEXT("memory_sample,project_texture_count,project_texture_bytes,gc_duration_ms,async_calls,sync_calls,project_packages,synchronous_packages,providers,baseline_verified,revision,receipts,last_win,gpu_source,gpu_vendor,gpu_device\n"));
	return Record;
}

void FEGFrameRecorder::Append(const FString& Text)
{
	const FTCHARToUTF8 Encoded(*Text);
	Output->Serialize(const_cast<ANSICHAR*>(Encoded.Get()), Encoded.Length());
}

void FEGFrameRecorder::Sample(const UEGPresentationWorldSubsystem& View, const UEGRunDirectorSubsystem& Director,
							  const UEGScenePreload* Load)
{
	const double Now = FPlatformTime::Seconds();
	const UWorld* World = View.GetWorld();
	auto* Manager = IStreamingManager::Get_Concurrent();
	if (!Manager || !GDynamicRHI || !World || World->bIsTearingDown) return;
	const bool bStreaming = Manager->IsTextureStreamingEnabled();
	// UE updates these two counters only in STATS builds. A shipping zero would be ambiguous.
	int64 Over = -1;
	int64 Required = -1;
#if STATS
	if (bStreaming)
	{
		Over = Manager->GetTextureStreamingManager().GetMemoryOverBudget();
		Required = Manager->GetTextureStreamingManager().GetRequiredPoolSize();
	}
#endif
	FRHIMemoryStats Memory{};
	int32 MemorySource = 0;
#if PLATFORM_WINDOWS
	if (VideoAdapter && VideoAdapter->Read(Memory)) MemorySource = 2;
#endif
	if (!MemorySource)
	{
		RHIGetMemoryStats(Memory);
		if (Memory.UsedLocal && Memory.BudgetLocal) MemorySource = 1;
	}
	if (Now >= NextMemory)
	{
		FTextureMemoryStats Texture;
		RHIGetTextureMemoryStats(Texture);
		Pool = Texture.TexturePoolSize;
		Textures = Texture.NonStreamingMemorySize + Texture.StreamingMemorySize;
		Streamed = Texture.StreamingMemorySize;
		CheckCapacity(Texture);
		const auto Process = FPlatformMemory::GetStats();
		Ram = Process.UsedPhysical;
		Virtual = Process.UsedVirtual;
		NextMemory = Now + .5;
	}
	const auto* Player = Cast<AEGChessPlayerController>(World->GetFirstPlayerController());
	const auto* Screen = World->GetGameViewport();
	const FIntPoint Size = Screen && Screen->Viewport ? Screen->Viewport->GetSizeXY() : FIntPoint::ZeroValue;
	const bool bChange = PreviousState != int32(View.State()) || PreviousPhase != int32(Director.Phase());
	if (bChange)
	{
		// Record the actual game-instance provider at each scene / phase boundary.
		// A missing channel and the legitimate revision zero are different outcomes.
		ProviderCount = 0;
		Verified = Revision = -1;
		if (auto* Instance = World->GetGameInstance())
		{
			Instance->ForEachSubsystem<UGameInstanceSubsystem>([this](UGameInstanceSubsystem* System)
			{
				if (auto* Provider = Cast<IEGLivePatchProvider>(System))
				{
					++ProviderCount;
					const auto Status = Provider->ReadPatchStatus();
					Verified = int32(Status.bBaselineVerified);
					Revision = Status.Active.Revision;
				}
			});
		}
		PreviousState = int32(View.State());
		PreviousPhase = int32(Director.Phase());
		Scene = UEnum::GetValueAsString(View.State());
		Phase = UEnum::GetValueAsString(Director.Phase());
	}
	// Query only. Leave the engine's collection policy and interval untouched.
	const double GC = GetLastGCTime();
	const double GCMs = GC > PreviousGC ? GetLastGCDuration() * 1000. : 0.;
	PreviousGC = GC;
	const int32 AsyncCalls = PackageCalls->Async.exchange(0, std::memory_order_relaxed);
	const int32 SyncCalls = std::exchange(PackageCalls->Sync, 0);
	// Without the editor or the engine asset reader this callback is compiled out, not an observed zero.
	const int32 Completed = OnCompleted.IsValid() ? std::exchange(PackageCalls->Completed, 0) : -1;
	const int32 SyncCompleted = OnCompleted.IsValid() ? std::exchange(PackageCalls->SyncCompleted, 0) : -1;
	const auto Stats = Load ? Load->ThisFrame() : FEGLoadFrame();
	Append(FString::Printf(TEXT("%llu,%lld,%.6f,%.4f,%d,%s,%s,%d,%d,%d,%d,%.4f,%d,%d,%d,%d,%lld,%lld,%llu,%llu,%llu,%llu,%llu,%llu,%d,%d,%lld,%lld,%lld,%d,%lld,%lld,%lld,%d,%d,%llu,%.4f,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%u,%u\n"),
		GFrameCounter, FDateTime::UtcNow().GetTicks(), Now - Started, Last > 0. ? (Now - Last) * 1000. : 0.,
		Director.Stage(), *Phase, *Scene, Size.X, Size.Y, int32(Player && Player->IsDragging()),
		int32(World->IsPaused()), Stats.Milliseconds, Stats.Requests, Stats.Paths, Stats.Prepared, int32(bStreaming),
		Over, Pool, Textures, Memory.UsedLocal, Memory.BudgetLocal,
		FMath::Max(Memory.DemotedLocal, GDemotedLocalMemorySize), Ram, Virtual, View.ImpactCount(),
		int32(STATS), Required, Streamed, StreamableFull, StreamableCount, Margin, Reserve, Capacity,
		MemorySample, ProjectTextureCount, ResidentBytes, GCMs, AsyncCalls, SyncCalls, Completed, SyncCompleted,
		ProviderCount, Verified, Revision, Director.Results().Num(),
		Director.Results().IsEmpty() ? -1 : int32(Director.Results().Last().bWon), MemorySource,
		uint32(GRHIVendorId), uint32(GRHIDeviceId)));
	Last = Now;
	if (bChange || Now >= FlushAt)
	{
		Output->Flush();
		FlushAt = Now + 1.;
	}
}

void FEGFrameRecorder::CheckCapacity(const FTextureMemoryStats& Texture)
{
	// Conservative independent check for builds where UE omits streaming statistics.
	// Include all mips of every registered mesh/texture, even those already counted in the RHI
	// streaming allocation. Sample without blocking or requesting any stream-in.
	StreamableFull = 0;
	StreamableCount = 0;
	ResidentBytes = 0;
	ProjectTextureCount = 0;
	++MemorySample;
	for (TObjectIterator<UStreamableRenderAsset> It; It; ++It)
	{
		// Match the finale Textures.csv snapshot. Count nonstreaming cards and UI too.
		if (const auto* Image = Cast<UTexture2D>(*It); Image && Image->GetResource() &&
			!ProjectMount.IsNone() && FPackageName::GetPackageMountPoint(Image->GetPackage()->GetName()) == ProjectMount)
		{
			ResidentBytes += Image->CalcTextureMemorySizeEnum(TMC_ResidentMips);
			++ProjectTextureCount;
		}
		if (!It->IsStreamable() || StreamableFull < 0) continue;
		const auto& State = It->GetStreamableResourceState();
		if (!State.MaxNumLODs) continue;
		const int32 Bytes = It->CalcCumulativeLODSize(State.MaxNumLODs);
		if (Bytes < 0)
		{
			StreamableFull = -1;
			continue;
		}
		StreamableFull += Bytes;
		++StreamableCount;
	}
	static auto* Temp = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Streaming.MaxTempMemoryAllowed"));
	static auto* VRAM = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Streaming.LimitPoolSizeToVRAM"));
	static auto* Clamp = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Streaming.PoolSize.VRAMPercentageClamp"));
	// Account for the streamer's budget-increase hysteresis as well as the configured safety margin.
	Reserve = Temp && Margin >= 0 ? Margin * 2 + int64(Temp->GetInt()) * 1024 * 1024 : -1;
	Capacity = Pool;
	if (!GIsEditor && GPoolSizeVRAMPercentage > 0 && Texture.TotalGraphicsMemory > 0)
	{
		if (!VRAM || !Clamp) { Capacity = -1; return; }
		if (VRAM->GetInt() != 0)
		{
			const int64 Total = Texture.TotalGraphicsMemory;
			const int64 Available = FMath::Max<int64>(Total * GPoolSizeVRAMPercentage / 100,
				Total - int64(Clamp->GetInt()) * 1024 * 1024);
			Capacity = FMath::Min<int64>(Capacity, Available - Texture.NonStreamingMemorySize);
		}
	}
}
