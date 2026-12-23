#include "Presentation/EGPresentationWorldSubsystem.h"

#include "AbilitySystemGlobals.h"
#include "Board/EGBoardNavigationSubsystem.h"
#include "Board/EGChessBoard.h"
#include "Board/EGChessUnit.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Combat/EGBattleSubsystem.h"
#include "EGAssetReferences.h"
#include "EGAbilitySet.h"
#include "Run/EGStigmataSubsystem.h"
#include "EGGameConfigDataAsset.h"
#include "EGHeroDataAsset.h"
#include "EGCardDataAsset.h"
#include "EGStigmataDataAsset.h"
#include "Engine/Texture2D.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/StaticMesh.h"
#include "Game/EGChessPlayerController.h"
#include "Presentation/EGAvatarRig.h"
#include "Presentation/EGCombatAnimInstance.h"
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

void UEGPresentationWorldSubsystem::HandleHit(AEGChessUnit& Source, AEGChessUnit& Target,
											  const FEGCombatResolution& Result)
{
	if (Result.Hit() && !Result.bLethal)
	{
		if (auto* View = Target.FindComponentByClass<UEGAvatarComponent>())
		{
			View->React(Result.bHeavy);
		}
	}
}

void UEGPresentationWorldSubsystem::RewardCue(FName Id, float Strength, bool bImpression)
{
	const auto* Reward = Director->Run() ? Director->Run()->Reward(Id) : nullptr;
	const auto* Set = Reward ? Reward->GrantedAbilitySet.Get() : nullptr;
	auto* Cues = UAbilitySystemGlobals::Get().GetGameplayCueManager();
	if (!Set || !Cues || !Grid.IsValid())
	{
		return;
	}
	const auto Tag = Set->Cues.FindRef(TEXT("Trigger"));
	if (!Tag.IsValid())
	{
		return;
	}
	auto Play = [&](AActor* Actor, FVector Point)
	{
		FGameplayCueParameters Params;
		Params.Instigator = Actor;
		Params.EffectCauser = Actor;
		Params.Location = Point;
		Params.RawMagnitude = Strength;
		if (bImpression) Params.SourceObject = Reward;
		Cues->HandleGameplayCue(Actor, Tag, EGameplayCueEvent::Executed, Params);
	};
	if (bImpression)
	{
		// One shared mark in open space between the armies, even with an empty party.
		const auto* Nav = GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>();
		const auto* Formation = Director->Run()->Formation(Director->Stage());
		auto Occupied = [Nav, Formation](FIntPoint C)
		{
			return (Nav && Nav->Occupant(C).IsValid()) || (Formation &&
				(Formation->Extra.Cell == C || Formation->Enemies.ContainsByPredicate(
					[C](const FEGEncounterPosition& Enemy) { return C == Enemy.Cell; })));
		};
		const auto Cell = FEGBoardFraming::ImprintCell(Grid->Columns, Grid->Rows, Grid->PlayerRows, Occupied);
		const FIntPoint Far(Cell.X, Cell.Y + 1);
		// Back-row floating characters can project their vitals two cells ahead.
		const FVector Point = Grid->CellToWorld(Cell);
		Play(Grid.Get(), Grid->IsCell(Far) && !Occupied(Far) ? FMath::Lerp(Point, Grid->CellToWorld(Far), .72) : Point);
		if (Audio) Audio->PlayUI(TEXT("StigmaLand"));
		return;
	}
	if (Reward->Grant == EEGRunGrant::Currency || Strength < 0.f)
	{
		if (Audio)
		{
			Audio->PlayUI(TEXT("Sell"));
		}
		Play(Grid.Get(), Grid->CellToWorld({6, 0}));
		return;
	}
	bool bFound = false;
	auto* Trade = GetWorld()->GetSubsystem<UEGEconomySubsystem>();
	for (const auto& Record : Trade->Party().Records)
	{
		if (!Record.IsDeployed() || (Reward->Grant == EEGRunGrant::Promote && Record.BaseCard != Reward->GrantCard.Get()))
		{
			continue;
		}
		if (auto* Unit = Trade->Unit(Record.Id))
		{
			Play(Unit, Unit->GroundPosition());
			bFound = true;
		}
	}
	if (!bFound && Reward->RouteType == EEGRewardType::Route)
	{
		Play(Grid.Get(), Grid->CellToWorld({3, 1}));
	}
}

void UEGPresentationWorldSubsystem::ShopEvent(int64, EEGOrder Order)
{
	if (!bClosed && Director && Order == EEGOrder::Refresh)
	{
		const auto& Savings = GetWorld()->GetSubsystem<UEGStigmataSubsystem>()->Read().RefreshSavings;
		for (const auto& Pair : Savings)
		{
			if (Pair.Value > LastSavings.FindRef(Pair.Key))
			{
				RewardCue(Pair.Key, -1.f);
			}
		}
		LastSavings = Savings;
	}
}

void UEGPresentationWorldSubsystem::PhaseChanged(EEGRunPhase Previous, EEGRunPhase Next)
{
	if (bClosed)
	{
		return;
	}
	PendingImpression = NAME_None;
	if (Next == EEGRunPhase::Loading)
	{
		if (Current != EEGSceneState::Menu)
		{
			ResetStage();
		}
		OpeningRun = Director->RunId();
		Publish(EEGSceneState::Loading);
		if (Opening && Grid.IsValid())
		{
			StartOrbit(OpeningRun);
		}
		return;
	}
	if (Previous == EEGRunPhase::Settlement && IsValid(Masters))
	{
		Masters->Stop();
	}
	const auto& Rewards = GetWorld()->GetSubsystem<UEGStigmataSubsystem>()->Read();
	if (Next == EEGRunPhase::Preparation)
	{
		LastSavings = Rewards.RefreshSavings;
		if (Previous == EEGRunPhase::Reward)
		{
			const FName Id = Rewards.Route.IsNone() && !Rewards.Acquired.IsEmpty() ? Rewards.Acquired.Last() : Rewards.Route;
			if (Director->Run()->Reward(Id))
			{
				// Let CommonUI apply the modal pop before the first visible frame.
				PendingImpression = Id;
				ImpressionFrame = GFrameCounter;
			}
		}
	}
	if (Next == EEGRunPhase::Combat && !Rewards.Route.IsNone())
	{
		const auto* Route = Director->Run()->Reward(Rewards.Route);
		if (Route && Route->Scope == EEGRewardScope::ClaimOnly)
		{
			RewardCue(Rewards.Route, 1.f);
		}
	}
	if (Next == EEGRunPhase::Settlement)
	{
		for (const auto& Pair : Director->Settlement().BonusGold)
		{
			if (const auto* Data = Director->Run()->Reward(Pair.Key); Data && Data->RouteType == EEGRewardType::Bond)
			{
				RewardCue(Pair.Key, -1.f);
			}
		}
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
			// The last receipt is authoritative. Open its result in this event,
			// including on a successful retry, without taking over the camera.
			if (Audio)
			{
				Audio->SetMusic(Director->Won() ? TEXT("Victory") : TEXT("Defeat"));
			}
			Publish(EEGSceneState::Board);
			break;
		default:
			break;
	}
}

void UEGPresentationWorldSubsystem::Publish(EEGSceneState Next)
{
	if (Preload)
	{
		Preload->SetLoadingScreen(Next == EEGSceneState::Loading && bOrbitArrived);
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

AEGChessUnit* UEGPresentationWorldSubsystem::ActiveMerge() const
{
	return MergeFocus.Get();
}

void UEGPresentationWorldSubsystem::HighlightMerge(AEGChessUnit* Target, bool bNear)
{
	MergeSize = bNear ? 1.22f : 1.f;
	if (Target && MergeFocus.Get() == Target)
	{
		return;
	}
	if (MergeLight.IsValid())
	{
		MergeLight->DestroyComponent();
	}
	if (MergeRing.IsValid())
	{
		MergeRing->DestroyComponent();
	}
	MergeFocus = Target;
	if (!Target)
	{
		return;
	}
	auto* Ring = NewObject<UStaticMeshComponent>(Target);
	Ring->SetStaticMesh(EGGameData::Load<UStaticMesh>(TEXT("Plane")));
	Ring->SetCanEverAffectNavigation(false);
	Ring->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Ring->SetCastShadow(false);
	Ring->SetMaterial(0, EGGameData::Load<UMaterialInterface>(TEXT("MI_ChessPlacementRing")));
	Ring->SetWorldLocation(Target->GroundPosition() + FVector(0, 0, 12));
	Ring->SetTranslucentSortPriority(5);
	Ring->RegisterComponent();
	if (auto* Tint = Ring->CreateDynamicMaterialInstance(0))
	{
		Tint->SetVectorParameterValue(TEXT("Tint"), FLinearColor(4.f, 1.8f, .38f));
	}
	MergeRing = Ring;
	auto* Rim = NewObject<UPointLightComponent>(Target);
	Rim->SetWorldLocation(Target->GroundPosition() + FVector(85, -85, 290));
	Rim->SetCastShadows(false);
	Rim->SetAttenuationRadius(390.f);
	Rim->SetLightColor(FLinearColor(1.f, .22f, .64f));
	Rim->SetIntensity(6800.f);
	Rim->RegisterComponent();
	MergeLight = Rim;
}

void UEGPresentationWorldSubsystem::ClearPreview()
{
	HighlightMerge(nullptr, false);
	if (PreviewRig)
	{
		PreviewRig->Release();
		PreviewRig.Reset();
	}
	if (auto* Actor = PreviewActor.Get())
	{
		Actor->Destroy();
	}
	PreviewActor.Reset();
	PreviewHero.Reset();
	PreviewBody.Reset();
}

void UEGPresentationWorldSubsystem::PreviewDrop(const FEGOrder* Intent, FVector2D, FVector CursorWorldPoint)
{
	// Only the controller resolves the pointer. UI targets have no cell, even over a board square.
	if (!Intent || !Grid.IsValid() || bClosed)
	{
		ClearPreview();
		return;
	}
	const auto* Trade = GetWorld()->GetSubsystem<UEGEconomySubsystem>();
	if (const auto* Merge = Trade->MergeTarget(*Intent))
	{
		HighlightMerge(Trade->Unit(Merge->Id), Merge->Cell == Intent->Cell);
		return;
	}
	HighlightMerge(nullptr, false);
	if (!Grid->IsCell(Intent->Cell))
	{
		if (auto* Actor = PreviewActor.Get())
		{
			Actor->SetActorHiddenInGame(true);
		}
		return;
	}
	const FVector Ground = CursorWorldPoint + Grid->GetActorUpVector() * 8.;
	if (auto* Actor = PreviewActor.Get())
	{
		Actor->SetActorHiddenInGame(false);
		Actor->SetActorLocation(Ground);
		return;
	}
	const auto* Economy = GetWorld()->GetSubsystem<UEGEconomySubsystem>();
	const auto* Entry = Economy->Party().Find(Intent->Unit);
	const auto* Offer = Intent->Action == EEGOrder::BuyAndDeploy ? Economy->ShopCard(Intent->Slot) : nullptr;
	const auto* Device =
		Intent->Part == INDEX_NONE ? nullptr : Economy->Unit(UEGEconomySubsystem::DeviceId(Intent->Unit, Intent->Part));
	const auto* Hero = Device  ? Device->Spec().Definition.Get()
					   : Entry ? Entry->Hero()
					   : Offer ? Offer->HeroAsset.Get()
							   : nullptr;
	if (!Hero)
	{
		return;
	}
	// Transient visual only. Never spawn a unit, reserve occupancy or register an ASC.
	FActorSpawnParameters Spawn;
	Spawn.ObjectFlags |= RF_Transient;
	auto* Ghost = GetWorld()->SpawnActor<AActor>(Spawn);
	if (!Ghost)
	{
		return;
	}
	PreviewActor = Ghost;
	auto* Pivot = NewObject<USceneComponent>(Ghost);
	Ghost->SetRootComponent(Pivot);
	Pivot->RegisterComponent();
	Ghost->SetActorLocationAndRotation(Ground, FRotator(0., 90., 0.));
	auto* Body = NewObject<USkeletalMeshComponent>(Ghost);
	Body->SetupAttachment(Pivot);
	const auto& Profile = Hero->PresentationProfile;
	const double Height = (Profile.PresentationGroundOffset + Profile.HoverHeight) * Profile.BoardModelScale;
	Body->SetRelativeTransform(
		FTransform(Profile.PresentationRotation, FVector(0, 0, Height), Profile.MeshScale * Profile.BoardModelScale));
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetCanEverAffectNavigation(false);
	Body->RegisterComponent();
	PreviewHero = Hero;
	PreviewBody = Body;
	PreviewRig = MakeShared<FEGAvatarRig>();
	if (!PreviewRig->Bind(*Body, *Hero))
	{
		ClearPreview();
		return;
	}
	PreviewRig->Evaluate(FEGAvatarRig::Find(Profile, EEGAvatarPose::Idle), 0.f);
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
	if (!bClosed && Current == EEGSceneState::Board)
	{
		auto* PC = Cast<AEGChessPlayerController>(GetWorld()->GetFirstPlayerController());
		if (PC != PreviewController.Get())
		{
			if (PreviewController.IsValid())
			{
				PreviewController->OnDrag.RemoveAll(this);
			}
			ClearPreview();
			PreviewController = PC;
			if (PC)
			{
				PC->OnDrag.AddUObject(this, &ThisClass::PreviewDrop);
			}
		}
		if (MergeRing.IsValid() && MergeLight.IsValid() && Grid.IsValid())
		{
			const double Pulse = .5 + .5 * FMath::Sin(GetWorld()->GetTimeSeconds() * 6.);
			const double Size = Grid->CellWidth * .01 * MergeSize * (.97 + .06 * Pulse);
			MergeRing->SetWorldScale3D(FVector(Size, Size, 1.));
			MergeRing->AddWorldRotation(FRotator(0., DeltaSeconds * 68., 0.));
			MergeLight->SetIntensity((6400.f + 4000.f * Pulse) * MergeSize);
		}
		if (auto* Ghost = PreviewActor.Get(); Ghost && !Ghost->IsHidden() && PreviewRig)
		{
			auto* Body = PreviewBody.Get();
			auto* Anim = Body ? Cast<UEGCombatAnimInstance>(Body->GetAnimInstance()) : nullptr;
			if (Anim && PreviewHero.IsValid())
			{
				PreviewRig->Evaluate(FEGAvatarRig::Find(PreviewHero->PresentationProfile, EEGAvatarPose::Idle),
									 Anim->PassiveTime);
			}
		}
	}
	if (bClosed || Current == EEGSceneState::Dormant)
	{
		return;
	}
	if (Current == EEGSceneState::Transformation)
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
	OpenedCount = CompletedCount = 0;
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
	if (PreviewController.IsValid())
	{
		PreviewController->OnDrag.RemoveAll(this);
	}
	PreviewController.Reset();
	ClearPreview();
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
