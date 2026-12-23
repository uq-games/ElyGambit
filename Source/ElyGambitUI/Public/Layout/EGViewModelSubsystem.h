#pragma once

#include "CoreMinimal.h"
#include "EGLivePatchProvider.h"
#include "EGSceneServices.h"
#include "Run/EGRunTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "EGViewModelSubsystem.generated.h"

enum class EEGDropZone : uint8;
struct FEGDragPreview;
class AEGChessPlayerController;
class AEGChessUnit;
class UEGViewModel;
class UEGRootLayoutWidget;
class UEGScreen;
class UEGRunDirectorSubsystem;
class UEGEconomySubsystem;
class UEGBattleSubsystem;
class UEGStigmataSubsystem;
class UUserWidget;
class UMVVMViewModelCollectionObject;
class UInputMappingContext;
class UEnhancedInputLocalPlayerSubsystem;
struct FStreamableHandle;

/**
 * One registration per world and local player. Only the formal game world mounts the layout.
 * Game-instance services must not retain this world's viewmodels after travel.
 */
UCLASS()
class ELYGAMBITUI_API UEGViewModelSubsystem final : public UTickableWorldSubsystem
{
	GENERATED_BODY()
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void OnWorldBeginPlay(UWorld& World) override;
	virtual void OnWorldEndPlay(UWorld& World) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual TStatId GetStatId() const override;

	UEGRootLayoutWidget* Layout() const { return Root; }
	AEGChessPlayerController* Player() const;
	UEGRunDirectorSubsystem& Director() const { return *Flow; }
	UEGEconomySubsystem& Economy() const { return *Trade; }
	UEGBattleSubsystem& Battle() const { return *Combat; }
	UEGStigmataSubsystem& Stigmata() const { return *Rewards; }
	IEGSceneProvider* Scene() const;
	IEGGameAudio* Audio() const;
	IEGLivePatchProvider* Patch() const;
	UEGViewModel* ModelByClass(UClass* Class) const;
	template <class T> T* Model() const { return Cast<T>(ModelByClass(T::StaticClass())); }
	void BindSources(UUserWidget& Widget) const;
	UClass* WidgetClass(FName Key) const;

	bool IsAtTitle() const;
	bool IsClosing() const { return bClosing; }
	bool IsPausedByMenu() const { return bPauseOwned; }
	void PlayUI(FName Bank) const;
	UEGScreen* Show(FName Name);
	void Back();
	void Pause();
	void ToggleShop();
	void ToggleStats();
	void InspectCard(const FEGOrder& Card);
	void OpenSettings();
	void OpenUpdates();
	void Restart();
	void RetryFinal();
	void MainMenu();
	void QuitGame();
	void OnPatchChanged();

private:
	void ToggleDrawer(FName Name);
	void RefreshBoard();
	void RefreshInventory();
	void QueueBoardRefresh();
	void FlushBoardInput();
	void CancelBoardRefresh();
	float BannerAge = 0.f;
	void BoardTick(float DeltaTime);
	void InspectUnit(AEGChessUnit* Unit);
	void RecordTrade(int64 Revision, EEGOrder Order);
	void TrackDrag(const FEGDragPreview* Preview);
	EEGDropZone ResolveDrop(FVector2D Pixel, FEGOrder& Order);
	void Mount(UWorld& World);
	bool InstallModels();
	void ReleasePlayer();
	void Unmount();
	void RefreshInput();
	void RestorePauseView();
	void ResumeOwnedPause();
	void Synchronize();
	void SceneChanged();
	void PhaseChanged(EEGRunPhase Previous, EEGRunPhase Next);
	void ClearMenus();
	void RemoveSceneOverlay();

	UPROPERTY(Transient)
	TObjectPtr<UEGRootLayoutWidget> Root;
	UPROPERTY(Transient)
	TObjectPtr<UMVVMViewModelCollectionObject> Registry;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UEGViewModel>> Instances;
	UPROPERTY(Transient)
	TObjectPtr<UEGRunDirectorSubsystem> Flow;
	UPROPERTY(Transient)
	TObjectPtr<UEGEconomySubsystem> Trade;
	UPROPERTY(Transient)
	TObjectPtr<UEGBattleSubsystem> Combat;
	UPROPERTY(Transient)
	TObjectPtr<UEGStigmataSubsystem> Rewards;
	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> UIInput;
	TWeakObjectPtr<UEnhancedInputLocalPlayerSubsystem> InputOwner;
	TWeakObjectPtr<AEGChessPlayerController> Controller;
	TWeakObjectPtr<UObject> SceneObject;
	TWeakObjectPtr<UObject> AudioObject;
	TWeakObjectPtr<UObject> PatchObject;
	TSharedPtr<FStreamableHandle> Styles;
	EEGSceneState Displayed = EEGSceneState::Dormant;
	EEGRunPhase ShownPhase = EEGRunPhase::Inactive;
	int32 ShownPatch = INDEX_NONE;
	FGuid ActiveRun;
	double RefreshIn = 0.;
	FVector2D DragPoint = FVector2D::ZeroVector;
	enum class EInventoryRefresh : uint8
	{
		None,
		Trade,
		Party
	};
	EInventoryRefresh PendingRefresh = EInventoryRefresh::Party;
	FDelegateHandle BoardRefresh;
	bool bRequestSync = false;
	bool bInstallRequested = false;
	bool bPauseOwned = false;
	bool bPreviousPausedCamera = false;
	bool bHasTitle = false;
	bool bClosing = false;
	bool bTravelling = false;
	bool bShowOffer = false;
};
