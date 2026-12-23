#include "Presentation/EGPresentationWorldSubsystem.h"

#include "Board/EGChessUnit.h"
#include "Combat/EGBattleSubsystem.h"
#include "EGGameConfigDataAsset.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "MediaPlayer.h"
#include "MediaPlaylist.h"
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

void UEGPresentationWorldSubsystem::AttachMovie()
{
	check(Media && !Picture);
	Picture = NewObject<UMediaTexture>(this);
	Picture->SetMediaPlayer(Media);
	Picture->UpdateResource();
	Media->OnMediaOpened.AddDynamic(this, &ThisClass::MovieOpened);
	Media->OnMediaOpenFailed.AddDynamic(this, &ThisClass::MovieFailed);
	Media->OnPlaybackResumed.AddDynamic(this, &ThisClass::MovieStarted);
	Media->OnEndReached.AddDynamic(this, &ThisClass::MovieFinished);
	BeatDeadline = FPlatformTime::Seconds() + 12.;
}

void UEGPresentationWorldSubsystem::DetachMovie()
{
	if (Media)
	{
		Media->OnMediaOpened.RemoveAll(this);
		Media->OnMediaOpenFailed.RemoveAll(this);
		Media->OnPlaybackResumed.RemoveAll(this);
		Media->OnEndReached.RemoveAll(this);
	}
	if (Picture)
	{
		Picture->SetMediaPlayer(nullptr);
		Picture = nullptr;
	}
	BeatDeadline = 0.;
	MovieResult = EMovieResult::Pending;
}

void UEGPresentationWorldSubsystem::ResetMovie()
{
	DetachMovie();
	if (Media)
	{
		Media->Close();
		Media = nullptr;
	}
}

bool UEGPresentationWorldSubsystem::BeginMovie(UObject* Source)
{
	auto* Movie = Cast<UMediaSource>(Source);
	if (!Movie || !FApp::CanEverRender() || bClosed || GetWorld()->bIsTearingDown)
	{
		return false;
	}
	// Only a clip that reached its end can still have a player without a
	// texture. Fall back to a new player on source changes or seek failure.
	if (Media && !Picture && Media->IsReady() && !Media->IsPlaying() && Media->SupportsSeeking() &&
		Media->GetPlaylist() && Media->GetPlaylist()->Get(Media->GetPlaylistIndex()) == Movie)
	{
		AttachMovie();
		if (Media->Rewind() && Media->Play())
		{
			return true;
		}
	}
	ResetMovie();
	Media = NewObject<UMediaPlayer>(this);
	Media->PlayOnOpen = true;
	AttachMovie();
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
	UE_LOG(LogTemp, Log, TEXT("EG transformation opened duration=%.3fs"), Media->GetDuration().GetTotalSeconds());
}

void UEGPresentationWorldSubsystem::MovieStarted()
{
	if (!Media || !Picture || bClosed || MovieResult != EMovieResult::Pending)
	{
		return;
	}
	// A seek or an editor pause may emit more than one resume per clip.
	Media->OnPlaybackResumed.RemoveAll(this);
	++StartedCount;
	const double Duration = Media->GetDuration().GetTotalSeconds();
	BeatDeadline = FPlatformTime::Seconds() + (Duration > 0. && Duration < 300. ? Duration + 3. : 30.);
	UE_LOG(LogTemp, Log, TEXT("EG transformation playing starts=%d opens=%d"), StartedCount, OpenedCount);
}

void UEGPresentationWorldSubsystem::MovieFailed(FString Address)
{
	UE_LOG(LogTemp, Warning, TEXT("EG transformation media open failed"));
	MovieResult = EMovieResult::Failed;
}

void UEGPresentationWorldSubsystem::MovieFinished()
{
	// Leave the interlude from Tick, never inside the decoder callback.
	if (MovieResult == EMovieResult::Pending)
	{
		++CompletedCount;
		MovieResult = EMovieResult::Completed;
		UE_LOG(LogTemp, Log, TEXT("EG transformation completed"));
	}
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
	// WMF Close waits for its session. Retire the texture before resuming,
	// then reuse the stopped player until the run resets. An interrupted
	// decoder must close now, before it can signal a later pause.
	if (MovieResult == EMovieResult::Completed && !bClosed && GetWorld() && !GetWorld()->bIsTearingDown)
	{
		DetachMovie();
	}
	else
	{
		ResetMovie();
	}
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
