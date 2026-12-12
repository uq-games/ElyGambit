#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Game/EGMenuEdition.h"
#include "EGMenuLiveWidget.generated.h"

class UButton;
class UImage;
class UTextBlock;
class UEGOpeningWidget;
class IHttpRequest;

/** Preview a validated content edition. GameMode alone commits it when starting a run. */
UCLASS()
class UEGMenuLiveWidget final : public UUserWidget
{
    GENERATED_BODY()
public:
    void Attach(UEGOpeningWidget* Owner);
    bool BeginEdition(AEGDemoGameMode* Mode);
    bool UsesArt() const {return Current>1;}
    bool ShowingNotes() const {return Notes!=nullptr;}
    virtual void NativeOnInitialized() override;
    virtual void NativeTick(const FGeometry& Geometry, float DeltaSeconds) override;
    virtual void NativeDestruct() override;
private:
    UFUNCTION() void UpdateClicked();
    UFUNCTION() void OpenNotes();
    UFUNCTION() void CloseNotes();
    UPROPERTY(Transient) TObjectPtr<class UCanvasPanel> Notes;
    FEGMenuEdition Data;
    FLinearColor AccentColor=FLinearColor::White;
    void Fetch();
    void RefreshOffer(const FString& State, int32 Target, int32 Size, int32 Received);
    bool Apply(const FString& Layout, const TArray<uint8>& Bytes, const FString& Checksum);
    void Report(const FString& Message);
    UPROPERTY(Transient) TObjectPtr<UImage> Art;
    UPROPERTY(Transient) TObjectPtr<UImage> Previous;
    UPROPERTY(Transient) TObjectPtr<UTextBlock> Status;
    UPROPERTY(Transient) TObjectPtr<UTextBlock> Edition;
    UPROPERTY(Transient) TObjectPtr<UButton> Details;
    UPROPERTY(Transient) TObjectPtr<UButton> Update;
    UPROPERTY(Transient) TObjectPtr<UImage> Notice;
    UPROPERTY(Transient) TObjectPtr<class UProgressBar> Progress;
    UPROPERTY(Transient) TArray<TObjectPtr<UButton>> Actions;
    TSharedPtr<IHttpRequest, ESPMode::ThreadSafe> Pending;
    FString Tag;
    FString Token, Endpoint, Command, Offer, Phase;
    float PollIn = 0.f;
    float Fade = 0.f;
    int32 Current = 1;
    bool bLeaving = false;
};
