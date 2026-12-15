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
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> CardBadge;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> Price;
	UPROPERTY(BlueprintReadOnly, Category = "Controls", meta = (BindWidget))
	TObjectPtr<UCommonTextBlock> Role;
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

private:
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
	bool ResolveDrop(FVector2D Pixel, FEGOrder& Intent) const;

protected:
	virtual void NativeOnInitialized() override;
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

protected:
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
	void Track(FVector2D Pixel);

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
