#include "Presentation/EGPresentationWorldSubsystem.h"

#include "Animation/AnimSequence.h"
#include "Board/EGChessUnit.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Combat/EGBattleSubsystem.h"
#include "Components/AudioComponent.h"
#include "EGGameConfigDataAsset.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "MediaPlayer.h"
#include "MediaSource.h"
#include "MediaTexture.h"
#include "Misc/App.h"
#include "Presentation/EGAudioSubsystem.h"
#include "Presentation/EGSettlementDirector.h"
#include "Run/EGRunDirectorSubsystem.h"
#include "Sound/SoundBase.h"

UTexture* UEGPresentationWorldSubsystem::MovieFrame() const {return Picture.Get();}

FText UEGPresentationWorldSubsystem::Speaker() const
{
    const auto* Data=EGGameData::Config();
    return Data && Data->Finale.IsValidIndex(ClosingIndex)?Data->Finale[ClosingIndex].Speaker:FText::GetEmpty();
}

FText UEGPresentationWorldSubsystem::Subtitle() const
{
    const auto* Data=EGGameData::Config();
    return Data && Data->Finale.IsValidIndex(ClosingIndex)?Data->Finale[ClosingIndex].Subtitle:FText::GetEmpty();
}

void UEGPresentationWorldSubsystem::ResetMovie()
{
    if (Voice.IsValid()) Voice->Stop();
    Voice.Reset();
    if (Media)
    {
        Media->OnMediaOpened.RemoveAll(this);
        Media->OnMediaOpenFailed.RemoveAll(this);
        Media->OnEndReached.RemoveAll(this);
        Media->Close();
    }
    if (Picture) Picture->SetMediaPlayer(nullptr);
    Picture=nullptr;
    Media=nullptr;
    BeatDeadline=0.;
    bMovieEnded=false;
}

bool UEGPresentationWorldSubsystem::BeginMovie(UObject* Source)
{
    auto* Movie=Cast<UMediaSource>(Source);
    if (!Movie || !FApp::CanEverRender() || bClosed || GetWorld()->bIsTearingDown) return false;
    ResetMovie();
    Media=NewObject<UMediaPlayer>(this);
    Picture=NewObject<UMediaTexture>(this);
    Picture->SetMediaPlayer(Media);
    Picture->UpdateResource();
    Media->PlayOnOpen=true;
    Media->OnMediaOpened.AddDynamic(this,&ThisClass::MovieOpened);
    Media->OnMediaOpenFailed.AddDynamic(this,&ThisClass::MovieFailed);
    Media->OnEndReached.AddDynamic(this,&ThisClass::MovieFinished);
    BeatDeadline=FPlatformTime::Seconds()+12.;
    if (Media->OpenSource(Movie)) return true;
    UE_LOG(LogTemp,Warning,TEXT("Failed to open presentation media %s"),*GetNameSafe(Movie));
    ResetMovie();
    return false;
}

void UEGPresentationWorldSubsystem::MovieOpened(FString Address)
{
    if (!Media || bClosed) return;
    ++OpenedCount;
    const double Duration=Media->GetDuration().GetTotalSeconds();
    BeatDeadline=FPlatformTime::Seconds()+(Duration>0. && Duration<300. ? Duration+3. : 30.);
    UE_LOG(LogTemp,Log,TEXT("EG cinematic opened beat=%d duration=%.3fs"),ClosingIndex,Duration);
}

void UEGPresentationWorldSubsystem::MovieFailed(FString Address)
{
    UE_LOG(LogTemp,Warning,TEXT("EG cinematic media open failed on beat %d"),ClosingIndex);
    bMovieEnded=true;
}

void UEGPresentationWorldSubsystem::MovieFinished()
{
    // Closing MediaPlayer in its own decoder callback can re-enter the next beat. Tick advances once.
    if (!bMovieEnded) ++CompletedCount;
    bMovieEnded=true;
    UE_LOG(LogTemp,Log,TEXT("EG cinematic completed beat=%d"),ClosingIndex);
}

bool UEGPresentationWorldSubsystem::BeginInterlude(FGuid Token,AEGChessUnit& Actor,FGameplayTag Cue)
{
    if (Current!=EEGSceneState::Board || bOwnWorldPause || PauseOwner.IsValid() ||
        !Token.IsValid() || !Actor.IsFighting() || GetWorld()->IsPaused() || !Cue.IsValid()) return false;
    auto* Data=EGGameData::Config();
    if (!Data || !BeginMovie(Data->TransformationMovie.Get())) return false;
    bOwnWorldPause=UGameplayStatics::SetGamePaused(GetWorld(),true);
    if (!bOwnWorldPause) {ResetMovie();return false;}
    PauseOwner=Token;
    Publish(EEGSceneState::Transformation);
    return true;
}

void UEGPresentationWorldSubsystem::EndInterlude(FGuid Token)
{
    if (Token!=PauseOwner || !Token.IsValid()) return;
    PauseOwner.Invalidate();
    ResetMovie();
    if (bOwnWorldPause && GetWorld() && !GetWorld()->bIsTearingDown)
        UGameplayStatics::SetGamePaused(GetWorld(),false);
    bOwnWorldPause=false;
    if (!bClosed && Current==EEGSceneState::Transformation) Publish(EEGSceneState::Board);
}

void UEGPresentationWorldSubsystem::FinishMovie()
{
    if (Current==EEGSceneState::Transformation)
    {
        const auto Token=PauseOwner;
        if (!Battle || !Battle->ReleaseInterlude(Token)) EndInterlude(Token);
    }
    else if (Current==EEGSceneState::Finale) NextBeat();
}

void UEGPresentationWorldSubsystem::BeginFinale()
{
    if (bClosed || Current==EEGSceneState::Finale) return;
    if (Audio) Audio->SetMusic(NAME_None);
    Current=EEGSceneState::Finale;
    ClosingIndex=INDEX_NONE;
    NextBeat();
}

void UEGPresentationWorldSubsystem::NextBeat()
{
    ResetMovie();
    const auto* Config=EGGameData::Config();
    if (bClosed || Current!=EEGSceneState::Finale || !Config) return;
    while (Config->Finale.IsValidIndex(++ClosingIndex))
    {
        const auto& Line=Config->Finale[ClosingIndex];
        if (!Line.Movie.IsNull())
        {
            if (!BeginMovie(Line.Movie.Get())) continue;
        }
        else Dialogue(Line);
        OnSceneChanged.Broadcast();
        return;
    }
    EndFinale();
}

void UEGPresentationWorldSubsystem::Dialogue(const FEGClosingBeat& Line)
{
    if (IsValid(Masters))
    {
        Masters->Address(Line.Animation.Get());
        if (!Closeup) Closeup=GetWorld()->SpawnActor<ACameraActor>();
        if (Closeup)
        {
            const auto Target=Masters->Focus();
            const auto Axis=Masters->Facing();
            const auto Eye=Target+Axis*Line.CloseUp.Y+FVector::CrossProduct(FVector::UpVector,Axis)*Line.CloseUp.X+
                FVector::UpVector*Line.CloseUp.Z*.25;
            Closeup->SetActorLocationAndRotation(Eye,(Target-Eye).Rotation());
            Closeup->GetCameraComponent()->SetConstraintAspectRatio(false);
            Closeup->GetCameraComponent()->SetFieldOfView(Line.FieldOfView);
            if (auto* PC=GetWorld()->GetFirstPlayerController()) PC->SetViewTargetWithBlend(Closeup,.22f);
        }
    }
    auto* Sound=Line.Voice.Get();
    if (Audio) Voice=Audio->Play(TEXT("Finale"),Sound,EEGAudioBus::Voice);
    const double VoiceSeconds=Sound?Sound->GetDuration():0.;
    BeatDeadline=FPlatformTime::Seconds()+FMath::Clamp(VoiceSeconds+.45,2.3,18.);
    UE_LOG(LogTemp,Log,TEXT("EG cinematic dialogue beat=%d voice=%s"),ClosingIndex,*GetNameSafe(Sound));
}

void UEGPresentationWorldSubsystem::EndFinale()
{
    if (Current!=EEGSceneState::Finale) return;
    ResetMovie();
    ClosingIndex=INDEX_NONE;
    if (IsValid(Tactical))
        if (auto* PC=GetWorld()->GetFirstPlayerController()) PC->SetViewTarget(Tactical);
    if (IsValid(Closeup)) Closeup->Destroy();
    Closeup=nullptr;
    if (Audio) Audio->SetMusic(TEXT("Victory"));
    Publish(EEGSceneState::Board);
}
