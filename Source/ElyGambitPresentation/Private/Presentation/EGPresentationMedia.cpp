#include "Presentation/EGPresentationWorldSubsystem.h"

#include "Board/EGChessUnit.h"
#include "Combat/EGBattleSubsystem.h"
#include "EGGameConfigDataAsset.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "MediaPlayer.h"
#include "MediaSource.h"
#include "MediaTexture.h"
#include "Misc/App.h"

UTexture* UEGPresentationWorldSubsystem::MovieFrame() const
{
	return Picture.Get();
}

FText UEGPresentationWorldSubsystem::Speaker() const
{
	return FText::GetEmpty();
}

FText UEGPresentationWorldSubsystem::Subtitle() const
{
	return FText::GetEmpty();
}

void UEGPresentationWorldSubsystem::ResetMovie()
{
	if (Media)
	{
		Media->OnMediaOpened.RemoveAll(this);
		Media->OnMediaOpenFailed.RemoveAll(this);
		Media->OnEndReached.RemoveAll(this);
		Media->Close();
	}
	if (Picture)
	{
		Picture->SetMediaPlayer(nullptr);
	}
	Picture = nullptr;
	Media = nullptr;
	BeatDeadline = 0.;
	bMovieEnded = false;
}

bool UEGPresentationWorldSubsystem::BeginMovie(UObject* Source)
{
	auto* Movie = Cast<UMediaSource>(Source);
	if (!Movie || !FApp::CanEverRender() || bClosed || GetWorld()->bIsTearingDown)
	{
		return false;
	}
	ResetMovie();
	Media = NewObject<UMediaPlayer>(this);
	Picture = NewObject<UMediaTexture>(this);
	Picture->SetMediaPlayer(Media);
	Picture->UpdateResource();
	Media->PlayOnOpen = true;
	Media->OnMediaOpened.AddDynamic(this, &ThisClass::MovieOpened);
	Media->OnMediaOpenFailed.AddDynamic(this, &ThisClass::MovieFailed);
	Media->OnEndReached.AddDynamic(this, &ThisClass::MovieFinished);
	BeatDeadline = FPlatformTime::Seconds() + 12.;
	if (Media->OpenSource(Movie))
	{
		return true;
	}
	UE_LOG(LogTemp, Warning, TEXT("Failed to open presentation media %s"), *GetNameSafe(Movie));
	ResetMovie();
	return false;
}

void UEGPresentationWorldSubsystem::MovieOpened(FString Address)
{
	if (!Media || bClosed)
	{
		return;
	}
	++OpenedCount;
	const double Duration = Media->GetDuration().GetTotalSeconds();
	BeatDeadline = FPlatformTime::Seconds() + (Duration > 0. && Duration < 300. ? Duration + 3. : 30.);
	UE_LOG(LogTemp, Log, TEXT("EG transformation opened duration=%.3fs"), Duration);
}

void UEGPresentationWorldSubsystem::MovieFailed(FString Address)
{
	UE_LOG(LogTemp, Warning, TEXT("EG transformation media open failed"));
	bMovieEnded = true;
}

void UEGPresentationWorldSubsystem::MovieFinished()
{
	// Closing MediaPlayer in its own decoder callback can re-enter gameplay. Tick advances once.
	if (!bMovieEnded)
	{
		++CompletedCount;
	}
	bMovieEnded = true;
	UE_LOG(LogTemp, Log, TEXT("EG transformation completed"));
}

bool UEGPresentationWorldSubsystem::BeginInterlude(FGuid Token, AEGChessUnit& Actor, FGameplayTag Cue)
{
	if (Current != EEGSceneState::Board || bOwnWorldPause || PauseOwner.IsValid() || !Token.IsValid() ||
		!Actor.IsFighting() || GetWorld()->IsPaused() || !Cue.IsValid())
	{
		return false;
	}
	auto* Data = EGGameData::Config();
	if (!Data || !BeginMovie(Data->TransformationMovie.Get()))
	{
		return false;
	}
	bOwnWorldPause = UGameplayStatics::SetGamePaused(GetWorld(), true);
	if (!bOwnWorldPause)
	{
		ResetMovie();
		return false;
	}
	PauseOwner = Token;
	Publish(EEGSceneState::Transformation);
	return true;
}

void UEGPresentationWorldSubsystem::EndInterlude(FGuid Token)
{
	if (Token != PauseOwner || !Token.IsValid())
	{
		return;
	}
	PauseOwner.Invalidate();
	ResetMovie();
	if (bOwnWorldPause && GetWorld() && !GetWorld()->bIsTearingDown)
	{
		UGameplayStatics::SetGamePaused(GetWorld(), false);
	}
	bOwnWorldPause = false;
	if (!bClosed && Current == EEGSceneState::Transformation)
	{
		Publish(EEGSceneState::Board);
	}
}

void UEGPresentationWorldSubsystem::FinishMovie()
{
	if (Current == EEGSceneState::Transformation)
	{
		const auto Token = PauseOwner;
		if (!Battle || !Battle->ReleaseInterlude(Token))
		{
			EndInterlude(Token);
		}
	}
}
