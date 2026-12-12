#include "Game/EGHotUpdateSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "TimerManager.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

void UEGHotUpdateSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    if (IsRunningCommandlet() || IsRunningDedicatedServer() || FParse::Param(FCommandLine::Get(),TEXT("EGMenuLive")) ||
        !FParse::Param(FCommandLine::Get(), TEXT("EGHotUpdate"))) return;
    if (!GConfig->GetString(TEXT("/Script/EngineSettings.GeneralProjectSettings"),
        TEXT("ProjectVersion"), Version, GGameIni) || Version.IsEmpty()) return;
    bEnabled = true;
    const FString Dir = FPaths::ProjectSavedDir() / TEXT("HotUpdate");
    IFileManager::Get().MakeDirectory(*Dir, true);
    Cache = Dir / TEXT("latest.json");
    FString Body;
    if (IFileManager::Get().FileSize(*Cache) <= 4096 &&
        FFileHelper::LoadFileToString(Body, *Cache) && Accept(Body)) Trace(TEXT("cache"));
    GetGameInstance()->GetTimerManager().SetTimer(PollTimer, this, &ThisClass::Poll, 10.f, true);
    Poll();
}

void UEGHotUpdateSubsystem::Deinitialize()
{
    bEnabled = false;
    GetGameInstance()->GetTimerManager().ClearTimer(PollTimer);
    if (Pending)
    {
        Pending->OnProcessRequestComplete().Unbind();
        Pending->CancelRequest();
        Pending.Reset();
    }
    if (Banner)
    {
        if (auto* Viewport = GetGameInstance()->GetGameViewportClient())
            Viewport->RemoveViewportWidgetContent(Banner.ToSharedRef());
        Banner.Reset();
    }
    Super::Deinitialize();
}

bool UEGHotUpdateSubsystem::Accept(const FString& Body)
{
    TSharedPtr<FJsonObject> Obj;
    if (Body.Len() > 4096 || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Body), Obj)
        || !Obj || Obj->Values.Num() != 4) return false;
    FString Client;
    double Schema, Rev, Amount;
    if (!Obj->HasTypedField<EJson::String>(TEXT("compatibleClient")) ||
        !Obj->TryGetStringField(TEXT("compatibleClient"), Client) || Client != Version ||
        !Obj->HasTypedField<EJson::Number>(TEXT("schemaVersion")) ||
        !Obj->TryGetNumberField(TEXT("schemaVersion"), Schema) || Schema != 1 ||
        !Obj->HasTypedField<EJson::Number>(TEXT("revision")) ||
        !Obj->TryGetNumberField(TEXT("revision"), Rev) || !FMath::IsFinite(Rev) ||
        Rev <= Revision || Rev > MAX_int32 || Rev != static_cast<int32>(Rev) ||
        !Obj->HasTypedField<EJson::Number>(TEXT("startingGold")) ||
        !Obj->TryGetNumberField(TEXT("startingGold"), Amount) || !FMath::IsFinite(Amount) ||
        Amount < 0 || Amount > 99 || Amount != static_cast<int32>(Amount)) return false;
    Revision = static_cast<int32>(Rev);
    Gold = static_cast<int32>(Amount);
    return true;
}

void UEGHotUpdateSubsystem::Poll()
{
    ShowStatus();
    if (!bEnabled || Pending) return;
    Pending = FHttpModule::Get().CreateRequest();
    Pending->SetURL(TEXT("http://127.0.0.1:18761/config.json"));
    Pending->SetVerb(TEXT("GET"));
    Pending->SetTimeout(3.f);
    Pending->OnProcessRequestComplete().BindWeakLambda(this,
        [this](FHttpRequestPtr Request, FHttpResponsePtr Response, bool bOk)
    {
        if (!bEnabled || Request != Pending) return;
        Pending.Reset();
        if (!bOk || !Response || Response->GetResponseCode() != 200 ||
            Response->GetContent().Num() > 4096) return;
        const FString Body = Response->GetContentAsString();
        if (!Accept(Body)) return;
        const FString Temp = Cache + TEXT(".tmp");
        if (FFileHelper::SaveStringToFile(Body, *Temp, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
            IFileManager::Get().Move(*Cache, *Temp, true);
        Trace(TEXT("received"));
        ShowStatus();
    });
    if (!Pending->ProcessRequest()) Pending.Reset();
}

void UEGHotUpdateSubsystem::SnapshotForRun(int32& StartingGold)
{
    if (!bEnabled) return;
    if (Revision > 0) StartingGold = Gold;
    RunRevision = Revision;
    RunGold = StartingGold;
    ShowStatus();
}

void UEGHotUpdateSubsystem::RecordOpening(int64 ActualGold)
{
    if (bEnabled) Trace(FString::Printf(TEXT("start actual=%lld"), ActualGold));
}

void UEGHotUpdateSubsystem::Trace(const FString& Event) const
{
    const FString Line = FString::Printf(TEXT("%s pid=%u %s client=%s latest=%d next=%d run=%d opening=%d\n"),
        *FDateTime::UtcNow().ToIso8601(), FPlatformProcess::GetCurrentProcessId(), *Event, *Version,
        Revision, Gold, RunRevision, RunGold);
    FFileHelper::SaveStringToFile(Line, *(FPaths::GetPath(Cache) / TEXT("events.log")),
        FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
}

void UEGHotUpdateSubsystem::ShowStatus()
{
    auto* Viewport = GetGameInstance()->GetGameViewportClient();
    if (!Viewport) return;
    if (Banner) Viewport->RemoveViewportWidgetContent(Banner.ToSharedRef());
    const FString Latest = Revision ? FString::Printf(TEXT("r%d / %d"), Revision, Gold) : TEXT("default");
    const FString Active = RunRevision >= 0 ? FString::Printf(TEXT("r%d / %d"), RunRevision, RunGold) : TEXT("--");
    Banner = SNew(SBox).Visibility(EVisibility::HitTestInvisible).HAlign(HAlign_Center)
        .VAlign(VAlign_Top).Padding(FMargin(0, 3, 0, 0))
        [SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("EG  %s     NEXT  %s     RUN  %s"),
            *Version, *Latest, *Active))).ColorAndOpacity(FLinearColor(0.5f, 1.f, 0.9f))
            .ShadowOffset(FVector2D(1,1)).ShadowColorAndOpacity(FLinearColor::Black)];
    Viewport->AddViewportWidgetContent(Banner.ToSharedRef(), 10000);
}
