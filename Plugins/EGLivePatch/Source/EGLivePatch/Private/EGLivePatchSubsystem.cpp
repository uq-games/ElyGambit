#include "EGLivePatchSubsystem.h"

#include "EGManifest.h"
#include "EGTitlePicture.h"
#include "Async/Async.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "IImageWrapperModule.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"
#include "Subsystems/WorldSubsystem.h"

namespace
{
	// Stream callbacks execute on the HTTP thread. They own no UObject references.
	struct FManifestStream
	{
		explicit FManifestStream(int32 InLimit) : Limit(InLimit) {}
		const int32 Limit;
		FCriticalSection Guard;
		TArray<uint8> Data;
		bool bFailed = false;
		void Receive(void* Address, int64& Length)
		{
			FScopeLock Lock(&Guard);
			if (bFailed || !Address || Length < 0 || Length > Limit - Data.Num())
			{
				bFailed = true;
				Length = 0;
				return;
			}
			Data.Append(static_cast<const uint8*>(Address), int32(Length));
		}
	};
} // namespace

FString UEGLivePatchSubsystem::Location(const TCHAR* Name) const
{
	return FPaths::Combine(FPaths::ProjectSavedDir(), bPreview ? TEXT("LivePatch/Preview") : TEXT("LivePatch"), Name);
}

void UEGLivePatchSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	bPreview = FParse::Param(FCommandLine::Get(), TEXT("EGTitlePreview"));
	FString PublicKey;
	TArray<uint8> Base, Saved;
	Channel = MakeShared<EGManifest::FChannel>();
	if (!EGManifest::ReadBaseline(PublicKey, Base, bPreview))
	{
		UE_LOG(LogTemp, Error, TEXT("Missing or malformed packaged Ed25519 key or 1.0 manifest"));
		return;
	}
	const auto Cached = Location(TEXT("confirmed.json"));
	const bool bReadable = !IFileManager::Get().FileExists(*Cached) || EGManifest::ReadFile(Cached, Saved);
	const bool bAccepted = Channel->Open(
		PublicKey, Base, bReadable ? TConstArrayView<uint8>(Saved) : TConstArrayView<uint8>(),
		[this](const EGManifest::FPicture& Picture)
		{
			EGManifest::FTitleJob Job;
			Job.Picture = Picture;
			Job.Cache = Location(TEXT("cache")) / Picture.Filename();
			auto& Codec = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
			if (Job.Prepare(Codec) != EGManifest::FTitleJob::EResult::Ready)
			{
				return false;
			}
			ActiveTitle = Job.CreateTexture();
			return ActiveTitle != nullptr;
		});
	if (!Channel->Ready())
	{
		UE_LOG(LogTemp, Error, TEXT("The 1.0 baseline failed verification, retaining authored campaign defaults"));
		return;
	}
	State = bReadable && bAccepted ? EEGManifestState::Current : EEGManifestState::Rejected;
	UE_LOG(LogTemp, Display, TEXT("EGLivePatch 1.0 verified. Active revision=%d Ed25519"), Channel->Active().Revision);
	if (IsRunningCommandlet())
	{
		return;
	}
	const int32 Interval = bPreview ? 3 : FMath::Clamp(GetDefault<UEGLivePatchSettings>()->PollSeconds, 10, 3600);
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &ThisClass::Poll), Interval);
	if (State == EEGManifestState::Current)
	{
		RequestManifest();
	}
}

FEGRunConfigSnapshot UEGLivePatchSubsystem::CaptureRunConfig() const
{
	return Channel ? static_cast<const FEGRunConfigSnapshot&>(Channel->Active()) : FEGRunConfigSnapshot{};
}

bool UEGLivePatchSubsystem::AtTitle() const
{
	auto* World = GetWorld();
	if (!World || !World->IsGameWorld() || World->GetGameInstance() != GetGameInstance() || !World->HasBegunPlay() ||
		World->bIsTearingDown || World->GetNetMode() != NM_Standalone)
	{
		return false;
	}
	int32 Count = 0;
	bool bAllowed = false;
	World->ForEachSubsystem<UWorldSubsystem>(
		[&](UWorldSubsystem* Subsystem)
		{
			if (auto* Boundary = Cast<IEGTitleBoundary>(Subsystem))
			{
				++Count;
				bAllowed = Boundary->IsAtTitle();
			}
		});
	return Count == 1 && bAllowed;
}

FEGLivePatchStatus UEGLivePatchSubsystem::ReadPatchStatus() const
{
	FEGLivePatchStatus View;
	View.Active = CaptureRunConfig();
	View.TitlePicture = ActiveTitle.Get();
	View.OfferedPicture = PendingTitle.Get();
	View.State = State;
	if (Channel)
	{
		View.bBaselineVerified = Channel->Ready();
		if (Channel->Candidate())
		{
			View.Pending = static_cast<const FEGRunConfigSnapshot&>(*Channel->Candidate());
		}
	}
	View.bCanConfirm = View.Pending.IsSet() && State != EEGManifestState::Polling && AtTitle();
	return View;
}

void UEGLivePatchSubsystem::Publish(EEGManifestState Next)
{
	if (!Channel)
	{
		return;
	}
	State = Next;
	TGuardValue<bool> Lock(bDispatching, true);
	Changed.Broadcast();
}

bool UEGLivePatchSubsystem::Poll(float DeltaSeconds)
{
	if (!Channel || !Channel->Ready())
	{
		return false;
	}
	if (GetWorld() && GetWorld()->IsGameWorld() && !GetWorld()->bIsTearingDown)
	{
		RequestManifest();
	}
	return true;
}

void UEGLivePatchSubsystem::PublishReady()
{
	Publish(Channel->Candidate().IsSet() ? EEGManifestState::Available : EEGManifestState::Current);
}

bool UEGLivePatchSubsystem::RequestManifest()
{
	if (!Channel || !Channel->Ready() || State == EEGManifestState::Polling || InFlight || bDispatching)
	{
		return false;
	}
	if (bPreview)
	{
		return Download(TEXT("http://127.0.0.1:18759/manifest.json"));
	}

	const FString File = Location(TEXT("manifest.json"));
	const auto& URL = GetDefault<UEGLivePatchSettings>()->ManifestURL;
	if (IFileManager::Get().FileExists(*File))
	{
		TArray<uint8> Local;
		EGManifest::FRelease Checked;
		const bool bValid = EGManifest::ReadFile(File, Local) && Channel->Inspect(Local, Checked);
		if (bValid && (URL.IsEmpty() || Checked.Revision > Channel->LatestRevision()))
		{
			return InspectManifest(MoveTemp(Local), {});
		}
		if (!bValid && URL.IsEmpty())
		{
			Publish(EEGManifestState::Rejected);
			return false;
		}
	}
	if (URL.IsEmpty())
	{
		PublishReady();
		return true;
	}
	return Download(URL);
}

bool UEGLivePatchSubsystem::InspectManifest(TArray<uint8> Body, const FString& URL)
{
	EGManifest::FRelease Next;
	if (!Channel->Inspect(Body, Next))
	{
		Publish(EEGManifestState::Rejected);
		return false;
	}
	if (Next.Revision == Channel->LatestRevision())
	{
		PublishReady();
		return true;
	}
	if (!Next.Picture.IsSet())
	{
		if (!Channel->Offer(Body))
		{
			Publish(EEGManifestState::Rejected);
			return false;
		}
		PendingTitle = nullptr;
		PublishReady();
		return true;
	}

	// A signed digest selects a sibling on the same origin, never an arbitrary URL or disk path.
	auto Job = MakeShared<EGManifest::FTitleJob>();
	Job->Envelope = MoveTemp(Body);
	Job->Picture = Next.Picture;
	Job->Cache = Location(TEXT("cache")) / Next.Picture.Filename();
	if (URL.IsEmpty())
	{
		Job->LocalSource = Location(TEXT("images")) / Next.Picture.Filename();
	}
	else
	{
		FString Base = URL;
		int32 Index;
		if (URL.FindChar('?', Index))
		{
			Base.LeftInline(Index);
		}
		if (!Base.FindLastChar('/', Index))
		{
			Publish(EEGManifestState::Rejected);
			return false;
		}
		Job->RemoteSource = Base.Left(Index + 1) + TEXT("images/") + Next.Picture.Filename();
	}
	Prepare(Job);
	return true;
}

void UEGLivePatchSubsystem::Prepare(TSharedPtr<EGManifest::FTitleJob> Job, TArray<uint8> Data)
{
	using EResult = EGManifest::FTitleJob::EResult;
	if (State != EEGManifestState::Polling)
	{
		Publish(EEGManifestState::Polling);
	}
	if (!Channel)
	{
		return;
	}
	auto* Codec = &FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
	const TWeakObjectPtr<ThisClass> WeakThis(this);
	const TWeakPtr<EGManifest::FChannel> Owner = Channel;
	PictureTask = Async(EAsyncExecution::ThreadPool,
		[Job, Data = MoveTemp(Data), Codec, WeakThis, Owner]() mutable
		{
			const EResult Result = Job->Prepare(*Codec, MoveTemp(Data));
			AsyncTask(ENamedThreads::GameThread, [Job, Result, WeakThis, Owner]()
			{
				auto* Self = WeakThis.Get();
				if (!Self || !Self->Channel || Owner.Pin() != Self->Channel)
				{
					return;
				}
				switch (Result)
				{
					case EResult::Fetch: Self->Download(Job->RemoteSource, Job); break;
					case EResult::Ready: Self->OfferPicture(*Job); break;
					case EResult::DiskError: Self->Publish(EEGManifestState::SaveFailed); break;
					default: Self->Publish(EEGManifestState::Rejected); break;
				}
			});
		});
}

void UEGLivePatchSubsystem::OfferPicture(const EGManifest::FTitleJob& Job)
{
	const bool bAccepted = Channel->Offer(Job.Envelope, [this, &Job](const EGManifest::FPicture& Info)
	{
		auto* Texture = Job.CreateTexture();
		if (!Texture)
		{
			return false;
		}
		PendingTitle = Texture;
		UE_LOG(LogTemp, Display, TEXT("EGLivePatch title ready: %d bytes (%s)"), Info.Size,
			   Job.bCacheHit ? TEXT("cache") : TEXT("new"));
		return true;
	});
	Publish(bAccepted ? EEGManifestState::Available : EEGManifestState::Rejected);
}

bool UEGLivePatchSubsystem::Download(const FString& URL, TSharedPtr<EGManifest::FTitleJob> Picture)
{
	if (!EGManifest::AllowedAddress(URL) || InFlight)
	{
		Publish(EEGManifestState::Rejected);
		return false;
	}
	const int32 Limit = Picture ? Picture->Picture.Size : EGManifest::MaxBytes;
	auto Buffer = MakeShared<FManifestStream, ESPMode::ThreadSafe>(Limit);
	auto Request = FHttpModule::Get().CreateRequest();
	Request->SetVerb(TEXT("GET"));
	Request->SetURL(URL);
	Request->SetTimeout(Picture ? 20.f : 8.f);
	Request->SetHeader(TEXT("Accept"), Picture ? TEXT("image/png") : TEXT("application/json"));
	Request->SetHeader(TEXT("Cache-Control"), TEXT("no-cache"));
	Request->SetDelegateThreadPolicy(EHttpRequestDelegateThreadPolicy::CompleteOnGameThread);
	if (!Request->SetResponseBodyReceiveStreamDelegateV2(
			FHttpRequestStreamDelegateV2::CreateSP(Buffer, &FManifestStream::Receive)))
	{
		Publish(EEGManifestState::Unavailable);
		return false;
	}
	Request->OnProcessRequestComplete().BindWeakLambda(
		this, [this, Buffer, URL, Picture](FHttpRequestPtr Sent, FHttpResponsePtr Response, bool bConnected)
		{
			if (Sent != InFlight || !Channel)
			{
				return;
			}
			InFlight.Reset();
			if (!bConnected || !Response || !Response->GetEffectiveURL().Equals(URL, ESearchCase::CaseSensitive))
			{
				Publish(EEGManifestState::Unavailable);
				return;
			}
			if (!Picture && Response->GetResponseCode() == 204)
			{
				PublishReady();
				return;
			}
			TArray<uint8> Bytes;
			{
				FScopeLock Lock(&Buffer->Guard);
				if (!Buffer->bFailed && Response->GetResponseCode() == 200)
				{
					Bytes = MoveTemp(Buffer->Data);
				}
			}
			if (Bytes.IsEmpty() || (Picture && Bytes.Num() != Picture->Picture.Size))
			{
				Publish(EEGManifestState::Rejected);
				return;
			}
			if (Picture)
			{
				Prepare(Picture, MoveTemp(Bytes));
			}
			else
			{
				InspectManifest(MoveTemp(Bytes), URL);
			}
		});
	InFlight = Request;
	if (State != EEGManifestState::Polling)
	{
		Publish(EEGManifestState::Polling);
	}
	if (InFlight != Request)
	{
		return false;
	}
	if (Request->ProcessRequest())
	{
		return true;
	}
	if (InFlight == Request)
	{
		Request->OnProcessRequestComplete().Unbind();
		InFlight.Reset();
		Publish(EEGManifestState::Unavailable);
	}
	return false;
}

bool UEGLivePatchSubsystem::ConfirmManifest(int32 ExpectedRevision)
{
	if (!Channel || bDispatching || State == EEGManifestState::Polling || !Channel->Candidate().IsSet() ||
		Channel->Candidate()->Revision != ExpectedRevision || !AtTitle())
	{
		return false;
	}
	const auto& Art = Channel->Candidate()->Picture;
	if (Art.IsSet())
	{
		TArray<uint8> Bytes;
		if (!PendingTitle || !EGManifest::ReadFile(Location(TEXT("cache")) / Art.Filename(), Bytes, Art.Size) ||
			!Art.Matches(Bytes))
		{
			Publish(EEGManifestState::Rejected);
			return false;
		}
	}
	const auto File = Location(TEXT("confirmed.json"));
	const bool bDone = Channel->Confirm(ExpectedRevision, true,
										[&](TConstArrayView<uint8> Data) { return EGManifest::StoreFile(File, Data); });
	if (bDone)
	{
		ActiveTitle = PendingTitle;
		PendingTitle = nullptr;
		UE_LOG(LogTemp, Display, TEXT("EGLivePatch confirmed r%d, opening gold=%d, title=%s"),
			   ExpectedRevision, Channel->Active().StartingGold.Get(-1), ActiveTitle ? TEXT("PNG") : TEXT("courtyard"));
	}
	Publish(bDone ? EEGManifestState::Current : EEGManifestState::SaveFailed);
	return bDone;
}

void UEGLivePatchSubsystem::Deinitialize()
{
	FTSTicker::RemoveTicker(TickHandle);
	TickHandle.Reset();
	if (InFlight)
	{
		InFlight->OnProcessRequestComplete().Unbind();
		InFlight->CancelRequest();
		InFlight.Reset();
	}
	Channel.Reset();
	if (PictureTask.IsValid())
	{
		PictureTask.Wait();
	}
	ActiveTitle = nullptr;
	PendingTitle = nullptr;
	Changed.Clear();
	State = EEGManifestState::Unavailable;
	Super::Deinitialize();
}
