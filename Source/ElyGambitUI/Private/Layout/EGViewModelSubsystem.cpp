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

namespace
{
	FMVVMViewModelContext ContextFor(UClass* Class)
	{
		FMVVMViewModelContext Key;
		Key.ContextClass = Class;
		Key.ContextName = Class->GetFName();
		return Key;
	}
} // namespace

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
	Scene()->SceneChanged().AddUObject(this, &ThisClass::SceneChanged);
	Flow->OnPhaseChanged.AddUObject(this, &ThisClass::PhaseChanged);
	Trade->OnChanged.AddUObject(this, &ThisClass::RecordTrade);
	InstallModels();
	Mount(World);
}

void UEGViewModelSubsystem::InstallModels()
{
	auto* Game = GetWorld()->GetGameInstance()->GetSubsystem<UMVVMGameSubsystem>();
	Registry = Game ? Game->GetViewModelCollection() : nullptr;
	if (!ensure(Registry))
	{
		return;
	}
	const TArray<UClass*> Classes = {
		UEGSceneViewModel::StaticClass(),		   UEGSettingsViewModel::StaticClass(),
		UEGLivePatchViewModel::StaticClass(),	   UEGMatchViewModel::StaticClass(),
		UEGEconomyViewModel::StaticClass(),		   UEGHandViewModel::StaticClass(),
		UEGUnitInspectionViewModel::StaticClass(), UEGBattleStatsViewModel::StaticClass(),
		UEGBossStatusViewModel::StaticClass(),	   UEGStigmataViewModel::StaticClass(),
		UEGResultsViewModel::StaticClass(),		   UEGCombatFeedbackViewModel::StaticClass()};
	for (auto* Class : Classes)
	{
		const auto Key = ContextFor(Class);
		auto* Instance = NewObject<UEGViewModel>(this, Class);
		if (!ensureAlwaysMsgf(Registry->AddViewModelInstance(Key, Instance), TEXT("Duplicate model %s"),
							  *Class->GetName()))
		{
			continue;
		}
		Instances.Add(Instance);
	}
	for (UEGViewModel* Instance : Instances)
	{
		Instance->Connect();
	}
}

UEGViewModel* UEGViewModelSubsystem::ModelByClass(UClass* Class) const
{
	if (!Class || !Registry)
	{
		return nullptr;
	}
	auto* Value = Cast<UEGViewModel>(Registry->FindViewModelInstance(ContextFor(Class)));
	return Value && Value->GetOuter() == this ? Value : nullptr;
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
	Controller = PC;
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
		return;
	}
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
	UIInput = EGGameData::Load<UInputMappingContext>(TEXT("UIInput"));
	if (UIInput)
	{
		if (auto* Input = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
		{
			Input->AddMappingContext(UIInput, 10);
		}
	}

	Root = CreateWidget<UEGRootLayoutWidget>(PC, LayoutClass);
	if (!ensure(Root))
	{
		return;
	}
	Root->AddToPlayerScreen(0);
	bRequestSync = true;
	Synchronize();
}

UClass* UEGViewModelSubsystem::WidgetClass(FName Key) const
{
	const auto* Data = EGGameData::Config();
	const auto* Entry = Data ? Data->Screens.Find(Key) : nullptr;
	return Entry ? Entry->Get() : nullptr;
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
	if (auto* PC = Player())
	{
		PC->OnBack.RemoveAll(this);
		PC->OnInspect.RemoveAll(this);
		PC->OnBoardPress.RemoveAll(this);
		PC->OnDrag.RemoveAll(this);
		PC->ResolveDrop.Unbind();
		if (auto* Match = Model<UEGMatchViewModel>())
		{
			PC->OnFeedback.RemoveAll(Match);
		}
		PC->SetBoardInput(false);
		if (UIInput && PC->GetLocalPlayer())
		{
			if (auto* Input = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
			{
				Input->RemoveMappingContext(UIInput);
			}
		}
	}
	if (Root)
	{
		Root->ResetLayout();
		Root->RemoveFromParent();
	}
	Root = nullptr;
	for (UEGViewModel* Instance : Instances)
	{
		Instance->Disconnect();
	}
	if (Registry)
	{
		for (UEGViewModel* Instance : Instances)
		{
			const auto Key = ContextFor(Instance->GetClass());
			if (Registry->FindViewModelInstance(Key) == Instance)
			{
				Registry->RemoveViewModel(Key);
			}
		}
	}
	Instances.Reset();
	Registry = nullptr;
	UIInput = nullptr;
	Styles.Reset();
	SceneObject.Reset();
	AudioObject.Reset();
	PatchObject.Reset();
	Controller.Reset();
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
	if (!Root && !Controller.IsValid())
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
