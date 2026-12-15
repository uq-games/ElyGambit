#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "EGOpeningDirector.generated.h"

class ACameraActor;
class AEGChessBoard;
class AEGSettlementDirector;
class ALevelSequenceActor;
class ASkeletalMeshActor;
class UAnimSequence;
class UEGHeroDataAsset;
class ULevelSequence;
class ULevelSequencePlayer;
struct FEGTitleScene;

UENUM(BlueprintType)
enum class EEGOpeningState : uint8 { Dormant, Title, Orbit, Walking, Braking, Settling, Complete, Cancelled };

/** The title camera and the orbit share the board world. Only the title doubles exist before Start. */
UCLASS()
class ELYGAMBITPRESENTATION_API UEGOpeningDirector final : public UObject
{
    GENERATED_BODY()
public:
    bool ShowTitle(AEGChessBoard& Board);
    bool Begin(AEGChessBoard& Board,ACameraActor& Tactical,AEGSettlementDirector& Stage,ULevelSequence* Timeline,FGuid Campaign);
    void Advance();
    void Cancel();
    bool Skip();
    EEGOpeningState State() const {return Current;}

private:
    static ASkeletalMeshActor* CreateDouble(UWorld& World,UEGHeroDataAsset* Form,UAnimSequence* Clip,
        FVector Location,FVector Facing,float Yaw,float Rate);
    void MoveCamera(double Time);
    bool PrepareWalk(AEGChessBoard& Board,const FEGTitleScene& Scene);
    bool Walk(double Time,const FEGTitleScene& Scene);
    void Dock();
    UFUNCTION() void Complete();
    void ResetPlayer();
    UPROPERTY(Transient) TObjectPtr<ULevelSequencePlayer> Player;
    UPROPERTY(Transient) TObjectPtr<ALevelSequenceActor> SequenceActor;
    UPROPERTY(Transient) TObjectPtr<ACameraActor> Moving;
    UPROPERTY(Transient) TObjectPtr<ASkeletalMeshActor> PlayerDouble;
    UPROPERTY(Transient) TObjectPtr<ASkeletalMeshActor> RivalDouble;
    TWeakObjectPtr<ACameraActor> Destination;
    TWeakObjectPtr<AEGSettlementDirector> Masters;
    FTransform FirstView;
    FTransform Station;
    FVector Focus=FVector::ZeroVector;
    TArray<FVector> Path;
    TArray<double> Distances;
    double ShowAt=0.;
    double SettleAt=0.;
    double WalkStart=0.;
    FGuid Run;
    EEGOpeningState Current=EEGOpeningState::Dormant;
};
