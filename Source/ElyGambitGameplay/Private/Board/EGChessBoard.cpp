#include "Board/EGChessBoard.h"

#include "Actor/EGBoardPerimeter.h"
#include "Board/EGBoardNavigationSubsystem.h"
#include "Components/StaticMeshComponent.h"
#include "EGGameConfigDataAsset.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

AEGChessBoard::AEGChessBoard()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("GridOrigin")));
}

void AEGChessBoard::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	if (auto* Navigation = GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>())
	{
		if (!Navigation->RegisterBoard(*this))
		{
			UE_LOG(LogTemp, Error, TEXT("Only one valid chess board may register per world: %s"), *GetPathName());
		}
	}
}

void AEGChessBoard::BeginPlay()
{
	Super::BeginPlay();
	if (FApp::CanEverRender())
	{
		BuildGrid();
	}
}

void AEGChessBoard::EndPlay(const EEndPlayReason::Type Reason)
{
	if (auto* Navigation = GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>())
	{
		Navigation->UnregisterBoard(*this);
	}
	Super::EndPlay(Reason);
}

bool AEGChessBoard::IsCell(FIntPoint Cell) const
{
	return Cell.X >= 0 && Cell.Y >= 0 && Cell.X < Columns && Cell.Y < Rows;
}

bool AEGChessBoard::CanDeploy(FIntPoint Cell) const
{
	return IsCell(Cell) && Cell.Y < PlayerRows;
}

FVector AEGChessBoard::CellToWorld(FIntPoint C) const
{
	const auto E = Extent();
	return GetActorTransform().TransformPosition(
		FVector((C.X + .5) * CellWidth - E.X, (C.Y + .5) * CellDepth - E.Y, 0));
}

bool AEGChessBoard::WorldToCell(FVector Position, FIntPoint& Cell) const
{
	Cell = FIntPoint(INDEX_NONE, INDEX_NONE);
	if (Position.ContainsNaN() || CellWidth <= 0 || CellDepth <= 0)
	{
		return false;
	}
	const auto Local = GetActorTransform().InverseTransformPosition(Position);
	const auto E = Extent();
	if (Local.X < -E.X || Local.X >= E.X || Local.Y < -E.Y || Local.Y >= E.Y)
	{
		return false;
	}
	Cell.X = FMath::FloorToInt((Local.X + E.X) / CellWidth);
	Cell.Y = FMath::FloorToInt((Local.Y + E.Y) / CellDepth);
	return IsCell(Cell);
}

bool AEGChessBoard::ProjectRay(FVector Origin, FVector Direction, FIntPoint& Cell, FVector* OutPoint) const
{
	const FVector Normal = GetActorUpVector();
	const double Cosine = FVector::DotProduct(Direction, Normal);
	if (FMath::Abs(Cosine) < UE_SMALL_NUMBER)
	{
		return false;
	}
	const double Distance = FVector::DotProduct(GetActorLocation() - Origin, Normal) / Cosine;
	const FVector Intersection = Origin + Direction * Distance;
	if (Distance < 0 || !WorldToCell(Intersection, Cell))
	{
		return false;
	}
	if (OutPoint)
	{
		*OutPoint = Intersection;
	}
	return true;
}

FVector AEGChessBoard::ClampToSurface(FVector Position, float Padding) const
{
	FVector P = GetActorTransform().InverseTransformPosition(Position);
	const auto E = Extent();
	P.X = FMath::Clamp(P.X, -E.X + Padding, E.X - Padding);
	P.Y = FMath::Clamp(P.Y, -E.Y + Padding, E.Y - Padding);
	P.Z = 0.;
	return GetActorTransform().TransformPosition(P);
}

TArray<FIntPoint> AEGChessBoard::Footprint(FIntPoint Centre, FIntPoint Size) const
{
	TArray<FIntPoint> Cells;
	if (Size.X <= 0 || Size.Y <= 0 || Size.X > Columns || Size.Y > Rows || Size.X % 2 == 0 || Size.Y % 2 == 0 ||
		!IsCell(Centre))
	{
		return Cells;
	}
	const FIntPoint Start = Centre - Size / 2;
	for (int32 Y = 0; Y < Size.Y; ++Y)
	{
		for (int32 X = 0; X < Size.X; ++X)
		{
			const auto C = Start + FIntPoint(X, Y);
			if (!IsCell(C))
			{
				return {};
			}
			Cells.Add(C);
		}
	}
	return Cells;
}

FVector AEGChessBoard::Station(bool bPlayer) const
{
	const auto Shape =
		EGBoardGeometry::BuildPerimeter(Columns, Rows, CellWidth, CellDepth, bIncreasingColumnIsScreenRight);
	return GetActorTransform().TransformPosition(FVector(bPlayer ? Shape.FriendlyCenter : Shape.EnemyCenter, 0));
}

void AEGChessBoard::BuildGrid()
{
	auto* Plane = EGGameData::Load<UStaticMesh>(TEXT("Plane"));
	auto* Edge = EGGameData::Load<UMaterialInterface>(TEXT("M_ChessBoardPerimeter"));
	if (!Plane || !Edge)
	{
		return;
	}
	auto Layer = [&](FVector Local, FVector Scale, double Angle, UMaterialInterface* Parent)
	{
		auto* M = NewObject<UStaticMeshComponent>(this);
		M->SetupAttachment(GetRootComponent());
		M->SetStaticMesh(Plane);
		M->SetCanEverAffectNavigation(false);
		M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		M->SetCastShadow(false);
		M->SetRelativeTransform(FTransform(FRotator(0, Angle, 0), Local, Scale));
		M->SetMaterial(0, Parent);
		M->SetTranslucentSortPriority(2);
		M->RegisterComponent();
		return M;
	};
	const auto E = Extent();
	const double Width = FMath::Clamp(FMath::Min(CellWidth, CellDepth) * .03f, 5.f, 16.f);
	const auto Shape =
		EGBoardGeometry::BuildPerimeter(Columns, Rows, CellWidth, CellDepth, bIncreasingColumnIsScreenRight);
	const FLinearColor Pink(1.8f, .43f, .93f);
	auto* Rim = UMaterialInstanceDynamic::Create(Edge, this);
	Rim->SetVectorParameterValue(TEXT("Tint"), Pink);
	for (const auto& Line : Shape.Segments)
	{
		auto Delta = Line.End - Line.Start;
		Layer(FVector((Line.Start + Line.End) * .5, 1.6), FVector((Delta.Size() + 1.) / 100., Width / 100., 1.),
			  FMath::RadiansToDegrees(FMath::Atan2(Delta.Y, Delta.X)), Rim);
	}
	for (int32 Boundary : {PlayerRows, Rows - PlayerRows})
	{
		auto* Tint = UMaterialInstanceDynamic::Create(Edge, this);
		Tint->SetVectorParameterValue(TEXT("Tint"), Boundary == PlayerRows ? FLinearColor(.12f, 1.5f, 2.2f)
																		   : FLinearColor(.8f, .24f, .38f));
		PlanningLines.Add(
			Layer(FVector(0, Boundary * CellDepth - E.Y, 1.4), FVector(E.X / 50., Width / 60., 1.), 0, Tint));
	}
	if (auto* Grid = EGGameData::Load<UMaterialInterface>(TEXT("MI_ChessBoardGhost")))
	{
		auto* Tint = UMaterialInstanceDynamic::Create(Grid, this);
		Tint->SetScalarParameterValue(TEXT("Rows"), Rows);
		Tint->SetScalarParameterValue(TEXT("Columns"), Columns);
		PlanningLines.Add(Layer(FVector(0, 0, .7), FVector(E.X / 50., E.Y / 50., 1.), 0, Tint));
	}
	if (auto* Hint = EGGameData::Load<UMaterialInterface>(TEXT("MI_ChessCellHighlight")))
	{
		Field = UMaterialInstanceDynamic::Create(Hint, this);
		Field->SetScalarParameterValue(TEXT("IsLegal"), 1.f);
		Field->SetVectorParameterValue(TEXT("LegalColor"), FLinearColor(.017f, .64f, 1.3f));
		Field->SetScalarParameterValue(TEXT("BorderWidth"), .012f);
		Field->SetScalarParameterValue(TEXT("Glow"), 1.2f);
		for (int32 Row = 0; Row < PlayerRows; ++Row)
		{
			for (int32 Col = 0; Col < Columns; ++Col)
			{
				const FVector Local = GetActorTransform().InverseTransformPosition(CellToWorld({Col, Row}));
				PlanningLines.Add(
					Layer(Local + FVector::UpVector, FVector(CellWidth / 101., CellDepth / 101., 1.), 0, Field));
			}
		}
		HoverMaterial = UMaterialInstanceDynamic::Create(Hint, this);
		HoverMaterial->SetScalarParameterValue(TEXT("Opacity"), .82f);
		HoverMaterial->SetScalarParameterValue(TEXT("Glow"), 2.5f);
		Hover = Layer(FVector::ZeroVector, FVector::OneVector, 0, HoverMaterial);
		Hover->SetTranslucentSortPriority(3);
	}
	SetPlanning(false);
}

void AEGChessBoard::SetPlanning(bool bEnabled)
{
	ClearHighlight();
	bPlanning = bEnabled;
	if (bPlanning || FieldAlpha == 0.f)
	{
		for (UStaticMeshComponent* Line : PlanningLines)
		{
			Line->SetVisibility(bEnabled);
		}
	}
	if (Field)
	{
		Field->SetScalarParameterValue(TEXT("Opacity"), FieldAlpha * .57f);
	}
	SetActorTickEnabled(bPlanning || FieldAlpha > 0.f);
}

bool AEGChessBoard::PlanningVisible() const
{
	return !PlanningLines.IsEmpty() && PlanningLines.Last()->IsVisible();
}

void AEGChessBoard::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	FieldAlpha = FMath::FInterpConstantTo(FieldAlpha, bPlanning ? 1.f : 0.f, DeltaSeconds, 10.f);
	if (Field)
	{
		Field->SetScalarParameterValue(TEXT("Opacity"), FieldAlpha * .57f);
	}
	if (FieldAlpha <= 0.f)
	{
		SetPlanning(false);
	}
	else if (FieldAlpha >= 1.f)
	{
		SetActorTickEnabled(false);
	}
}

void AEGChessBoard::Highlight(FIntPoint Address, bool bLegal, FIntPoint Size)
{
	if (!Hover || !IsCell(Address))
	{
		ClearHighlight();
		return;
	}
	Hover->SetWorldLocation(CellToWorld(Address) + GetActorUpVector() * 2.);
	Hover->SetRelativeScale3D(FVector(CellWidth * Size.X / 100., CellDepth * Size.Y / 100., 1.));
	HoverMaterial->SetScalarParameterValue(TEXT("IsLegal"), bLegal ? 1.f : 0.f);
	Hover->SetVisibility(true);
}

void AEGChessBoard::ClearHighlight()
{
	if (Hover)
	{
		Hover->SetVisibility(false);
	}
}
