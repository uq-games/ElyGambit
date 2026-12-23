#include "Game/EGChessPlayerController.h"

#include "Board/EGBoardNavigationSubsystem.h"
#include "Board/EGChessBoard.h"
#include "Board/EGChessUnit.h"
#include "Camera/CameraActor.h"
#include "Combat/EGBattleSubsystem.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Kismet/GameplayStatics.h"
#include "Run/EGEconomySubsystem.h"
#include "Run/EGRunDirectorSubsystem.h"

AEGChessPlayerController::AEGChessPlayerController()
{
	bShowMouseCursor = true;
	bAutoManageActiveCameraTarget = false;
}

void AEGChessPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	auto* Enhanced = Cast<UEnhancedInputComponent>(InputComponent);
	if (!Enhanced)
	{
		return;
	}
	Mapping = NewObject<UInputMappingContext>(this);
	auto Action = [this](FKey Key)
	{
		auto* Created = NewObject<UInputAction>(Mapping);
		Created->ValueType = EInputActionValueType::Boolean;
		Created->bTriggerWhenPaused = Key == EKeys::Escape;
		Mapping->MapKey(Created, Key);
		return Created;
	};
	auto* Primary = Action(EKeys::LeftMouseButton);
	Enhanced->BindAction(Primary, ETriggerEvent::Started, this, &ThisClass::Press);
	Enhanced->BindAction(Primary, ETriggerEvent::Completed, this, &ThisClass::Release);
	Enhanced->BindAction(Primary, ETriggerEvent::Canceled, this, &ThisClass::CancelDrag);
	Enhanced->BindAction(Action(EKeys::Escape), ETriggerEvent::Started, this, &ThisClass::Back);
	Enhanced->BindAction(Action(EKeys::RightMouseButton), ETriggerEvent::Started, this, &ThisClass::Secondary);
	Enhanced->BindAction(Action(EKeys::SpaceBar), ETriggerEvent::Started, this, &ThisClass::StartFight);
	Enhanced->BindAction(Action(EKeys::D), ETriggerEvent::Started, this, &ThisClass::Roll);
	Enhanced->BindAction(Action(EKeys::L), ETriggerEvent::Started, this, &ThisClass::Toggle);
}

void AEGChessPlayerController::BeginPlay()
{
	Super::BeginPlay();
	if (!IsLocalPlayerController())
	{
		return;
	}
	if (auto* Input = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer());
		Input && Mapping)
	{
		Input->AddMappingContext(Mapping, 0);
	}
	Economy = GetWorld()->GetSubsystem<UEGEconomySubsystem>();
	auto* Director = GetWorld()->GetSubsystem<UEGRunDirectorSubsystem>();
	Director->OnPhaseChanged.AddUObject(this, &ThisClass::PhaseChanged);
	TArray<AActor*> Cameras;
	UGameplayStatics::GetAllActorsOfClassWithTag(this, ACameraActor::StaticClass(), TEXT("EG.BoardCamera"), Cameras);
	if (Cameras.Num())
	{
		SetViewTarget(Cameras[0]);
	}
	SetInputMode(FInputModeGameAndUI()
					 .SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock)
					 .SetHideCursorDuringCapture(false));
}

void AEGChessPlayerController::EndPlay(const EEndPlayReason::Type Reason)
{
	if (auto* Director = GetWorld()->GetSubsystem<UEGRunDirectorSubsystem>())
	{
		Director->OnPhaseChanged.RemoveAll(this);
	}
	if (auto* Input = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer());
		Input && Mapping)
	{
		Input->RemoveMappingContext(Mapping);
	}
	CancelDrag();
	ResolveDrop.Unbind();
	Super::EndPlay(Reason);
}

void AEGChessPlayerController::PhaseChanged(EEGRunPhase Previous, EEGRunPhase Current)
{
	CancelDrag();
	OnInspect.Broadcast(nullptr);
}

void AEGChessPlayerController::SetBoardInput(bool bEnabled)
{
	bBoardInput = bEnabled;
	if (!bEnabled)
	{
		CancelDrag();
	}
}

FVector2D AEGChessPlayerController::Cursor() const
{
	float X = -1, Y = -1;
	GetMousePosition(X, Y);
	return FVector2D(X, Y);
}

bool AEGChessPlayerController::CellAt(FVector2D Position, FIntPoint& Out, FVector* OutPoint) const
{
	const auto* Nav = GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>();
	const auto* Board = Nav ? Nav->Board() : nullptr;
	FVector Origin, Direction;
	return Board && DeprojectScreenPositionToWorld(Position.X, Position.Y, Origin, Direction) &&
		   Board->ProjectRay(Origin, Direction, Out, OutPoint);
}

AEGChessUnit* AEGChessPlayerController::Pick(FVector2D Screen) const
{
	if (!bBoardInput || !Economy)
	{
		return nullptr;
	}
	auto* Battle = GetWorld()->GetSubsystem<UEGBattleSubsystem>();
	auto* Nav = GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>();
	if (!Battle->Running())
	{
		FIntPoint Cell;
		if (CellAt(Screen, Cell))
		{
			if (auto* Unit = Economy->Unit(Nav->Occupant(Cell)))
			{
				const auto* Record = Economy->Party().Find(Unit->Id());
				const int32 Part = Record ? Record->Devices.IndexOfByKey(Cell) : INDEX_NONE;
				return Part == INDEX_NONE ? Unit : Economy->Unit(UEGEconomySubsystem::DeviceId(Unit->Id(), Part));
			}
		}
	}
	AEGChessUnit* Candidate = nullptr;
	double Best = DBL_MAX;
	auto Test = [&](AEGChessUnit* Unit)
	{
		if (!IsValid(Unit) || Unit->IsHidden() || !Unit->Spec().Definition)
		{
			return;
		}
		const auto& Rig = Unit->Spec().Definition->PresentationProfile;
		FVector2D Point, Edge;
		const FVector Center = Unit->GroundPosition() + FVector::UpVector * (Rig.PresentationHeight * .45);
		if (!ProjectWorldLocationToScreen(Center, Point) ||
			!ProjectWorldLocationToScreen(
				Center + FVector::ForwardVector * FMath::Max(90.f, Rig.PresentationPickRadius), Edge))
		{
			return;
		}
		const double Score = (Screen - Point).SizeSquared() / FMath::Max(256., (Point - Edge).SizeSquared());
		if (Score <= 1. && Score < Best)
		{
			Best = Score;
			Candidate = Unit;
		}
	};
	if (Battle->Running())
	{
		for (AEGChessUnit* Unit : Battle->Units())
		{
			Test(Unit);
		}
	}
	else
	{
		for (AEGChessUnit* Unit : Economy->BoardUnits())
		{
			Test(Unit);
		}
		for (AEGChessUnit* Unit : Battle->PreviewUnits())
		{
			Test(Unit);
		}
	}
	return Candidate;
}

void AEGChessPlayerController::Press()
{
	if (const auto* Flow = GetWorld()->GetSubsystem<UEGRunDirectorSubsystem>();
		Flow && Flow->Phase() == EEGRunPhase::Settlement)
	{
		OnBack.Broadcast();
		return;
	}
	if (!bBoardInput || Drag.IsSet())
	{
		return;
	}
	OnBoardPress.Broadcast();
	bPressedBoard = true;
	Down = Cursor();
	Pressed = Pick(Down);
}

void AEGChessPlayerController::PlayerTick(float DeltaSeconds)
{
	Super::PlayerTick(DeltaSeconds);
	if (!bBoardInput || !Economy)
	{
		return;
	}
	if (!Drag && Pressed.IsValid() && Pressed->Team() == EEGTeam::Allies &&
		Pressed->Mode() == EEGUnitMode::Preparation && (Cursor() - Down).SizeSquared() > 36.)
	{
		const auto& Spec = Pressed->Spec();
		auto Order = Economy->NewOrder(EEGOrder::Move, Spec.Part == INDEX_NONE ? Spec.Id : Spec.OwnerId);
		Order.Part = Spec.Part;
		bBoardDrag = BeginDrag(Order, Down);
	}
	if (bBoardDrag && Drag)
	{
		PreviewDrag(Cursor());
	}
}

void AEGChessPlayerController::Secondary()
{
	if (Drag)
	{
		CancelDrag();
	}
	else if (bBoardInput)
	{
		OnBoardPress.Broadcast();
		OnInspect.Broadcast(nullptr);
	}
}

void AEGChessPlayerController::Release()
{
	if (!bBoardInput || !bPressedBoard)
	{
		return;
	}
	bPressedBoard = false;
	if (bBoardDrag && Drag)
	{
		Drop(Cursor());
	}
	else if (!Drag)
	{
		OnInspect.Broadcast(Pressed.Get());
	}
	Pressed.Reset();
}

bool AEGChessPlayerController::BeginDrag(const FEGOrder& Intent, FVector2D Screen)
{
	if (!Economy || !bBoardInput || Drag.IsSet() || Intent.Revision != Economy->Revision() ||
		!GetWorld()->GetSubsystem<UEGRunDirectorSubsystem>()->CanTradeShop())
	{
		return false;
	}
	const bool bEdit = GetWorld()->GetSubsystem<UEGRunDirectorSubsystem>()->CanEditBoard();
	if (!bEdit && Intent.Action == EEGOrder::Move)
	{
		return false;
	}
	Drag = Intent;
	Down = Screen;
	if (auto* Board = GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->Board())
	{
		Board->SetPlanning(bEdit && !Economy->MergeTarget(Intent));
	}
	PreviewDrag(Screen);
	return true;
}

EEGDropZone AEGChessPlayerController::BuildDrop(FVector2D Screen, FEGOrder& Order, FVector* OutPoint) const
{
	if (!Drag)
	{
		return EEGDropZone::Cancel;
	}
	Order = Drag.GetValue();
	if (ResolveDrop.IsBound())
	{
		const auto Zone = ResolveDrop.Execute(Screen, Order);
		if (Zone != EEGDropZone::Board)
		{
			return Zone;
		}
	}
	return CellAt(Screen, Order.Cell, OutPoint) ? EEGDropZone::Order : EEGDropZone::Cancel;
}

void AEGChessPlayerController::PreviewDrag(FVector2D Screen)
{
	if (!Drag || !Economy)
	{
		return;
	}
	auto* Board = GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->Board();
	if (!Board)
	{
		return;
	}
	FEGOrder Candidate;
	auto Preview = Drag.GetValue();
	Preview.Cell = FIntPoint(INDEX_NONE, INDEX_NONE);
	FVector CursorWorldPoint = FVector::ZeroVector;
	if (GetWorld()->GetSubsystem<UEGRunDirectorSubsystem>()->CanEditBoard() &&
		BuildDrop(Screen, Candidate, &CursorWorldPoint) == EEGDropZone::Order && Board->IsCell(Candidate.Cell))
	{
		Preview.Cell = Candidate.Cell;
		if (!Economy->MergeTarget(Preview))
		{
			Board->Highlight(Candidate.Cell, Economy->Preview(Candidate) == EEGOrderResult::Success);
		}
		else
		{
			Board->ClearHighlight();
		}
	}
	else
	{
		Board->ClearHighlight();
	}
	OnDrag.Broadcast(&Preview, Screen, CursorWorldPoint);
}

EEGOrderResult AEGChessPlayerController::Drop(FVector2D Screen)
{
	FEGOrder Candidate;
	const bool bValid = BuildDrop(Screen, Candidate) == EEGDropZone::Order;
	CancelDrag();
	const auto Outcome = bValid && Economy ? Economy->Execute(Candidate) : EEGOrderResult::InvalidCell;
	if (bValid)
	{
		OnFeedback.Broadcast(Outcome);
	}
	return Outcome;
}

void AEGChessPlayerController::CancelDrag()
{
	Pressed.Reset();
	bPressedBoard = false;
	bBoardDrag = false;
	if (!Drag)
	{
		return;
	}
	Drag.Reset();
	if (auto* Nav = GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>())
	{
		if (auto* Board = Nav->Board())
		{
			Board->SetPlanning(false);
		}
	}
	OnDrag.Broadcast(nullptr, FVector2D::ZeroVector, FVector::ZeroVector);
}

void AEGChessPlayerController::Back()
{
	if (Drag || Pressed.IsValid())
	{
		CancelDrag();
	}
	else
	{
		OnBack.Broadcast();
	}
}

void AEGChessPlayerController::StartFight()
{
	if (const auto* Flow = GetWorld()->GetSubsystem<UEGRunDirectorSubsystem>();
		Flow && Flow->Phase() == EEGRunPhase::Settlement)
	{
		OnBack.Broadcast();
		return;
	}
	if (!bBoardInput || Drag)
	{
		return;
	}
	GetWorld()->GetSubsystem<UEGRunDirectorSubsystem>()->BeginCombat();
}

void AEGChessPlayerController::Roll()
{
	if (Economy && bBoardInput && !Drag)
	{
		OnFeedback.Broadcast(Economy->Execute(Economy->NewOrder(EEGOrder::Refresh)));
	}
}

void AEGChessPlayerController::Toggle()
{
	if (Economy && bBoardInput && !Drag)
	{
		OnFeedback.Broadcast(Economy->Execute(Economy->NewOrder(EEGOrder::LockShop)));
	}
}
