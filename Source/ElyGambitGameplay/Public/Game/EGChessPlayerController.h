#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "Run/EGRunTypes.h"
#include "EGChessPlayerController.generated.h"

class UInputMappingContext;
class UEnhancedInputLocalPlayerSubsystem;
class UInputAction;
class AEGChessBoard;
class AEGChessUnit;
class UEGEconomySubsystem;
class UEGHeroDataAsset;

// Synchronous, read-only presentation of one drag. Copies of the order never
// authorize a purchase. Drop resolves the pointer and validates the revision again.
struct FEGDragPreview
{
	FEGOrder Intent;
	FVector2D Pixel = FVector2D::ZeroVector;
	FVector Ground = FVector::ZeroVector;
	TWeakObjectPtr<const UEGHeroDataAsset> Hero;
	TWeakObjectPtr<AEGChessUnit> MergeUnit;
	FIntPoint MergeCell = FIntPoint(INDEX_NONE, INDEX_NONE);
	int32 Gain = 0;

	bool IsMerge() const { return Gain > 0; }
	bool OverTarget() const { return IsMerge() && Intent.Cell == MergeCell; }
};

DECLARE_MULTICAST_DELEGATE_OneParam(FEGInspectUnit, AEGChessUnit*);
DECLARE_MULTICAST_DELEGATE_OneParam(FEGOrderFeedback, EEGOrderResult);
DECLARE_MULTICAST_DELEGATE_OneParam(FEGDragView, const FEGDragPreview*);
enum class EEGDropZone : uint8
{
	Board,
	Order,
	Cancel
};
DECLARE_DELEGATE_RetVal_TwoParams(EEGDropZone, FEGResolveDrop, FVector2D, FEGOrder&);

/** Enhanced Input and the HUD submit the same intent and revision. */
UCLASS()
class ELYGAMBITGAMEPLAY_API AEGChessPlayerController : public APlayerController
{
	GENERATED_BODY()
public:
	AEGChessPlayerController();
	virtual void SetupInputComponent() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void PlayerTick(float DeltaSeconds) override;
	bool BeginDrag(const FEGOrder& Intent, FVector2D Screen);
	void PreviewDrag(FVector2D Screen);
	EEGOrderResult Drop(FVector2D Screen);
	void CancelDrag();
	bool IsDragging() const { return Drag.IsSet(); }
	bool CellAt(FVector2D Position, FIntPoint& Out, FVector* OutPoint = nullptr) const;
	AEGChessUnit* Pick(FVector2D Screen) const;
	void SetBoardInput(bool bEnabled);
	bool BoardInputEnabled() const { return bBoardInput; }
	FSimpleMulticastDelegate OnBoardPress;
	FEGInspectUnit OnInspect;
	FEGOrderFeedback OnFeedback;
	FEGDragView OnDrag;
	FEGResolveDrop ResolveDrop;
	FSimpleMulticastDelegate OnBack;

private:
	void Press();
	void Secondary();
	void Release();
	void Back();
	void StartFight();
	void Roll();
	void Toggle();
	void PhaseChanged(EEGRunPhase Previous, EEGRunPhase Current);
	EEGDropZone BuildDrop(FVector2D Screen, FEGOrder& Order, FVector* OutPoint = nullptr) const;
	FVector2D Cursor() const;

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> Mapping;
	TWeakObjectPtr<UEnhancedInputLocalPlayerSubsystem> MappingOwner;
	UPROPERTY(Transient)
	TObjectPtr<UEGEconomySubsystem> Economy;
	TOptional<FEGDragPreview> Drag;
	TOptional<FEGOrder> Highlighted;
	TWeakObjectPtr<AEGChessUnit> Pressed;
	FVector2D Down = FVector2D::ZeroVector;
	bool bBoardInput = true;
	bool bBoardDrag = false;
	bool bPressedBoard = false;
};
