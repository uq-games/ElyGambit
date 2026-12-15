#include "Run/EGRunResourceSubsystem.h"

#include "EGGameConfigDataAsset.h"
#include "EGRunDataAsset.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"

bool UEGRunResourceSubsystem::Request(const UEGRunDataAsset& Run, FEGResourcesReady Ready, bool bBlocking)
{
    Release();
    if (!UAssetManager::IsInitialized() || !Ready.IsBound()) return false;
    auto& Assets=UAssetManager::Get();
    TSet<FSoftObjectPath> Paths;
    Paths.Add(FSoftObjectPath(&Run));
    // Pin gameplay forms and grants before resolving options. Rigs are streamed separately by the view.
    for (FName Type : {FName(TEXT("Hero")), FName(TEXT("Card")), FName(TEXT("AbilitySet")), FName(TEXT("Stigmata"))})
    {
        TArray<FPrimaryAssetId> Ids;
        Assets.GetPrimaryAssetIdList(Type,Ids);
        if (Ids.IsEmpty()) return false;
        for (const auto& Id : Ids) Paths.Add(Assets.GetPrimaryAssetPath(Id));
    }
    Required=Paths.Array();
    const auto Ticket=Generation;
    Completion=MoveTemp(Ready);
    auto& Stream=Assets.GetStreamableManager();
    Catalog=Stream.RequestAsyncLoad(Required,FStreamableDelegate::CreateUObject(this,
        &UEGRunResourceSubsystem::Complete,Ticket),FStreamableManager::AsyncLoadHighPriority);
    if (!Catalog)
    {
        Completion.Unbind();
        return false;
    }
    if (bBlocking)
    {
        auto Handle=Catalog;
        Handle->WaitUntilComplete();
        Complete(Ticket);
    }
    return true;
}

void UEGRunResourceSubsystem::Complete(uint64 RequestId)
{
    if (RequestId!=Generation || !Completion.IsBound() || !GetWorld() || GetWorld()->bIsTearingDown) return;
    bReady=true;
    for (const auto& Path:Required)
    {
        if (Path.ResolveObject()) continue;
        UE_LOG(LogTemp,Error,TEXT("Required primary asset unresolved: %s"),*Path.ToString());
        bReady=false;
    }
    auto Handler=MoveTemp(Completion);
    Completion.Unbind();
    Handler.ExecuteIfBound(bReady);
}

void UEGRunResourceSubsystem::Pin(const TArray<FSoftObjectPath>& Paths, FSimpleDelegate Loaded)
{
    if (Paths.IsEmpty()) {Loaded.ExecuteIfBound();return;}
    const auto Ticket=Generation;
    auto Callback=FStreamableDelegate::CreateWeakLambda(this,[this,Ticket,Loaded]()
    {
        if (Generation==Ticket && GetWorld() && !GetWorld()->bIsTearingDown) Loaded.ExecuteIfBound();
    });
    if (auto Handle=UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths,MoveTemp(Callback)))
        Pinned.Add(Handle);
}

void UEGRunResourceSubsystem::Release()
{
    ++Generation;
    bReady=false;
    Completion.Unbind();
    if (Catalog) Catalog->CancelHandle();
    Catalog.Reset();
    for (auto& Handle:Pinned) if (Handle) Handle->CancelHandle();
    Pinned.Reset();
    Required.Reset();
}

void UEGRunResourceSubsystem::Deinitialize()
{
    Release();
    Super::Deinitialize();
}
