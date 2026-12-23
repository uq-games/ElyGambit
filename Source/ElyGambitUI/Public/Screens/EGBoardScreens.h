#pragma once

#include "CoreMinimal.h"
#include "Blueprint/DragDropOperation.h"
#include "Layout/EGScreen.h"
#include "ViewModels/EGBoardViewModels.h"
#include "ViewModels/EGCombatFeedbackViewModel.h"
#include "ViewModels/EGStigmataViewModel.h"
#include "EGBoardScreens.generated.h"

class AEGChessPlayerController;
class UCanvasPanel;
class UDynamicEntryBox;
class UImage;
class USizeBox;
class USlider;
class UProgressBar;
class AEGChessUnit;

UCLASS()
class ELYGAMBITUI_API UEGCardDragOperation final : public UDragDropOperation
{
	GENERATED_BODY()
public:
	TWeakObjectPtr<AEGChessPlayerController> Controller;
	virtual void Dragged_Implementation(const FPointerEvent& Event) override;
	virtual void DragCancelled_Implementation(const FPointerEvent& Event) override;
};

UCLASS(Abstract)
class ELYGAMBITUI_API UEGCardEntry : public UUserWidget
{
	GENERATED_BODY()
public:
	void Present(const FEGCardSlot& Item);
	const FEGOrder& Request() const { return Card.Order; }

protected:
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UImage> Artwork;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> CardName;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> CardLevel;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> CardBadge;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> Price;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> Role;
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UCanvasPanel> OfferTip;
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UCanvasPanel> Cost;
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UCanvasPanel> Taint;
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> TaintRim;
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> TaintFigure;
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> DealBack;
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> TaintPadlock;
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UCommonTextBlock> TaintReason;
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UCommonTextBlock> OfferSummary;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCanvasPanel> Face;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCanvasPanel> Sold;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCanvasPanel> Badge;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCanvasPanel> Shortfall;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UImage> CurrentHighlight;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UImage> UpgradeGlow;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnMouseButtonDoubleClick(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual void NativeOnMouseEnter(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual void NativeOnMouseLeave(const FPointerEvent& Event) override;
	virtual void NativeOnDragDetected(const FGeometry& Geometry, const FPointerEvent& Event,
									  UDragDropOperation*& Out) override;
	virtual void NativeOnMouseCaptureLost(const FCaptureLostEvent& Event) override;

	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;
	virtual void NativeDestruct() override;

private:
	float Arrival = 0.f;
	float Lift = 0.f;
	float BlockedTime = 0.f;
	float DealTime = 0.f;
	UPROPERTY(Transient)
	FEGCardSlot Card;
	TOptional<FEGOrder> Pressed;
};

UCLASS(Abstract)
class ELYGAMBITUI_API UEGBoardHUD : public UEGScreen
{
	GENERATED_BODY()
public:
	virtual bool AllowsBoardInput() const override { return true; }
	virtual FGameplayTag Layer() const override;
	UFUNCTION(BlueprintCallable)
	void SetCards(const TArray<FEGCardSlot>& Items);
	UFUNCTION(BlueprintCallable)
	void SetMeters(const TArray<FEGUnitGauge>& Gauges);
	UFUNCTION(BlueprintCallable)
	void SetHits(const TArray<FEGFloatingValue>& Values);
	UFUNCTION(BlueprintCallable)
	void SetSignets(const TArray<FEGSignetChoice>& Items);
	// Last visible gauge after crowding and face clearance, in the caller's Slate space.
	FBox2D MeterBoundsIn(const FGuid& Subject, const UWidget& Surface) const;
	bool ResolveDrop(FVector2D Pixel, FEGOrder& Intent) const;
	void HoverCard(const UEGCardEntry* Source, const FEGCardSlot* Card);
	void HoverUnit(AEGChessUnit* Unit, FVector2D Pixel);
	bool IsOverSale() const { return bInSale; }
	void DismissOutside(FVector2D Absolute);
	bool ClosePressure();
	bool PressureOpen() const { return bPressureOpen; }
	void EnterSettlement(bool bActive);
	void UpdateSale(FVector2D Pixel, bool bActive);

private:
	void ConfigurePressure();
	void TogglePressure();
	void InspectPressure(int32 Point);
	void AnimatePressure(float Delta);
	bool bPressureOpen = false;
	bool bInSettlement = false;
	float PressureEase = 0.f;
	int32 PressureSelection = INDEX_NONE;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> PressureTier;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> PressureResult;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> PressureAttack;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> PressureDefense;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> PressureHealth;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> PressureArmy;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> PressureStore;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> PressureNote;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> SkipAfterImpact;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> SkipPlate;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> DeltaPlate;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UCanvasPanel> PressureSheet;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> ThreatFlow;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> ThreatArrow;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UEGActionButton> PressureButton;

	// Key by the event, not by its recycled entry index.
	struct FNumberBatch;
	struct FNumberSeat
	{
		FVector2D Shift = FVector2D::ZeroVector;
		FVector2D Origin = FVector2D::ZeroVector;
		float Fit = 1.f;
		double Ceiling = 0.;
		FVector2D Reservation = FVector2D::ZeroVector;
		// Snapshot in Vitals coordinates for adjacent units crossing a held number.
		FBox2D Held{ForceInit};
		FGuid Subject;
	};
	FVector2D NumberSurface = FVector2D::ZeroVector;
	TMap<int32, FNumberSeat> NumberOffsets;
	// Last laid-out meter rectangles in Vitals local space. They own no widgets or actors.
	TMap<FGuid, FBox2D> MeterBounds;

protected:
	// The compiled MVVM view reads these three HUD targets by name.
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> Seconds;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> Pressure;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UProgressBar> Threat;
	virtual void NativeOnInitialized() override;
	virtual void NativeOnDeactivated() override;
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;
	void ToggleVolume();
	UFUNCTION()
	void VolumeChanged(float Value);
	UFUNCTION()
	void MusicChanged(float Value);
	UFUNCTION()
	void EffectsChanged(float Value);
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<USlider> QuickMusic;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<USlider> QuickEffects;
	UFUNCTION()
	void SaveVolume();
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UEGActionButton> QuickVolume;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UCanvasPanel> VolumePanel;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<USlider> VolumeSlider;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UCanvasPanel> CardPreview;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> FullArtwork;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> PreviewName;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> FullName;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> PreviewRole;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> PreviewLevel;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> PreviewSpecialty;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> PreviewSecondChip;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<class URichTextBlock> PreviewSummary;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UCanvasPanel> UnitTip;
	TWeakObjectPtr<const UEGCardEntry> HoveredCard;
	TWeakObjectPtr<AEGChessUnit> HoveredUnit;
	float PreviewAlpha = 0.f;
	bool bInSale = false;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UEGActionButton> OpenShop;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UEGActionButton> OpenStats;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UEGActionButton> PauseGame;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UEGActionButton> BeginCombat;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UEGActionButton> StageMap;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCanvasPanel> Phase;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCanvasPanel> Boss;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCanvasPanel> HandTray;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCanvasPanel> SellLeft;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCanvasPanel> SellRight;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UDynamicEntryBox> HandCards;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UDynamicEntryBox> SignetIcons;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UDynamicEntryBox> Vitals;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UDynamicEntryBox> FloatingNumbers;
};

UCLASS(Abstract)
class ELYGAMBITUI_API UEGShopDrawer : public UEGScreen
{
	GENERATED_BODY()
public:
	virtual bool AllowsBoardInput() const override { return true; }
	UFUNCTION(BlueprintCallable)
	void SetOffers(const TArray<FEGCardSlot>& Items);
	bool ContainsOfferPanel(FVector2D Pixel) const;
	void TrackPurchase(bool bDragging);

protected:
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCanvasPanel> Drawer;
	virtual void NativeOnActivated() override;
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;
	float Reveal = 0.f;
	bool bShoppingDrag = false;
	float Tuck = 0.f;
	virtual void NativeOnInitialized() override;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UDynamicEntryBox> ShopCards;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UEGActionButton> Reroll;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UEGActionButton> HoldStock;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UEGActionButton> CloseShop;
};

UCLASS(Abstract)
class ELYGAMBITUI_API UEGDragFeedback : public UEGOverlayScreen
{
	GENERATED_BODY()
public:
	void SetTokenVisible(bool bVisible);
	void ShowMerge(class AEGChessUnit* Unit, int32 Gain);
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> MergeLevel;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> MergePill;
	void Track(FVector2D Pixel);

private:
	void PositionMergeHint();
	FGuid MergeSubject;
	int32 DisplayedGain = INDEX_NONE;

protected:
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCanvasPanel> DragToken;
	virtual bool NativeOnDragOver(const FGeometry& Geometry, const FDragDropEvent& Event,
								  UDragDropOperation* Operation) override;
	virtual bool NativeOnDrop(const FGeometry& Geometry, const FDragDropEvent& Event,
							  UDragDropOperation* Operation) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
};

UCLASS(Abstract)
class ELYGAMBITUI_API UEGEncounterNotice : public UEGOverlayScreen
{
	GENERATED_BODY()
protected:
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> NoticeText;
};
