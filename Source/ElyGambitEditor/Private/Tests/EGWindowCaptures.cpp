#if WITH_DEV_AUTOMATION_TESTS
#include "EGUIPlay.h"

#include "Containers/Queue.h"
#include "Engine/GameViewportClient.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "RHIGPUReadback.h"
#include "RHISurfaceDataConversion.h"
#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "Rendering/SlateRenderer.h"
#include "Slate/SlateViewportProvider.h"

namespace EGPlay
{
	// The render thread never touches the editor, world or widget tree. Only
	// the target identity crosses threads. It is never dereferenced.
	struct FWindowCaptures::FState
	{
		struct FRequest
		{
			FString Path;
			EPixelFormat Format = PF_Unknown;
			TUniquePtr<FRHIGPUTextureReadback> Copy;
		};
		struct FResult
		{
			FString Path;
			TArray<FColor> Pixels;
		};
		explicit FState(const SWindow* InTarget) : Target(InTarget) {}

		const SWindow* const Target;
		FString Requested;
		TArray<FRequest> InFlight;
		TQueue<FResult, EQueueMode::Spsc> Completed;
		// Only the game thread accesses this list. Budget includes each full-resolution frame.
		TArray<FResult> Buffered;

		void TakeReady()
		{
			for (int32 I = InFlight.Num() - 1; I >= 0; --I)
			{
				auto& Req = InFlight[I];
				if (!Req.Copy->IsReady()) continue;
				FResult Result;
				Result.Path = MoveTemp(Req.Path);
				int32 Pitch = 0, Rows = 0;
				auto* Source = static_cast<uint8*>(Req.Copy->Lock(Pitch, &Rows));
				if (Source)
				{
					if (Pitch >= 1920 && Rows >= 1080)
					{
						Result.Pixels.SetNumUninitialized(1920 * 1080);
						if (!ConvertRAWSurfaceDataToFColor(Req.Format, 1920, 1080, Source, Pitch * 4,
														   Result.Pixels.GetData(), FReadSurfaceDataFlags()))
						{
							Result.Pixels.Reset();
						}
					}
					Req.Copy->Unlock();
				}
				Completed.Enqueue(MoveTemp(Result));
				InFlight.RemoveAtSwap(I, 1, EAllowShrinking::No);
			}
		}

		void Present(SWindow& Window, ISlateViewportProvider& Provider)
		{
			check(IsInRenderingThread());
			if (&Window != Target) return;
			TakeReady();
			if (Requested.IsEmpty()) return;
			auto* Buffer = Provider.GetBackBufferResource();
			const auto Format = Buffer ? Buffer->GetFormat() : PF_Unknown;
			const FIntPoint Size = Buffer ? Buffer->GetSizeXY() : FIntPoint::ZeroValue;
			const int32 Edge = Size == FIntPoint(1926, 1086) ? 3 : 0;
			if ((Format != PF_B8G8R8A8 && Format != PF_R8G8B8A8 && Format != PF_A2B10G10R10) ||
				Size != FIntPoint(1920 + 2 * Edge, 1080 + 2 * Edge) || InFlight.Num() >= 6)
			{
				UE_LOG(LogTemp, Error, TEXT("Unsupported PIE readback %dx%d format=%d pending=%d"),
					   Size.X, Size.Y, int32(Format), InFlight.Num());
				Completed.Enqueue(FResult{MoveTemp(Requested), {}});
				return;
			}
			auto& Req = InFlight.AddDefaulted_GetRef();
			Req.Path = MoveTemp(Requested);
			Req.Format = Format;
			Req.Copy = MakeUnique<FRHIGPUTextureReadback>(TEXT("EGWindowSample"));
			FRDGBuilder Graph(FRHICommandListImmediate::Get());
			auto* Surface = RegisterExternalTexture(Graph, Buffer, TEXT("EGNativeWindow"));
			// Preserve the entire client area without scaling, resampling or redrawing Slate.
			AddEnqueueCopyPass(Graph, Req.Copy.Get(), Surface, FResolveRect(Edge, Edge, Edge + 1920, Edge + 1080));
			Graph.SetTextureAccessFinal(Surface, ERHIAccess::Present);
			Graph.Execute();
			UE_LOG(LogTemp, Display, TEXT("EG Slate readback frame=%u extent=%dx%d format=%d file=%s"),
				   GFrameNumberRenderThread, Size.X, Size.Y, int32(Format), *FPaths::GetCleanFilename(Req.Path));
		}
	};

	void FWindowCaptures::CaptureNext(const FString& Name)
	{
		check(IsInGameThread());
		FString Directory;
		if (!FParse::Value(FCommandLine::Get(), TEXT("EGContractOutput="), Directory)) return;
		auto* World = GEditor ? GEditor->PlayWorld.Get() : nullptr;
		auto* Viewport = World ? World->GetGameViewport() : nullptr;
		auto Window = Viewport ? Viewport->GetWindow() : nullptr;
		if (!Window || (State && Window.Get() != State->Target))
		{
			UE_LOG(LogTemp, Error, TEXT("Missing or replaced PIE target %s"), *Name);
			return;
		}
		if (!State)
		{
			State = MakeShared<FState, ESPMode::ThreadSafe>(Window.Get());
			auto& Signal = FSlateApplication::Get().GetRenderer()->OnBackBufferReadyToPresent();
			Listener = Signal.AddSP(State.ToSharedRef(), &FState::Present);
		}
		++Outstanding;
		ENQUEUE_RENDER_COMMAND(EGQueueWindowSample)(
			[Data = State, Path = FPaths::Combine(Directory, Name + TEXT(".png"))](FRHICommandListImmediate&) mutable
			{
				if (!Data->Requested.IsEmpty())
				{
					UE_LOG(LogTemp, Error, TEXT("Two PIE samples requested before the same present"));
					Data->Completed.Enqueue(FState::FResult{MoveTemp(Data->Requested), {}});
				}
				Data->Requested = MoveTemp(Path);
			});
	}

	bool FWindowCaptures::Pump(bool bBufferFrames)
	{
		check(IsInGameThread());
		FState::FResult Image;
		while (State && State->Completed.Dequeue(Image))
		{
			--Outstanding;
			if (Image.Pixels.Num() != 1920 * 1080)
			{
				UE_LOG(LogTemp, Error, TEXT("Invalid PIE readback %s"), *Image.Path);
				continue;
			}
			for (FColor& Pixel : Image.Pixels) Pixel.A = 255;
			if (bBufferFrames || !State->Buffered.IsEmpty())
			{
				if (State->Buffered.Num() >= FrameBudget)
				{
					UE_LOG(LogTemp, Error, TEXT("Exceeded PIE capture budget on %s"), *Image.Path);
					continue;
				}
				State->Buffered.Add(MoveTemp(Image));
			}
			else
			{
				Writer.Save(MoveTemp(Image.Path), FIntVector(1920, 1080, 1), MoveTemp(Image.Pixels));
			}
		}
		if (State && !State->Buffered.IsEmpty())
		{
			if (!bBufferFrames && Writer.Complete())
			{
				for (int32 N = 0; N < 3 && !State->Buffered.IsEmpty(); ++N)
				{
					auto Frame = State->Buffered.Pop(EAllowShrinking::No);
					Writer.Save(MoveTemp(Frame.Path), FIntVector(1920, 1080, 1), MoveTemp(Frame.Pixels));
				}
			}
			return false;
		}
		return !Outstanding && Writer.Complete();
	}

	FWindowCaptures::~FWindowCaptures()
	{
		if (!State) return;
		if (FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer())
		{
			FSlateApplication::Get().GetRenderer()->OnBackBufferReadyToPresent().Remove(Listener);
		}
		// Keep every CPU result already obtained if an assertion aborted the run.
		for (auto& Frame : State->Buffered)
		{
			Writer.Save(MoveTemp(Frame.Path), FIntVector(1920, 1080, 1), MoveTemp(Frame.Pixels));
		}
		// The owner may be cancelled while a GPU copy is in flight. Release RHI
		// references in render order. The worker owns only copied CPU pixels.
		ENQUEUE_RENDER_COMMAND(EGEndWindowSample)(
			[Data = MoveTemp(State)](FRHICommandListImmediate&) mutable { Data.Reset(); });
	}
}
#endif
