#include "Layout/EGViewModelSubsystem.h"

#include "Blueprint/UserWidget.h"
#include "Combat/EGBattleSubsystem.h"
#include "EGGameConfigDataAsset.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "EnhancedInputSubsystems.h"
#include "Game/EGChessPlayerController.h"
#include "InputMappingContext.h"
#include "Kismet/GameplayStatics.h"
#include "Layout/EGModelRegistry.h"
#include "Layout/EGRootLayoutWidget.h"
#include "Layout/EGScreen.h"
#include "Screens/EGBoardScreens.h"
#include "Framework/Application/SlateApplication.h"
#include "EGGameplayTags.h"
#include "MVVMGameSubsystem.h"
#include "MVVMSubsystem.h"
#include "Misc/PackageName.h"
#include "Run/EGEconomySubsystem.h"
#include "Run/EGRunDirectorSubsystem.h"
#include "Run/EGStigmataSubsystem.h"
#include "Types/MVVMViewModelCollection.h"
#include "View/MVVMView.h"
#include "View/MVVMViewClass.h"
#include "ViewModels/EGMenuViewModels.h"
#include "ViewModels/EGBoardViewModels.h"
#include "ViewModels/EGCombatViewModels.h"
#include "ViewModels/EGStigmataViewModel.h"
#include "ViewModels/EGCombatFeedbackViewModel.h"

void UEGViewModelSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Flow = Collection.InitializeDependency<UEGRunDirectorSubsystem>();
	Trade = Collection.InitializeDependency<UEGEconomySubsystem>();
	Combat = Collection.InitializeDependency<UEGBattleSubsystem>();
	Rewards = Collection.InitializeDependency<UEGStigmataSubsystem>();
}

void UEGViewModelSubsystem::OnWorldBeginPlay(UWorld& World)
{
	Super::OnWorldBeginPlay(World);
	if (!World.IsGameWorld() || World.GetNetMode() != NM_Standalone || !World.GetGameInstance() ||
		UGameplayStatics::GetCurrentLevelName(&World, true) != FPackageName::GetShortName(EGGameData::BoardMapName()))
	{
		return;
	}
	auto* Game = World.GetGameInstance();
	World.ForEachSubsystem<UWorldSubsystem>(
		[&](UWorldSubsystem* Subsystem)
		{
			if (Cast<IEGSceneProvider>(Subsystem))
			{
				SceneObject = Subsystem;
			}
		});
	Game->ForEachSubsystem<UGameInstanceSubsystem>(
		[&](UGameInstanceSubsystem* Subsystem)
		{
			if (Cast<IEGGameAudio>(Subsystem))
			{
				AudioObject = Subsystem;
			}
			if (Cast<IEGLivePatchProvider>(Subsystem))
			{
				PatchObject = Subsystem;
			}
		});
	if (!Scene() || !Flow || !Trade || !Combat || !Rewards)
	{
		UE_LOG(LogTemp, Error, TEXT("EG UI is missing its world contracts"));
		return;
	}
	auto* Models = Game->GetSubsystem<UMVVMGameSubsystem>();
	Registry = Models ? Models->GetViewModelCollection() : nullptr;
	if (ensure(Registry) && InstallModels())
	{
		Mount(World);
	}
}

bool UEGViewModelSubsystem::InstallModels()
{
	// Listen before the first add: an observer may vacate a key before
	// Install returns. Defer retries to Tick, never reenter this transaction.
	bInstallRequested = false;
	auto& Changes = Registry->OnCollectionChanged();
	Changes.RemoveAll(this);
	Changes.AddWeakLambda(this, [this]() { bInstallRequested = true; });
	Instances = EGModels::Install(*this, *Registry);
	if (Instances.IsEmpty())
	{
		if (!bClosing && !bInstallRequested)
		{
			UE_LOG(LogTemp, Warning, TEXT("EG UI waiting for shared view model contexts"));
		}
		return false;
	}
	Changes.RemoveAll(this);
	bInstallRequested = false;

	Scene()->SceneChanged().AddUObject(this, &ThisClass::SceneChanged);
	Flow->OnPhaseChanged.AddUObject(this, &ThisClass::PhaseChanged);
	Trade->OnChanged.AddUObject(this, &ThisClass::RecordTrade);
	for (UEGViewModel* Instance : Instances)
	{
		Instance->Connect();
	}
	return true;
}

UEGViewModel* UEGViewModelSubsystem::ModelByClass(UClass* Class) const
{
	// The world owns these models. Resolve locally even while the collection
	// is changing, so teardown can detach the exact listeners it connected.
	for (UEGViewModel* Instance : Instances)
	{
		if (Instance->GetClass() == Class)
		{
			return Instance;
		}
	}
	return nullptr;
}

void UEGViewModelSubsystem::BindSources(UUserWidget& Widget) const
{
	if (!Registry || bClosing)
	{
		return;
	}
	auto* View = UMVVMSubsystem::GetViewFromUserWidget(&Widget);
	if (!View || !View->GetViewClass())
	{
		return;
	}
	for (const auto& Source : View->GetViewClass()->GetSources())
	{
		auto* Class = Source.GetSourceClass();
		if (!Source.IsViewModel() || !Class || !Class->IsChildOf(UEGViewModel::StaticClass()))
		{
			continue;
		}
		auto* Instance = ModelByClass(Class);
		if (!Instance || !View->SetViewModelByClass(TScriptInterface<INotifyFieldValueChanged>(Instance)))
		{
			UE_LOG(LogTemp, Error, TEXT("Cannot bind %s to %s"), *Class->GetName(), *Widget.GetName());
		}
	}
}

void UEGViewModelSubsystem::Mount(UWorld& World)
{
	if (Root || !Registry || !World.GetGameViewport() || bClosing)
	{
		return;
	}
	auto* PC = Cast<AEGChessPlayerController>(World.GetFirstPlayerController());
	if (!PC || !PC->IsLocalPlayerController() || !PC->GetLocalPlayer())
	{
		return;
	}
	PC->SetBoardInput(false);
	const auto* Data = EGGameData::Config();
	TArray<FSoftObjectPath> Classes;
	if (Data)
	{
		for (const auto& Pair : Data->Screens)
		{
			Classes.AddUnique(Pair.Value.ToSoftObjectPath());
		}
	}
	if (!Classes.IsEmpty())
	{
		Styles = UAssetManager::GetStreamableManager().RequestSyncLoad(Classes);
	}
	auto* LayoutClass = WidgetClass(TEXT("RootLayout"));
	if (!LayoutClass || !LayoutClass->IsChildOf(UEGRootLayoutWidget::StaticClass()))
	{
		UE_LOG(LogTemp, Error, TEXT("No configured WBP_RootLayout in the selected game configuration"));
		Unmount();
		return;
	}

	// Publish input bindings only after the layout has a valid player layer.
	auto* Layout = CreateWidget<UEGRootLayoutWidget>(PC, LayoutClass);
	if (!ensure(Layout) || !Layout->AddToPlayerScreen(0))
	{
		if (Layout)
		{
			Layout->RemoveFromParent();
		}
		UE_LOG(LogTemp, Error, TEXT("Cannot add the board UI to the local player's viewport"));
		Unmount();
		return;
	}
	Root = Layout;
	Controller = PC;
	PC->OnBack.AddUObject(this, &ThisClass::Back);
	PC->OnBoardPress.AddWeakLambda(this,
								   [this]()
								   {
									   if (auto* HUD =
											   Root ? Cast<UEGBoardHUD>(Root->Active(EGTags::UILayerGame)) : nullptr)
									   {
										   HUD->DismissOutside(FSlateApplication::Get().GetCursorPos());
									   }
								   });
	PC->OnInspect.AddUObject(this, &ThisClass::InspectUnit);
	PC->OnDrag.AddUObject(this, &ThisClass::TrackDrag);
	PC->OnFeedback.AddUObject(Model<UEGMatchViewModel>(), &UEGMatchViewModel::Feedback);
	PC->ResolveDrop.BindUObject(this, &ThisClass::ResolveDrop);
	if (auto* Mapping = EGGameData::Load<UInputMappingContext>(TEXT("UIInput")))
	{
		auto* Input = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer());
		if (Input && !Input->HasMappingContext(Mapping))
		{
			UIInput = Mapping;
			InputOwner = Input;
			Input->AddMappingContext(Mapping, 10);
		}
	}

	bRequestSync = true;
	Synchronize();
}

UClass* UEGViewModelSubsystem::WidgetClass(FName Key) const
{
	const auto* Data = EGGameData::Config();
	const auto* Entry = Data ? Data->Screens.Find(Key) : nullptr;
	return Entry ? Entry->Get() : nullptr;
}

void UEGViewModelSubsystem::ReleasePlayer()
{
	CancelBoardRefresh();
	if (auto* PC = Player())
	{
		PC->OnBack.RemoveAll(this);
		PC->OnInspect.RemoveAll(this);
		PC->OnBoardPress.RemoveAll(this);
		PC->OnDrag.RemoveAll(this);
		if (PC->ResolveDrop.IsBoundToObject(this))
		{
			PC->ResolveDrop.Unbind();
		}
		if (auto* Match = Model<UEGMatchViewModel>())
		{
			PC->OnFeedback.RemoveAll(Match);
		}
		PC->SetBoardInput(false);
	}
	// EndPlay may detach the local player before the world subsystem shuts down.
	if (UIInput && InputOwner.IsValid())
	{
		InputOwner->RemoveMappingContext(UIInput);
	}
	InputOwner.Reset();
	UIInput = nullptr;
	if (Root)
	{
		Root->ResetLayout();
		Root->RemoveFromParent();
	}
	Root = nullptr;
	Controller.Reset();
	Displayed = EEGSceneState::Dormant;
	ShownPhase = EEGRunPhase::Inactive;
	PendingRefresh = EInventoryRefresh::Party;
}

void UEGViewModelSubsystem::Unmount()
{
	if (bClosing)
	{
		return;
	}
	bClosing = true;
	if (auto* View = Scene())
	{
		View->SceneChanged().RemoveAll(this);
	}
	if (Flow)
	{
		Flow->OnPhaseChanged.RemoveAll(this);
	}
	if (Trade)
	{
		Trade->OnChanged.RemoveAll(this);
	}
	ReleasePlayer();
	for (UEGViewModel* Instance : Instances)
	{
		Instance->Disconnect();
	}
	if (Registry)
	{
		Registry->OnCollectionChanged().RemoveAll(this);
		EGModels::Release(*Registry, Instances);
	}
	Instances.Reset();
	Registry = nullptr;
	Styles.Reset();
	SceneObject.Reset();
	AudioObject.Reset();
	PatchObject.Reset();
	RestorePauseView();
}

void UEGViewModelSubsystem::OnWorldEndPlay(UWorld& World)
{
	Unmount();
	Super::OnWorldEndPlay(World);
}

void UEGViewModelSubsystem::Deinitialize()
{
	Unmount();
	Flow = nullptr;
	Trade = nullptr;
	Combat = nullptr;
	Rewards = nullptr;
	Super::Deinitialize();
}

void UEGViewModelSubsystem::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Scene() || bClosing || !Registry || bTravelling)
	{
		return;
	}
	if (Instances.IsEmpty() && (!bInstallRequested || !InstallModels()))
	{
		return;
	}
	if (Root && (!Player() || !Player()->GetLocalPlayer()))
	{
		ReleasePlayer();
		ResumeOwnedPause();
	}
	if (!Root)
	{
		Mount(*GetWorld());
	}
	if (Root && bRequestSync)
	{
		Synchronize();
	}
	if (Root && Scene()->State() == EEGSceneState::Board && !GetWorld()->IsPaused())
	{
		if (auto* Front = Root->Active(EGTags::UILayerOverlay); Front && Front->Id() == TEXT("OpeningLoadingOverlay"))
		{
			Front->SetRenderOpacity(FMath::Max(0.f, Front->GetRenderOpacity() - DeltaSeconds * 5.f));
			if (Front->GetRenderOpacity() <= 0.f)
			{
				RemoveSceneOverlay();
			}
		}
		BoardTick(DeltaSeconds);
	}
	else if (Root && (Displayed == EEGSceneState::Loading || Displayed == EEGSceneState::Opening))
	{
		Model<UEGSceneViewModel>()->Sample(DeltaSeconds);
	}
	else if (Root && Displayed == EEGSceneState::Showdown && !GetWorld()->IsPaused())
	{
		Model<UEGCombatFeedbackViewModel>()->Update();
		Model<UEGMatchViewModel>()->Tick();
		if (!Director().Settlement().bEmptyBoard) return;
		BannerAge += DeltaSeconds;
		if (auto* Banner = Root->Active(EGTags::UILayerOverlay); Banner && Banner->Id() == TEXT("EncounterNotice"))
		{
			Banner->SetRenderOpacity(FMath::SmoothStep(0.f, .18f, BannerAge) *
									 (1.f - FMath::SmoothStep(1.6f, 1.85f, BannerAge)));
			if (BannerAge >= 1.85f)
			{
				Model<UEGMatchViewModel>()->DismissNotice();
				Banner->DeactivateWidget();
			}
		}
	}
}

TStatId UEGViewModelSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UEGViewModelSubsystem, STATGROUP_Tickables);
}

AEGChessPlayerController* UEGViewModelSubsystem::Player() const
{
	return Controller.Get();
}
IEGSceneProvider* UEGViewModelSubsystem::Scene() const
{
	return Cast<IEGSceneProvider>(SceneObject.Get());
}
IEGGameAudio* UEGViewModelSubsystem::Audio() const
{
	return Cast<IEGGameAudio>(AudioObject.Get());
}
IEGLivePatchProvider* UEGViewModelSubsystem::Patch() const
{
	return Cast<IEGLivePatchProvider>(PatchObject.Get());
}
