#if WITH_DEV_AUTOMATION_TESTS
#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Blueprint/WidgetTree.h"
#include "Components/DynamicEntryBox.h"
#include "EGGameConfigDataAsset.h"
#include "EGGameplayTags.h"
#include "Layout/EGRootLayoutWidget.h"
#include "Layout/EGScreen.h"
#include "Misc/AutomationTest.h"
#include "Screens/EGBoardScreens.h"
#include "Screens/EGInfoScreens.h"
#include "Screens/EGMenuScreens.h"
#include "Screens/EGRewardScreens.h"
#include "Screens/EGWorldIndicators.h"
#include "View/MVVMViewClass.h"
#include "ViewModels/EGMenuViewModels.h"
#include "Widgets/CommonActivatableWidgetContainer.h"
#include "WidgetBlueprintEditorUtils.h"

namespace
{
	UWidgetBlueprintGeneratedClass* ScreenClass(FName Id)
	{
		const auto* Config = EGGameData::Config();
		if (!Config)
		{
			return nullptr;
		}
		const auto* Path = Config->Screens.Find(Id);
		return Path ? Cast<UWidgetBlueprintGeneratedClass>(Path->LoadSynchronous()) : nullptr;
	}

	UWidgetTree* Tree(FName Id)
	{
		const auto* Page = ScreenClass(Id);
		return Page ? Page->GetWidgetTreeArchetype() : nullptr;
	}
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGDesignerContract, "ElyGambit.Contract.UI.DesignerAndBindings",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FEGDesignerContract::RunTest(const FString&)
{
	const auto* Config = EGGameData::Config();
	if (!TestNotNull(TEXT("Registered UI config"), Config))
	{
		return false;
	}
	const TMap<FName, UClass*> Required = {{TEXT("RootLayout"), UEGRootLayoutWidget::StaticClass()},
										   {TEXT("ActionButton"), UEGActionButton::StaticClass()},
										   {TEXT("MainMenu"), UEGMainMenu::StaticClass()},
										   {TEXT("OpeningLoadingOverlay"), UEGOpeningLoadingOverlay::StaticClass()},
										   {TEXT("CinematicOverlay"), UEGCinematicOverlay::StaticClass()},
										   {TEXT("SettingsModal"), UEGSettingsModal::StaticClass()},
										   {TEXT("PauseMenu"), UEGPauseMenu::StaticClass()},
										   {TEXT("LivePatchModal"), UEGLivePatchModal::StaticClass()},
										   {TEXT("BoardHUD"), UEGBoardHUD::StaticClass()},
										   {TEXT("UnitVitals"), UEGUnitVitals::StaticClass()},
										   {TEXT("DamageNumber"), UEGDamageNumber::StaticClass()},
										   {TEXT("HandCard"), UEGCardEntry::StaticClass()},
										   {TEXT("ShopCard"), UEGCardEntry::StaticClass()},
										   {TEXT("ShopDrawer"), UEGShopDrawer::StaticClass()},
										   {TEXT("DragFeedback"), UEGDragFeedback::StaticClass()},
										   {TEXT("UnitInspector"), UEGUnitInspector::StaticClass()},
										   {TEXT("EncounterNotice"), UEGEncounterNotice::StaticClass()},
										   {TEXT("BattleStatsDrawer"), UEGBattleStatsDrawer::StaticClass()},
										   {TEXT("StatisticEntry"), UEGStatisticEntry::StaticClass()},
										   {TEXT("SignetCard"), UEGSignetCard::StaticClass()},
										   {TEXT("SignetShortcut"), UEGSignetShortcut::StaticClass()},
										   {TEXT("StigmataChoiceModal"), UEGRewardChoice::StaticClass()},
										   {TEXT("EndgameRouteModal"), UEGRewardChoice::StaticClass()},
										   {TEXT("FailureModal"), UEGRunResult::StaticClass()},
										   {TEXT("VictoryModal"), UEGRunResult::StaticClass()}};
	for (const auto& Entry : Required)
	{
		auto* BP = ScreenClass(Entry.Key);
		TestTrue(Entry.Key.ToString() + TEXT(" has its native parent"), BP && BP->IsChildOf(Entry.Value));
	}

	TSet<UClass*> Unique;
	int32 Bound = 0;
	for (const auto& Entry : Config->Screens)
	{
		const FString Id = Entry.Key.ToString();
		auto* BP = ScreenClass(Entry.Key);
		if (!TestNotNull(Id + TEXT(" is a compiled WBP"), BP))
		{
			continue;
		}
		TestFalse(Id + TEXT(" registered twice"), Unique.Contains(BP));
		Unique.Add(BP);
		TestFalse(Id + TEXT(" is concrete"), BP->HasAnyClassFlags(CLASS_Abstract | CLASS_NewerVersionExists));
		auto* Designer = BP->GetWidgetTreeArchetype();
		if (!TestNotNull(Id + TEXT(" has a widget tree"), Designer))
		{
			continue;
		}
		TestNotNull(Id + TEXT(" has a root"), Designer->RootWidget.Get());
		for (TFieldIterator<FObjectPropertyBase> It(BP); It; ++It)
		{
			bool bOptional = false;
			if (!FWidgetBlueprintEditorUtils::IsBindWidgetProperty(*It, bOptional))
			{
				continue;
			}
			const auto* Child = Designer->FindWidget(It->GetFName());
			if (bOptional && !Child)
			{
				continue;
			}
			++Bound;
			TestTrue(Id + TEXT(".") + It->GetName(), Child && Child->IsA(It->PropertyClass));
		}
	}
	TestTrue(TEXT("Reflection exposes native designer bindings"), Bound > 0);
	AddInfo(FString::Printf(TEXT("Designer widgets %d, required native bindings %d"), Unique.Num(), Bound));

	auto EntryIs = [&](FName Page, FName List, FName Expected)
	{
		auto* Designer = Tree(Page);
		auto* Widget = Designer ? Cast<UDynamicEntryBox>(Designer->FindWidget(List)) : nullptr;
		auto* Type = ScreenClass(Expected);
		TestTrue(Page.ToString() + TEXT(".") + List.ToString(),
				 Widget && Type && Widget->GetEntryWidgetClass().Get() == Type);
	};
	EntryIs(TEXT("BoardHUD"), TEXT("HandCards"), TEXT("HandCard"));
	EntryIs(TEXT("BoardHUD"), TEXT("Vitals"), TEXT("UnitVitals"));
	EntryIs(TEXT("BoardHUD"), TEXT("FloatingNumbers"), TEXT("DamageNumber"));
	EntryIs(TEXT("BoardHUD"), TEXT("SignetIcons"), TEXT("SignetShortcut"));
	EntryIs(TEXT("ShopDrawer"), TEXT("ShopCards"), TEXT("ShopCard"));
	EntryIs(TEXT("BattleStatsDrawer"), TEXT("Leaders"), TEXT("StatisticEntry"));
	EntryIs(TEXT("StigmataChoiceModal"), TEXT("Options"), TEXT("SignetCard"));
	EntryIs(TEXT("EndgameRouteModal"), TEXT("Options"), TEXT("SignetCard"));
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGScreenLayerContract, "ElyGambit.Contract.UI.ActivationAndInput",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FEGScreenLayerContract::RunTest(const FString&)
{
	auto* Root = Tree(TEXT("RootLayout"));
	if (!TestNotNull(TEXT("Root layout"), Root))
	{
		return false;
	}
	TArray<UWidget*> Controls;
	Root->GetAllWidgets(Controls);
	int32 StackCount = 0;
	for (const auto* Control : Controls)
	{
		StackCount += Control->IsA<UCommonActivatableWidgetStack>();
	}
	TestEqual(TEXT("Four independent CommonUI stacks"), StackCount, 4);
	for (const FName Id : {TEXT("Game"), TEXT("GameMenu"), TEXT("Modal"), TEXT("Overlay")})
	{
		TestNotNull(Id.ToString(), Cast<UCommonActivatableWidgetStack>(Root->FindWidget(Id)));
	}

	auto VerifyLayer = [this](FGameplayTag Layer, std::initializer_list<FName> Widgets)
	{
		for (const FName Id : Widgets)
		{
			auto* BP = ScreenClass(Id);
			const auto* Screen = BP ? Cast<UEGScreen>(BP->GetDefaultObject()) : nullptr;
			if (!TestNotNull(Id.ToString() + TEXT(" is activatable"), Screen))
			{
				continue;
			}
			TestTrue(Id.ToString() + TEXT(" stack"), Screen->Layer() == Layer);
			if (Layer == EGTags::UILayerModal)
			{
				TestFalse(Id.ToString() + TEXT(" blocks board input"), Screen->AllowsBoardInput());
			}
			if (Layer == EGTags::UILayerOverlay)
			{
				TestFalse(Id.ToString() + TEXT(" leaves input to underlying page"),
						  Screen->GetDesiredInputConfig().IsSet());
			}
			if (Id == TEXT("StigmataChoiceModal") || Id == TEXT("EndgameRouteModal") || Id == TEXT("VictoryModal") ||
				Id == TEXT("FailureModal"))
			{
				TestFalse(Id.ToString() + TEXT(" cannot abandon a transaction"), Screen->CanDismiss());
			}
			if (Id == TEXT("BoardHUD") || Id == TEXT("ShopDrawer"))
			{
				TestTrue(Id.ToString() + TEXT(" permits placement"), Screen->AllowsBoardInput());
			}
		}
	};
	VerifyLayer(EGTags::UILayerGame, {TEXT("BoardHUD")});
	VerifyLayer(EGTags::UILayerGameMenu,
				{TEXT("MainMenu"), TEXT("ShopDrawer"), TEXT("UnitInspector"), TEXT("BattleStatsDrawer")});
	VerifyLayer(EGTags::UILayerModal,
				{TEXT("PauseMenu"), TEXT("SettingsModal"), TEXT("LivePatchModal"), TEXT("StigmataChoiceModal"),
				 TEXT("EndgameRouteModal"), TEXT("FailureModal"), TEXT("VictoryModal")});
	VerifyLayer(EGTags::UILayerOverlay, {TEXT("OpeningLoadingOverlay"), TEXT("CinematicOverlay"),
										 TEXT("EncounterNotice"), TEXT("DragFeedback")});
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGViewBindingContract, "ElyGambit.Contract.UI.CompiledViewModels",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FEGViewBindingContract::RunTest(const FString&)
{
	int32 BindingCount = 0;
	auto CheckModel = [&](FName Page, std::initializer_list<UClass*> Models)
	{
		auto* BP = ScreenClass(Page);
		auto* View = BP ? BP->GetExtension<UMVVMViewClass>() : nullptr;
		if (!TestNotNull(Page.ToString() + TEXT(" contains a compiled view"), View))
		{
			return;
		}
		const int32 Count = View->GetBindings().Num();
		BindingCount += Count;
		TestTrue(Page.ToString() + TEXT(" has compiled bindings"), Count > 0);
		for (const auto* Class : Models)
		{
			const auto* Source = View->GetSources().FindByPredicate(
				[&](const auto& Candidate) { return Candidate.IsViewModel() && Candidate.GetSourceClass() == Class; });
			TestTrue(Page.ToString() + TEXT(" uses ") + Class->GetName(),
					 Source && Class->IsChildOf(UMVVMViewModelBase::StaticClass()));
		}
	};
	CheckModel(TEXT("BoardHUD"), {UEGMatchViewModel::StaticClass(), UEGEconomyViewModel::StaticClass(),
								  UEGHandViewModel::StaticClass(), UEGStigmataViewModel::StaticClass(),
								  UEGBossStatusViewModel::StaticClass(), UEGCombatFeedbackViewModel::StaticClass()});
	CheckModel(TEXT("ShopDrawer"), {UEGEconomyViewModel::StaticClass(), UEGHandViewModel::StaticClass()});
	CheckModel(TEXT("UnitInspector"), {UEGUnitInspectionViewModel::StaticClass()});
	CheckModel(TEXT("BattleStatsDrawer"), {UEGBattleStatsViewModel::StaticClass()});
	CheckModel(TEXT("EncounterNotice"), {UEGMatchViewModel::StaticClass()});
	CheckModel(TEXT("DragFeedback"), {UEGHandViewModel::StaticClass()});
	CheckModel(TEXT("SettingsModal"), {UEGSettingsViewModel::StaticClass(), UEGLivePatchViewModel::StaticClass()});
	CheckModel(TEXT("LivePatchModal"), {UEGLivePatchViewModel::StaticClass()});
	for (FName Name : {TEXT("MainMenu"), TEXT("OpeningLoadingOverlay"), TEXT("CinematicOverlay")})
	{
		CheckModel(Name, {UEGSceneViewModel::StaticClass()});
	}
	for (FName Name : {TEXT("StigmataChoiceModal"), TEXT("EndgameRouteModal")})
	{
		CheckModel(Name, {UEGStigmataViewModel::StaticClass(), UEGMatchViewModel::StaticClass()});
	}
	for (FName Name : {TEXT("VictoryModal"), TEXT("FailureModal")})
	{
		CheckModel(Name, {UEGResultsViewModel::StaticClass()});
	}
	AddInfo(FString::Printf(TEXT("Compiled bindings %d"), BindingCount));
	return !HasAnyErrors();
}
#endif
