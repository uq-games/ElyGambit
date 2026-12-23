#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "EGChessBoard.generated.h"

class UMaterialInstanceDynamic;
class UStaticMeshComponent;

/** The origin is the center of the playable surface, not an individual square. */
UCLASS()
class ELYGAMBITGAMEPLAY_API AEGChessBoard final : public AActor
{
	GENERATED_BODY()
public:
	AEGChessBoard();
	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	UFUNCTION(BlueprintPure)
	bool IsCell(FIntPoint Cell) const;
	UFUNCTION(BlueprintPure)
	bool CanDeploy(FIntPoint Cell) const;
	UFUNCTION(BlueprintPure)
	FVector CellToWorld(FIntPoint Cell) const;
	UFUNCTION(BlueprintPure)
	bool WorldToCell(FVector Position, FIntPoint& Cell) const;
	bool ProjectRay(FVector Origin, FVector Direction, FIntPoint& Cell, FVector* OutPoint = nullptr) const;
	FVector ClampToSurface(FVector Position, float Padding) const;
	TArray<FIntPoint> Footprint(FIntPoint Centre, FIntPoint Size) const;
	FVector Station(bool bPlayer) const;
	FVector2D Extent() const { return FVector2D(Columns * CellWidth, Rows * CellDepth) * .5; }
	void SetPlanning(bool bEnabled);
	virtual void Tick(float DeltaSeconds) override;
	bool PlanningVisible() const;
	void Highlight(FIntPoint Cell, bool bLegal, FIntPoint Size = FIntPoint(1, 1));
	void ClearHighlight();

	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Grid", meta = (ClampMin = "1", ClampMax = "64"))
	int32 Columns = 7;
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Grid", meta = (ClampMin = "1", ClampMax = "64"))
	int32 Rows = 7;
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Grid", meta = (ClampMin = "1"))
	int32 PlayerRows = 3;
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Grid", meta = (ClampMin = "1"))
	float CellWidth = 500.f;
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Grid", meta = (ClampMin = "1"))
	float CellDepth = 500.f;
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Grid")
	float FramingUnitHeight = 590.f;
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Grid")
	bool bIncreasingColumnIsScreenRight = false;

private:
	void BuildGrid();
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Field;
	float FieldAlpha = 0.f;
	bool bPlanning = false;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Hover;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> HoverMaterial;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> PlanningLines;
};
