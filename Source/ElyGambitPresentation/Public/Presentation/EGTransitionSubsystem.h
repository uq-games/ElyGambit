#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "EGTransitionSubsystem.generated.h"

UENUM(BlueprintType)
enum class EEGTravelState : uint8 { Idle, ToMenu, Failed };

/** Local map travel has one outstanding request and no retained references to the retiring world. */
UCLASS()
class ELYGAMBITPRESENTATION_API UEGTransitionSubsystem final : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
    UFUNCTION(BlueprintCallable) bool MainMenu();
    UFUNCTION(BlueprintPure) EEGTravelState State() const {return Current;}
    UFUNCTION(BlueprintPure) bool IsBusy() const {return Current==EEGTravelState::ToMenu;}
    void Arrived(UWorld* World);
    FSimpleMulticastDelegate OnChanged;
private:
    void Failed(UWorld* World,ETravelFailure::Type Type,const FString& Message);
    void Publish(EEGTravelState Next);
    EEGTravelState Current=EEGTravelState::Idle;
    FName Pending;
};
