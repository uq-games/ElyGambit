#include "EGLivePatchSubsystem.h"

#include "EGManifest.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"
#include "Subsystems/WorldSubsystem.h"

namespace
{
// Stream callbacks execute on the HTTP thread. They own no UObject references.
struct FManifestStream
{
    FCriticalSection Guard;
    TArray<uint8> Data;
    bool bFailed=false;
    void Receive(void* Address,int64& Length)
    {
        FScopeLock Lock(&Guard);
        if (bFailed || !Address || Length<0 || Length>EGManifest::MaxBytes-Data.Num())
        {
            bFailed=true;
            Length=0;
            return;
        }
        Data.Append(static_cast<const uint8*>(Address),int32(Length));
    }
};
}

FString UEGLivePatchSubsystem::Location(const TCHAR* Name) const
{
    return FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("LivePatch"),Name);
}

void UEGLivePatchSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    const auto Directory=FPaths::Combine(FPaths::ProjectPluginsDir(),TEXT("EGLivePatch"),TEXT("Resources"));
    TArray<uint8> Base,Key,Saved;
    Channel=MakeShared<EGManifest::FChannel>();
    if (!EGManifest::ReadFile(Directory/TEXT("manifest.pub"),Key) || Key.Num()!=88 ||
        !EGManifest::ReadFile(Directory/TEXT("base.json"),Base))
    {
        UE_LOG(LogTemp,Error,TEXT("Missing packaged 1.0 manifest or verification key"));
        return;
    }
    const FString PublicKey(Key.Num(),reinterpret_cast<const ANSICHAR*>(Key.GetData()));
    const auto Cached=Location(TEXT("confirmed.json"));
    const bool bReadable=!IFileManager::Get().FileExists(*Cached) || EGManifest::ReadFile(Cached,Saved);
    const bool bAccepted=Channel->Open(PublicKey,Base,bReadable?TConstArrayView<uint8>(Saved):TConstArrayView<uint8>());
    if (!Channel->Ready())
    {
        UE_LOG(LogTemp,Error,TEXT("The 1.0 baseline failed verification, retaining authored campaign defaults"));
        return;
    }
    State=bReadable && bAccepted?EEGManifestState::Current:EEGManifestState::Rejected;
    UE_LOG(LogTemp,Display,TEXT("EGLivePatch 1.0 verified. Active revision=%d"),Channel->Active().Revision);
    if (IsRunningCommandlet()) return;
    const int32 Interval=FMath::Clamp(GetDefault<UEGLivePatchSettings>()->PollSeconds,10,3600);
    TickHandle=FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this,&ThisClass::Poll),Interval);
    if (State==EEGManifestState::Current) RequestManifest();
}

FEGRunConfigSnapshot UEGLivePatchSubsystem::CaptureRunConfig() const
{
    return Channel?Channel->Active():FEGRunConfigSnapshot{};
}

bool UEGLivePatchSubsystem::AtTitle() const
{
    auto* World=GetWorld();
    if (!World || !World->IsGameWorld() || World->GetGameInstance()!=GetGameInstance() ||
        !World->HasBegunPlay() || World->bIsTearingDown || World->GetNetMode()!=NM_Standalone) return false;
    int32 Count=0;
    bool bAllowed=false;
    World->ForEachSubsystem<UWorldSubsystem>([&](UWorldSubsystem* Subsystem)
    {
        if (auto* Boundary=Cast<IEGTitleBoundary>(Subsystem))
        {
            ++Count;
            bAllowed=Boundary->IsAtTitle();
        }
    });
    return Count==1 && bAllowed;
}

FEGLivePatchStatus UEGLivePatchSubsystem::ReadPatchStatus() const
{
    FEGLivePatchStatus View;
    View.Active=CaptureRunConfig();
    View.State=State;
    if (Channel) View.Pending=Channel->Candidate();
    View.bCanConfirm=View.Pending.IsSet() && AtTitle();
    return View;
}

void UEGLivePatchSubsystem::Publish(EEGManifestState Next)
{
    if (!Channel) return;
    State=Next;
    TGuardValue<bool> Lock(bDispatching,true);
    Changed.Broadcast();
}

bool UEGLivePatchSubsystem::Poll(float DeltaSeconds)
{
    if (!Channel || !Channel->Ready()) return false;
    if (GetWorld() && GetWorld()->IsGameWorld() && !GetWorld()->bIsTearingDown) RequestManifest();
    return true;
}

bool UEGLivePatchSubsystem::RequestManifest()
{
    if (!Channel || !Channel->Ready() || InFlight || bDispatching) return false;
    const auto File=Location(TEXT("manifest.json"));
    TArray<uint8> Local;
    const bool bValid=!IFileManager::Get().FileExists(*File) || (EGManifest::ReadFile(File,Local) && Channel->Offer(Local));
    const auto& URL=GetDefault<UEGLivePatchSettings>()->ManifestURL;
    if (URL.IsEmpty())
    {
        Publish(!bValid?EEGManifestState::Rejected:
            Channel->Candidate().IsSet()?EEGManifestState::Available:EEGManifestState::Current);
        return bValid;
    }
    if (!EGManifest::AllowedAddress(URL)) {Publish(EEGManifestState::Rejected);return false;}
    auto Buffer=MakeShared<FManifestStream,ESPMode::ThreadSafe>();
    auto Request=FHttpModule::Get().CreateRequest();
    Request->SetVerb(TEXT("GET"));
    Request->SetURL(URL);
    Request->SetTimeout(8.f);
    Request->SetHeader(TEXT("Accept"),TEXT("application/json"));
    Request->SetHeader(TEXT("Cache-Control"),TEXT("no-cache"));
    Request->SetDelegateThreadPolicy(EHttpRequestDelegateThreadPolicy::CompleteOnGameThread);
    if (!Request->SetResponseBodyReceiveStreamDelegateV2(FHttpRequestStreamDelegateV2::CreateSP(Buffer,&FManifestStream::Receive)))
    {
        Publish(EEGManifestState::Unavailable);
        return false;
    }
    Request->OnProcessRequestComplete().BindWeakLambda(this,
        [this,Buffer](FHttpRequestPtr Sent,FHttpResponsePtr Response,bool bConnected)
        {
            if (Sent!=InFlight || !Channel) return;
            InFlight.Reset();
            if (!bConnected || !Response || Response->GetResponseCode()!=200 ||
                !EGManifest::AllowedAddress(Response->GetEffectiveURL()))
            {
                Publish(EEGManifestState::Unavailable);
                return;
            }
            bool bAccepted=false;
            {
                FScopeLock Lock(&Buffer->Guard);
                bAccepted=!Buffer->bFailed && Channel->Offer(Buffer->Data);
            }
            Publish(!bAccepted?EEGManifestState::Rejected:
                Channel->Candidate().IsSet()?EEGManifestState::Available:EEGManifestState::Current);
        });
    InFlight=Request;
    Publish(EEGManifestState::Polling);
    if (!InFlight) return false;
    if (Request->ProcessRequest()) return true;
    if (InFlight)
    {
        Request->OnProcessRequestComplete().Unbind();
        InFlight.Reset();
        Publish(EEGManifestState::Unavailable);
    }
    return false;
}

bool UEGLivePatchSubsystem::ConfirmManifest(int32 ExpectedRevision)
{
    if (!Channel || bDispatching || !Channel->Candidate().IsSet() ||
        Channel->Candidate()->Revision!=ExpectedRevision || !AtTitle()) return false;
    const auto File=Location(TEXT("confirmed.json"));
    const bool bDone=Channel->Confirm(ExpectedRevision,true,[&](TConstArrayView<uint8> Data)
    {
        return EGManifest::StoreFile(File,Data);
    });
    Publish(bDone?EEGManifestState::Current:EEGManifestState::SaveFailed);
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
    Changed.Clear();
    Channel.Reset();
    State=EEGManifestState::Unavailable;
    Super::Deinitialize();
}
