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
#include "EGCardDataAsset.h"
#include "EGStigmataDataAsset.h"
#include "Engine/Texture2D.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameplayCueManager.h"
#include "GameplayCueSet.h"
#include "Kismet/GameplayStatics.h"
#include "LevelSequence.h"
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

namespace
{
	void AddAudio(TSet<FSoftObjectPath>& Out, const UEGGameConfigDataAsset& Config)
	{
		for (auto& Pair : Config.Audio)
		{
			EGAssetReferences::CollectStruct(Pair.Value, Out);
		}
	}

	TArray<FSoftObjectPath> SceneAssets(const UEGGameConfigDataAsset& Config)
	{
		TSet<FSoftObjectPath> Paths;
		AddAudio(Paths, Config);
		EGAssetReferences::CollectStruct(Config.Title, Paths);
		Paths.Add(Config.OpeningSequence.ToSoftObjectPath());
		Paths.Add(Config.SettlementSequence.ToSoftObjectPath());
		Paths.Add(Config.TransformationMovie.ToSoftObjectPath());
		for (const auto& Beat : Config.Finale)
		{
			EGAssetReferences::CollectStruct(Beat, Paths);
		}
		for (FName Name : {FName(TEXT("SW_impact_star")), FName(TEXT("SW_Whoosh")), FName(TEXT("A_Corruption_Hit")),
						   FName(TEXT("A_Elysia_Hit")), FName(TEXT("A_Corruption_SummonWall_BoardCandidate"))})
		{
			Paths.Add(Config.Resolve(Name));
		}
		auto& Assets = UAssetManager::Get();
		TArray<FPrimaryAssetId> Heroes;
		Assets.GetPrimaryAssetIdList(TEXT("Hero"), Heroes);
		// Gameplay has already pinned this world's primary catalog. No synchronous per-unit loads here.
		for (const auto& Id : Heroes)
		{
			if (const auto* Hero = Cast<UEGHeroDataAsset>(Assets.GetPrimaryAssetPath(Id).ResolveObject()))
			{
				EGAssetReferences::CollectStruct(Hero->PresentationProfile, Paths);
				EGAssetReferences::CollectStruct(Hero->Info, Paths);
			}
		}
		for (FName Type : {FName(TEXT("Card")), FName(TEXT("Stigmata"))})
		{
			TArray<FPrimaryAssetId> Entries;
			Assets.GetPrimaryAssetIdList(Type, Entries);
			for (const auto& Id : Entries)
			{
				const auto* Item = Assets.GetPrimaryAssetPath(Id).ResolveObject();
				if (const auto* Card = Cast<UEGCardDataAsset>(Item))
				{
					Paths.Add(Card->CardArtwork.ToSoftObjectPath());
				}
				if (const auto* Reward = Cast<UEGStigmataDataAsset>(Item))
				{
					Paths.Add(Reward->Icon.ToSoftObjectPath());
					Paths.Add(Reward->Artwork.ToSoftObjectPath());
				}
			}
		}
		Paths.Remove(FSoftObjectPath());
		if (auto* Manager = UAbilitySystemGlobals::Get().GetGameplayCueManager())
		{
			if (auto* Set = Manager->GetRuntimeCueSet())
			{
				for (const auto& Cue : Set->GameplayCueData)
				{
					Paths.Add(Cue.GameplayCueNotifyObj);
				}
			}
		}
		Paths.Remove(FSoftObjectPath());
		return Paths.Array();
	}
} // namespace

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
	auto* Instance = World.GetGameInstance();
	Audio = Instance->GetSubsystem<UEGAudioSubsystem>();
	if (auto* Travel = Instance->GetSubsystem<UEGTransitionSubsystem>())
	{
		Travel->Arrived(&World);
	}
	Publish(EEGSceneState::Loading);
	Grid = World.GetSubsystem<UEGBoardNavigationSubsystem>()->Board();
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
			FSimpleDelegate::CreateUObject(this, &ThisClass::LoadTitleActors)))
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
	}
	for (FName Key : {FName(TEXT("Preparation")), FName(TEXT("Hover")), FName(TEXT("Cancel"))})
	{
		if (const auto* Bank = Data.Audio.Find(Key))
		{
			EGAssetReferences::CollectStruct(*Bank, Paths);
		}
	}
	if (!GetWorld()->GetSubsystem<UEGRunResourceSubsystem>()->Pin(
			Paths.Array(), FSimpleDelegate::CreateUObject(this, &ThisClass::BeginMenu)))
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
	const auto* Data = EGGameData::Config();
	if (!Data || !Grid.IsValid() ||
		!GetWorld()->GetSubsystem<UEGRunResourceSubsystem>()->Pin(
			SceneAssets(*Data), FSimpleDelegate::CreateUObject(this, &ThisClass::AssetsReady, Run)))
	{
		UE_LOG(LogTemp, Error, TEXT("Board presentation could not start its resource request"));
		Publish(EEGSceneState::Failed);
	}
}

void UEGPresentationWorldSubsystem::HandleSpawn(AActor* Actor)
{
	if (bReady && !bClosed)
	{
		if (auto* Unit = Cast<AEGChessUnit>(Actor))
		{
			UEGAvatarComponent::Observe(*Unit);
		}
	}
}

void UEGPresentationWorldSubsystem::AssetsReady(FGuid Run)
{
	if (bClosed || !Grid.IsValid() || !Director || Director->RunId() != Run ||
		Director->Phase() != EEGRunPhase::Opening)
	{
		return;
	}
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
	bReady = true;
	for (TActorIterator<AEGChessUnit> It(World); It; ++It)
	{
		UEGAvatarComponent::Observe(**It)->Refresh();
	}
	if (!Opening)
	{
		// Restarting creates a new run in-place without bringing back the title menu.
		PC->SetViewTarget(Tactical);
		Masters->Reveal();
		if (!Director->FinishOpening(Run))
		{
			Publish(EEGSceneState::Failed);
		}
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
	if (Size == OutputSize)
	{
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
										   Tactical->GetCameraComponent()->FieldOfView, FVector2D(Size), Location))
	{
		Tactical->SetActorLocation(Location);
		OutputSize = Size;
	}
}

void UEGPresentationWorldSubsystem::HandleHit(AEGChessUnit& Source, AEGChessUnit& Target,
											  const FEGCombatResolution& Result)
{
	if (Result.HealthLoss > 0.f && !Result.bLethal)
	{
		if (auto* View = Target.FindComponentByClass<UEGAvatarComponent>())
		{
			View->React();
		}
	}
}

void UEGPresentationWorldSubsystem::PhaseChanged(EEGRunPhase Previous, EEGRunPhase Next)
{
	if (bClosed)
	{
		return;
	}
	if (Next == EEGRunPhase::Loading)
	{
		if (Current != EEGSceneState::Menu)
		{
			ResetStage();
		}
		Publish(EEGSceneState::Loading);
		return;
	}
	if (Previous == EEGRunPhase::Settlement && IsValid(Masters) && Masters->State() != EEGSettlementState::Complete)
	{
		Masters->Stop();
	}
	switch (Next)
	{
		case EEGRunPhase::Preparation:
		case EEGRunPhase::Reward:
			if (Audio)
			{
				Audio->SetMusic(TEXT("Preparation"));
			}
			Publish(EEGSceneState::Board);
			break;
		case EEGRunPhase::Combat:
			if (Audio)
			{
				if (Director->Stage() == UEGRunDataAsset::StageCount)
				{
					Audio->SetMusic(TEXT("Boss"));
				}
				else
				{
					Audio->SetMusic(TEXT("CombatIntro"), TEXT("Battle"));
				}
			}
			Publish(EEGSceneState::Board);
			break;
		case EEGRunPhase::Settlement:
			if (Audio)
			{
				Audio->StopCombat();
				Audio->SetMusic(NAME_None);
			}
			Publish(EEGSceneState::Showdown);
			if (!IsValid(Masters) || !Masters->Play(Director->Settlement()))
			{
				UE_LOG(LogTemp, Error, TEXT("Invalid settlement sequence for stage %d"), Director->Stage());
			}
			break;
		case EEGRunPhase::Finished:
			if (Director->Won())
			{
				BeginFinale();
			}
			else
			{
				if (Audio)
				{
					Audio->SetMusic(TEXT("Defeat"));
				}
				Publish(EEGSceneState::Board);
			}
			break;
		default:
			break;
	}
}

void UEGPresentationWorldSubsystem::Publish(EEGSceneState Next)
{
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
		case EEGSceneState::Finale:
			EndFinale();
			return true;
		case EEGSceneState::Transformation:
			FinishMovie();
			return true;
		default:
			return false;
	}
}

void UEGPresentationWorldSubsystem::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bClosed || Current == EEGSceneState::Dormant)
	{
		return;
	}
	if (Current == EEGSceneState::Transformation || Current == EEGSceneState::Finale)
	{
		if (bMovieEnded || FPlatformTime::Seconds() > BeatDeadline)
		{
			FinishMovie();
		}
		return;
	}
	if (GetWorld()->IsPaused())
	{
		return;
	}
	if (bReady)
	{
		FitCamera();
	}
	if (Current == EEGSceneState::Opening && Opening)
	{
		Opening->Advance();
	}
}

TStatId UEGPresentationWorldSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UEGPresentationWorldSubsystem, STATGROUP_Tickables);
}

void UEGPresentationWorldSubsystem::ResetStage()
{
	bReady = false;
	OutputSize = FIntPoint::ZeroValue;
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
		if (IsValid(Closeup))
		{
			Closeup->Destroy();
		}
	}
	Masters = nullptr;
	Tactical = nullptr;
	Closeup = nullptr;
	ClosingIndex = INDEX_NONE;
	OpenedCount = CompletedCount = 0;
}

void UEGPresentationWorldSubsystem::Disconnect()
{
	if (SpawnHandle.IsValid())
	{
		GetWorld()->RemoveOnActorSpawnedHandler(SpawnHandle);
	}
	SpawnHandle.Reset();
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
