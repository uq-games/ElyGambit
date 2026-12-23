#include "Presentation/EGPresentationWorldSubsystem.h"

#include "AbilitySystemGlobals.h"
#include "Board/EGBoardNavigationSubsystem.h"
#include "Board/EGChessBoard.h"
#include "Board/EGChessUnit.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Combat/EGBattleSubsystem.h"
#include "EGAssetReferences.h"
#include "EGGameConfigDataAsset.h"
#include "EGHeroDataAsset.h"
#include "Engine/Texture2D.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "EngineUtils.h"
#include "Run/EGEconomySubsystem.h"
#include "GameplayCueManager.h"
#include "Kismet/GameplayStatics.h"
#include "LevelSequence.h"
#include "Presentation/EGScenePreload.h"
#include "Presentation/EGFrameRecorder.h"
#include "Animation/AnimSequence.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/PackageName.h"
#include "Presentation/EGAudioSubsystem.h"
#include "Presentation/EGAvatarComponent.h"
#include "Presentation/EGBoardFraming.h"
#include "Presentation/EGCombatCue.h"
#include "Presentation/EGOpeningDirector.h"
#include "Presentation/EGSettlementDirector.h"
#include "Presentation/EGTransitionSubsystem.h"
#include "Run/EGRunDirectorSubsystem.h"
#include "Run/EGRunResourceSubsystem.h"
#include "TimerManager.h"
#include "Misc/CoreDelegates.h"

void UEGPresentationWorldSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Director = Collection.InitializeDependency<UEGRunDirectorSubsystem>();
	Battle = Collection.InitializeDependency<UEGBattleSubsystem>();
}

void UEGPresentationWorldSubsystem::OnWorldBeginPlay(UWorld& World)
{
	Super::OnWorldBeginPlay(World);
	if (!World.IsGameWorld() || !World.GetGameInstance() || World.GetNetMode() != NM_Standalone)
	{
		return;
	}
	const auto Name = UGameplayStatics::GetCurrentLevelName(&World, true);
	if (Name != FPackageName::GetShortName(EGGameData::BoardMapName()))
	{
		return;
	}
	Recorder = FEGFrameRecorder::Open();
	// Issue speculative work once, after input and gameplay have settled for this frame.
	// It must observe the same drag and run phase as the on-screen player.
	EndFrameHandle = FCoreDelegates::OnEndFrame.AddUObject(this, &ThisClass::EndFrame);
	auto* Instance = World.GetGameInstance();
	Audio = Instance->GetSubsystem<UEGAudioSubsystem>();
	if (auto* Travel = Instance->GetSubsystem<UEGTransitionSubsystem>())
	{
		Travel->Arrived(&World);
	}
	Publish(EEGSceneState::Loading);
	Grid = World.GetSubsystem<UEGBoardNavigationSubsystem>()->Board();
	World.GetSubsystem<UEGEconomySubsystem>()->OnChanged.AddUObject(this, &ThisClass::ShopEvent);
	Director->OnPhaseChanged.AddUObject(this, &ThisClass::PhaseChanged);
	Director->OnOpeningRequested.AddUObject(this, &ThisClass::RequestScene);
	Director->OnFailure.AddWeakLambda(this, [this]() { Publish(EEGSceneState::Failed); });
	Battle->OnBeginInterlude.BindUObject(this, &ThisClass::BeginInterlude);
	Battle->OnEndInterlude.AddUObject(this, &ThisClass::EndInterlude);
	Battle->OnCombatResolved.AddUObject(this, &ThisClass::HandleHit);
	SpawnHandle =
		World.AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateUObject(this, &ThisClass::HandleSpawn));
	const auto* Data = EGGameData::Config();
	if (!Grid.IsValid() || !Data || !Data->Title.IsValid() ||
		!World.GetSubsystem<UEGRunResourceSubsystem>()->Pin(
			{Data->PlayerMaster.ToSoftObjectPath(), Data->EnemyMaster.ToSoftObjectPath()},
			FSimpleDelegate::CreateUObject(this, &ThisClass::LoadTitleActors), true))
	{
		UE_LOG(LogTemp, Error, TEXT("Missing title board, configuration or primary assets"));
		Publish(EEGSceneState::Failed);
	}
}

void UEGPresentationWorldSubsystem::LoadTitleActors()
{
	if (bClosed || Current != EEGSceneState::Loading)
	{
		return;
	}
	const auto& Data = *EGGameData::Config();
	TSet<FSoftObjectPath> Paths{Data.Title.Landing.ToSoftObjectPath(), Data.Title.PlayerIdle.ToSoftObjectPath(),
								Data.Title.RivalIdle.ToSoftObjectPath()};
	EGAssetReferences::CollectStruct(Data.Title, Paths);
	Paths.Add(Data.OpeningSequence.ToSoftObjectPath());
	for (auto* Master : {Data.PlayerMaster.Get(), Data.EnemyMaster.Get()})
	{
		if (!Master)
		{
			Publish(EEGSceneState::Failed);
			return;
		}
		const auto& Profile = Master->PresentationProfile;
		Paths.Add(Profile.Mesh.ToSoftObjectPath());
		Paths.Add(Profile.AnimationClass.ToSoftObjectPath());
		Paths.Add(Profile.IdleAnimation.ToSoftObjectPath());
		Paths.Add(Profile.SettlementIdleAnimation.ToSoftObjectPath());
		for (const auto& Motion : Profile.Motions)
		{
			if (Motion.Pose == EEGAvatarPose::Settlement || Motion.Pose == EEGAvatarPose::Idle)
			{
				EGAssetReferences::CollectStruct(Motion, Paths);
			}
		}
	}
	Paths.Add(Data.Title.Approach.ToSoftObjectPath());
	Paths.Add(Data.Title.ApproachStop.ToSoftObjectPath());
	Paths.Remove(FSoftObjectPath());
	for (FName Key : {FName(TEXT("Preparation")), FName(TEXT("Hover")), FName(TEXT("Cancel"))})
	{
		if (const auto* Bank = Data.Audio.Find(Key))
		{
			EGAssetReferences::CollectStruct(*Bank, Paths);
		}
	}
	if (!GetWorld()->GetSubsystem<UEGRunResourceSubsystem>()->Pin(
			Paths.Array(), FSimpleDelegate::CreateUObject(this, &ThisClass::BeginMenu), true))
	{
		Publish(EEGSceneState::Failed);
	}
}

void UEGPresentationWorldSubsystem::BeginMenu()
{
	if (bClosed || Current != EEGSceneState::Loading || !Grid.IsValid())
	{
		return;
	}
	// Finish the title's own loads first. Registry discovery must not compete with
	// the two master rigs or with a player's first menu interaction.
	auto* Cues = UAbilitySystemGlobals::Get().GetGameplayCueManager();
	UE_LOG(LogTemp, Display, TEXT("EG title cue manager %s"), *GetNameSafe(Cues ? Cues->GetClass() : nullptr));
	Opening = NewObject<UEGOpeningDirector>(this);
	if (!Opening->ShowTitle(*Grid.Get()))
	{
		UE_LOG(LogTemp, Error, TEXT("Could not bind the original landing, two idle poses and title camera"));
		Publish(EEGSceneState::Failed);
		return;
	}
	if (Audio)
	{
		Audio->SetMusic(TEXT("Preparation"));
	}
	Publish(EEGSceneState::Menu);
	Preload = NewObject<UEGScenePreload>(this);
	Preload->PrimeMenu(*Director, *GetWorld()->GetSubsystem<UEGRunResourceSubsystem>());
}

bool UEGPresentationWorldSubsystem::ReturnToTitle()
{
	auto* Instance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	auto* Travel = Instance ? Instance->GetSubsystem<UEGTransitionSubsystem>() : nullptr;
	return !bClosed && Travel && Current != EEGSceneState::Menu && Travel->MainMenu();
}

bool UEGPresentationWorldSubsystem::StartGame()
{
	if (Current != EEGSceneState::Menu || bClosed || !Director || !Opening ||
		Opening->State() != EEGOpeningState::Title)
	{
		return false;
	}
	return Director->StartCampaign();
}

void UEGPresentationWorldSubsystem::RequestScene(FGuid Run)
{
	if (bClosed || !Grid.IsValid() || OpeningRun != Run || Director->RunId() != Run)
	{
		return;
	}
	auto* Stream = GetWorld()->GetSubsystem<UEGRunResourceSubsystem>();
	Stream->ReportPreparation(0.f);
	Preload = NewObject<UEGScenePreload>(this);
	Preload->Start(*Director, *Stream);
	Director->CombatReadiness.BindUObject(Preload.Get(), &UEGScenePreload::ReadyForCombat);
}

int32 UEGPresentationWorldSubsystem::WarmSystemCount() const
{
	return Preload ? Preload->SystemCount() : 0;
}

int32 UEGPresentationWorldSubsystem::WarmSignetCount() const
{
	return Preload ? Preload->SignetCount() : 0;
}

bool UEGPresentationWorldSubsystem::HasPendingEffects() const
{
	return !Preload || Preload->Pending();
}

void UEGPresentationWorldSubsystem::HandleSpawn(AActor* Actor)
{
	if (bRunAssetsReady && !bClosed)
	{
		if (auto* Unit = Cast<AEGChessUnit>(Actor))
		{
			UEGAvatarComponent::Observe(*Unit);
		}
	}
}

void UEGPresentationWorldSubsystem::FinishStreaming()
{
	const auto Run = OpeningRun;
	GetWorld()->GetSubsystem<UEGRunResourceSubsystem>()->ReportPreparation(1.f);
	bRunAssetsReady = true;
	for (TActorIterator<AEGChessUnit> It(GetWorld()); It; ++It)
	{
		UEGAvatarComponent::Observe(**It)->Refresh();
	}
	if (!Opening)
	{
		StartOrbit(Run);
	}
}

void UEGPresentationWorldSubsystem::StartOrbit(FGuid Run)
{
	UWorld* World = GetWorld();
	const auto* Data = EGGameData::Config();
	auto* PC = World->GetFirstPlayerController();
	Tactical = World->SpawnActor<ACameraActor>();
	Masters = World->SpawnActor<AEGSettlementDirector>();
	if (!Data || !PC || !Tactical || !Masters || !Masters->SetStage(*Grid.Get()))
	{
		UE_LOG(LogTemp, Error, TEXT("Missing board camera, player or master rig"));
		Publish(EEGSceneState::Failed);
		return;
	}
	FRotator Rotation(-48., 90., 0.);
	float Angle = 60.f;
	for (TActorIterator<ACameraActor> It(World); It; ++It)
	{
		if (It->ActorHasTag(TEXT("EG.BoardCamera")))
		{
			Rotation = It->GetActorRotation();
			Angle = It->GetCameraComponent()->FieldOfView;
			break;
		}
	}
	Tactical->SetActorRotation(Rotation);
	Tactical->GetCameraComponent()->SetFieldOfView(Angle);
	Tactical->GetCameraComponent()->SetConstraintAspectRatio(false);
	FitCamera();
	if (!Opening)
	{
		// Restarting creates a new run in-place without bringing back the title menu.
		PC->SetViewTarget(Tactical);
		Masters->Reveal();
		bOrbitArrived = true;
		return;
	}
	if (Audio)
	{
		Audio->SetMusic(TEXT("Preparation"));
	}
	Publish(EEGSceneState::Opening);
	if (!Opening->Begin(*Grid.Get(), *Tactical, *Masters, Cast<ULevelSequence>(Data->OpeningSequence.Get()), Run))
	{
		UE_LOG(LogTemp, Error, TEXT("Opening sequence is missing, invalid or has no valid reveal range"));
		Opening->Cancel();
		Publish(EEGSceneState::Failed);
	}
}

void UEGPresentationWorldSubsystem::FitCamera()
{
	auto* PC = GetWorld()->GetFirstPlayerController();
	auto* Board = Grid.Get();
	if (!PC || !Board || !Tactical)
	{
		return;
	}
	FIntPoint Size;
	PC->GetViewportSize(Size.X, Size.Y);
	if (Size.X < 1 || Size.Y < 1)
	{
		Size = {1920, 1080};
	}
	const bool bFinalBattle = Director && Director->Stage() == UEGRunDataAsset::StageCount &&
		(Director->Phase() == EEGRunPhase::Combat || Director->Phase() == EEGRunPhase::Settlement);
	const double Clock = GetWorld()->GetTimeSeconds();
	if (Size == OutputSize && bFinalBattle == bFinalFraming)
	{
		if (FrameBlendBirth >= 0.)
		{
			const double Alpha = FMath::SmoothStep(0., .32, Clock - FrameBlendBirth);
			Tactical->SetActorLocation(FMath::Lerp(FrameFrom, FrameTo, Alpha));
			if (Alpha >= 1.) FrameBlendBirth = -1.;
		}
		return;
	}
	const auto Extent = Board->Extent();
	TArray<FVector> Edges, Cells;
	for (double X : {-Extent.X, Extent.X})
	{
		for (double Y : {-Extent.Y, Extent.Y})
		{
			Edges.Add(Board->GetActorTransform().TransformPosition(FVector(X, Y, 0)));
		}
	}
	for (int32 X : {0, Board->Columns - 1})
	{
		for (int32 Y : {0, Board->Rows - 1})
		{
			const auto Foot = Board->CellToWorld({X, Y});
			Cells.Add(Foot);
			Cells.Add(Foot + FVector::UpVector * Board->FramingUnitHeight);
		}
	}
	for (bool bPlayer : {true, false})
	{
		Cells.Add(Board->Station(bPlayer));
		Cells.Add(Board->Station(bPlayer) + FVector::UpVector * Board->FramingUnitHeight);
	}
	FVector Location;
	if (FEGBoardFraming::SolvePlayableGrid(Edges, Cells, Board->GetActorLocation(), Tactical->GetActorRotation(),
										   Tactical->GetCameraComponent()->FieldOfView, FVector2D(Size), Location, bFinalBattle))
	{
		// Only ease into combat. Deployment, retry and resize must map the
		// pointer to the new cells on their first interactive frame.
		FrameBlendBirth = -1.;
		if (Size == OutputSize && bFinalBattle && !bFinalFraming)
		{
			FrameFrom = Tactical->GetActorLocation();
			FrameTo = Location;
			FrameBlendBirth = Clock;
		}
		else
		{
			Tactical->SetActorLocation(Location);
		}
		bFinalFraming = bFinalBattle;
		OutputSize = Size;
	}
}

void UEGPresentationWorldSubsystem::Publish(EEGSceneState Next)
{
	if (Preload)
	{
		Preload->SetLoadingScreen(Next == EEGSceneState::Loading && bOrbitArrived);
	}
	if (Next != EEGSceneState::Board || !Director || Director->Phase() != EEGRunPhase::Preparation)
	{
		SetPreviewController(nullptr);
	}
	Current = Next;
	OnSceneChanged.Broadcast();
}

bool UEGPresentationWorldSubsystem::IsAtTitle() const
{
	auto* Instance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	const auto* Travel = Instance ? Instance->GetSubsystem<UEGTransitionSubsystem>() : nullptr;
	return !bClosed && Current == EEGSceneState::Menu && Director && Director->Phase() == EEGRunPhase::Inactive &&
		   Travel && !Travel->IsBusy();
}

bool UEGPresentationWorldSubsystem::IsBlocking() const
{
	return Current != EEGSceneState::Dormant && Current != EEGSceneState::Menu && Current != EEGSceneState::Board;
}

int32 UEGPresentationWorldSubsystem::ImpactCount() const
{
	return IsValid(Masters) ? Masters->Impacts() : 0;
}

float UEGPresentationWorldSubsystem::SettlementImpactAge() const
{
	return Current == EEGSceneState::Showdown && IsValid(Masters) ? Masters->ImpactAge() : -1.f;
}

bool UEGPresentationWorldSubsystem::CanSkipSettlement() const
{
	return Current == EEGSceneState::Showdown && IsValid(Masters) && Masters->CanSkip();
}

bool UEGPresentationWorldSubsystem::Skip()
{
	if (bClosed || GetWorld()->bIsTearingDown)
	{
		return false;
	}
	switch (Current)
	{
		case EEGSceneState::Opening:
			return Opening && Opening->Skip();
		case EEGSceneState::Showdown:
			return IsValid(Masters) && Masters->Skip();
		case EEGSceneState::Transformation:
			FinishMovie();
			return true;
		default:
			return false;
	}
}

void UEGPresentationWorldSubsystem::EndFrame()
{
	auto* World = GetWorld();
	if (bClosed || !World || World->bIsTearingDown || !Director) return;
	if (!PendingImpression.IsNone() && GFrameCounter > ImpressionFrame && !World->IsPaused() &&
		Current == EEGSceneState::Board && Director->Phase() == EEGRunPhase::Preparation)
	{
		const FName Reward = PendingImpression;
		PendingImpression = NAME_None;
		RewardCue(Reward, 1.f, true);
	}
	if (Preload && Current != EEGSceneState::Failed && !World->IsPaused())
	{
		// On a restart there is no orbit to finish: the cover is already up.
		Preload->Tick(Current == EEGSceneState::Loading);
	}
	if (Recorder) Recorder->Sample(*this, *Director, Preload);
}

void UEGPresentationWorldSubsystem::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bClosed && Preload && Current != EEGSceneState::Failed && !GetWorld()->bIsTearingDown)
	{
		if (Preload->Failed())
		{
			Director->StopRun();
			Publish(EEGSceneState::Failed);
			return;
		}
		if (!bRunAssetsReady && Preload->BoardReady() && !Preload->Pending() && Director->RunId() == OpeningRun &&
			Director->Phase() == EEGRunPhase::Opening && Grid.IsValid())
		{
			FinishStreaming();
		}
	}
	if (!bClosed && Current == EEGSceneState::Board && Director && Director->Phase() == EEGRunPhase::Preparation)
	{
		TickPreview(DeltaSeconds);
	}
	if (bClosed || Current == EEGSceneState::Dormant)
	{
		return;
	}
	// A direct StopRun can leave the world alive without publishing another phase.
	if (Media && !Picture && (!Director || Director->Phase() == EEGRunPhase::Inactive))
	{
		ResetMovie();
	}
	if (Current == EEGSceneState::Transformation)
	{
		if (MovieResult != EMovieResult::Pending || FPlatformTime::Seconds() > BeatDeadline)
		{
			FinishMovie();
		}
		return;
	}
	if (GetWorld()->IsPaused())
	{
		return;
	}
	if (bRunAssetsReady)
	{
		FitCamera();
	}
	if (Current == EEGSceneState::Opening && Opening)
	{
		Opening->Advance();
		bOrbitArrived = Opening->State() == EEGOpeningState::Complete;
		if (bOrbitArrived && !bRunAssetsReady)
		{
			Publish(EEGSceneState::Loading);
		}
	}
	if (bOrbitArrived && bRunAssetsReady && OpeningRun.IsValid() && Director && OpeningRun == Director->RunId() &&
		Director->Phase() == EEGRunPhase::Opening && !GetWorld()->bIsTearingDown && Current != EEGSceneState::Failed)
	{
		const FGuid Ticket = OpeningRun;
		OpeningRun.Invalidate();
		if (!Director->FinishOpening(Ticket))
		{
			Publish(EEGSceneState::Failed);
		}
	}
}

TStatId UEGPresentationWorldSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UEGPresentationWorldSubsystem, STATGROUP_Tickables);
}

void UEGPresentationWorldSubsystem::ResetStage()
{
	SetPreviewController(nullptr);
	PendingImpression = NAME_None;
	OpeningRun.Invalidate();
	bOrbitArrived = false;
	bRunAssetsReady = false;
	if (Preload)
	{
		Preload->SetLoadingScreen(false);
	}
	if (Preload && Director && Director->CombatReadiness.IsBoundToObject(Preload))
	{
		Director->CombatReadiness.Unbind();
	}
	Preload = nullptr;
	OutputSize = FIntPoint::ZeroValue;
	bFinalFraming = false;
	FrameBlendBirth = -1.;
	if (PauseOwner.IsValid() && Battle)
	{
		Battle->ReleaseInterlude(PauseOwner);
	}
	ResetMovie();
	if (Opening)
	{
		Opening->Cancel();
	}
	Opening = nullptr;
	if (auto* FX = GetWorld()->GetSubsystem<UEGCueWorldSubsystem>())
	{
		FX->ClearRound();
	}
	if (!GetWorld()->bIsTearingDown)
	{
		if (IsValid(Masters))
		{
			Masters->Destroy();
		}
		if (IsValid(Tactical))
		{
			Tactical->Destroy();
		}
	}
	Masters = nullptr;
	Tactical = nullptr;
	OpenedCount = StartedCount = CompletedCount = 0;
}

void UEGPresentationWorldSubsystem::Disconnect()
{
	if (SpawnHandle.IsValid())
	{
		GetWorld()->RemoveOnActorSpawnedHandler(SpawnHandle);
	}
	SpawnHandle.Reset();
	if (auto* Trade = GetWorld()->GetSubsystem<UEGEconomySubsystem>())
	{
		Trade->OnChanged.RemoveAll(this);
	}
	if (Director)
	{
		Director->OnPhaseChanged.RemoveAll(this);
		Director->OnOpeningRequested.RemoveAll(this);
		Director->OnFailure.RemoveAll(this);
	}
	if (Battle)
	{
		Battle->OnCombatResolved.RemoveAll(this);
		if (Battle->OnBeginInterlude.IsBoundToObject(this))
		{
			Battle->OnBeginInterlude.Unbind();
		}
		Battle->OnEndInterlude.RemoveAll(this);
	}
}

void UEGPresentationWorldSubsystem::Shutdown()
{
	if (bClosed)
	{
		return;
	}
	bClosed = true;
	if (EndFrameHandle.IsValid())
	{
		FCoreDelegates::OnEndFrame.Remove(EndFrameHandle);
		EndFrameHandle.Reset();
	}
	Recorder.Reset();
	SetPreviewController(nullptr);
	if (Current != EEGSceneState::Dormant)
	{
		ResetStage();
	}
	Disconnect();
	if (Audio)
	{
		Audio->StopWorld(GetWorld());
	}
	Audio = nullptr;
	Grid.Reset();
	OnSceneChanged.Clear();
}

void UEGPresentationWorldSubsystem::OnWorldEndPlay(UWorld& World)
{
	Shutdown();
	Super::OnWorldEndPlay(World);
}
void UEGPresentationWorldSubsystem::Deinitialize()
{
	Shutdown();
	Director = nullptr;
	Battle = nullptr;
	Super::Deinitialize();
}
