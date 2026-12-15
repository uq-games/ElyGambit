#include "Presentation/EGTransitionSubsystem.h"

#include "EGGameConfigDataAsset.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"

void UEGTransitionSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    if (GEngine) GEngine->OnTravelFailure().AddUObject(this,&ThisClass::Failed);
}

void UEGTransitionSubsystem::Deinitialize()
{
    if (GEngine) GEngine->OnTravelFailure().RemoveAll(this);
    OnChanged.Clear();
    Super::Deinitialize();
}

void UEGTransitionSubsystem::Publish(EEGTravelState Next)
{
    Current=Next;
    OnChanged.Broadcast();
}

bool UEGTransitionSubsystem::MainMenu()
{
    auto* World=GetWorld();
    if (IsBusy() || !World || World->bIsTearingDown || World->GetNetMode()!=NM_Standalone) return false;
    // Re-open the same board to discard the entire previous world, including paused effects and actors.
    const auto Target=EGGameData::BoardMapName();
    if (Target.IsNone() || UGameplayStatics::GetCurrentLevelName(World,true)!=FPackageName::GetShortName(Target)) return false;
    if (!FPackageName::DoesPackageExist(Target.ToString()))
    {
        Publish(EEGTravelState::Failed);
        return false;
    }
    Pending=Target;
    if (World->IsPaused()) UGameplayStatics::SetGamePaused(World,false);
    Publish(EEGTravelState::ToMenu);
    UGameplayStatics::OpenLevel(World,Target,true);
    return true;
}

void UEGTransitionSubsystem::Arrived(UWorld* World)
{
    if (!World || World->GetGameInstance()!=GetGameInstance()) return;
    if (IsBusy() && UGameplayStatics::GetCurrentLevelName(World,true)!=FPackageName::GetShortName(Pending)) return;
    Pending=NAME_None;
    Publish(EEGTravelState::Idle);
}

void UEGTransitionSubsystem::Failed(UWorld* World,ETravelFailure::Type Type,const FString& Message)
{
    if (IsBusy() && World && World->GetGameInstance()==GetGameInstance())
    {
        UE_LOG(LogTemp,Error,TEXT("EG map travel to %s failed: %s"),*Pending.ToString(),*Message);
        Pending=NAME_None;
        Publish(EEGTravelState::Failed);
    }
}
