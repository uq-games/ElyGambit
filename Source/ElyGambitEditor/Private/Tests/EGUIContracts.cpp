#if WITH_DEV_AUTOMATION_TESTS
#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Blueprint/WidgetTree.h"
#include "Components/DynamicEntryBox.h"
#include "Components/CanvasPanel.h"
#include "Components/SizeBox.h"
#include "Components/CanvasPanelSlot.h"
#include "CommonTextBlock.h"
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
	if (const auto* Info = Tree(TEXT("UnitInspector")))
	{
		TestNull(TEXT("No modal close control on lightweight inspection"), Info->FindWidget(TEXT("CloseInfo")));
		for (FName Name : {FName(TEXT("Obsidian")), FName(TEXT("RoleChip")), FName(TEXT("TraitChip")),
						   FName(TEXT("BasicHeader")), FName(TEXT("PassiveHeader")), FName(TEXT("UltimateHeader"))})
		{
			TestNotNull(Name.ToString(), Info->FindWidget(Name));
		}
	}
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGFloatingContract, "ElyGambit.Contract.UI.CombatReadability",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FEGFloatingContract::RunTest(const FString&)
{
	auto* Board = Tree(TEXT("BoardHUD"));
	auto* Numbers = Board ? Board->FindWidget(TEXT("FloatingNumbers")) : nullptr;
	auto* Canvas = Numbers ? Cast<UCanvasPanel>(Numbers->GetParent()) : nullptr;
	auto* Layer = Numbers ? Cast<UCanvasPanelSlot>(Numbers->Slot) : nullptr;
	if (!TestNotNull(TEXT("Floating canvas"), Canvas) || !TestNotNull(TEXT("Floating slot"), Layer))
	{
		return false;
	}
	TestTrue(TEXT("Topmost Z and click-through"), Layer->GetZOrder() >= 100 &&
			 Numbers->GetVisibility() == ESlateVisibility::HitTestInvisible);
	for (auto* Other : Canvas->GetAllChildren())
	{
		if (Other && Other != Numbers)
		{
			TestTrue(Other->GetName() + TEXT(" below numbers"), CastChecked<UCanvasPanelSlot>(Other->Slot)->GetZOrder() < Layer->GetZOrder());
		}
	}
	FEGFloatingValue Value;
	Value.Progress = .14f;
	const float Strike = UEGDamageNumber::PopScale(Value);
	Value.Kind = EEGFeedbackKind::Skill;
	const float Skill = UEGDamageNumber::PopScale(Value);
	Value.bCritical = true;
	const float Gold = UEGDamageNumber::PopScale(Value);
	TestTrue(TEXT("Three distinct overshoot tiers"), Strike < Skill && Skill < Gold && Gold >= 1.55f && Gold <= 1.75f);
	Value.Progress = .44f;
	TestTrue(TEXT("Rebound"), UEGDamageNumber::PopScale(Value) < 1.2f);
	Value.Lane = 1;
	const FVector2D Left = UEGDamageNumber::Travel(Value);
	Value.Lane = 2;
	TestTrue(TEXT("Spread away from adjacent lane"), Left.X < 0. && UEGDamageNumber::Travel(Value).X > 0.);
	return !HasAnyErrors();
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGUnitGaugeReadability, "ElyGambit.Contract.UI.UnitGaugeReadability",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FEGUnitGaugeReadability::RunTest(const FString&)
{
	auto* Template = Tree(TEXT("UnitVitals"));
	if (!TestNotNull(TEXT("UnitVitals tree"), Template)) return false;
	const auto* Box = Cast<USizeBox>(Template->FindWidget(TEXT("Bounds")));
	if (!TestNotNull(TEXT("Meter bounds"), Box)) return false;
	TestTrue(TEXT("Room for the badge and two coloured bands"),
		Box->GetWidthOverride() >= 120.f && Box->GetHeightOverride() >= 48.f);
	auto* Grade = Cast<UCommonTextBlock>(Template->FindWidget(TEXT("Level")));
	if (!TestNotNull(TEXT("Level number"), Grade)) return false;
	const auto* Property = FindFProperty<FClassProperty>(UCommonTextBlock::StaticClass(), TEXT("Style"));
	auto* Style = Property ? Cast<UClass>(Property->GetObjectPropertyValue_InContainer(Grade)) : nullptr;
	const auto* Design = Style ? Cast<UCommonTextStyle>(Style->GetDefaultObject()) : nullptr;
	if (!TestNotNull(TEXT("Dedicated level style"), Design)) return false;
	FSlateFontInfo Font;
	Design->GetFont(Font);
	FLinearColor Colour;
	Design->GetColor(Colour);
	TestTrue(TEXT("Bright, outlined two-digit typeface"),
		Font.FontObject && Font.Size >= 18 && Font.OutlineSettings.OutlineSize >= 1 &&
		Colour.GetLuminance() > .82f && Colour.A > .97f);
	auto Rect = [this, Template, Box](FName Name)
	{
		const auto* Widget = Template->FindWidget(Name);
		const auto* Slot = Widget ? Cast<UCanvasPanelSlot>(Widget->Slot) : nullptr;
		if (!TestNotNull(Name.ToString(), Slot)) return FBox2D(FVector2D::ZeroVector,FVector2D::ZeroVector);
		const auto A = Slot->GetPosition() - Slot->GetAlignment() * Slot->GetSize();
		const auto B = A + Slot->GetSize();
		TestTrue(Name.ToString() + TEXT(" inside vitals canvas"),
			A.X >= 0. && A.Y >= 0. && B.X <= Box->GetWidthOverride() && B.Y <= Box->GetHeightOverride());
		return FBox2D(A, B);
	};
	const auto Friendly = Rect(TEXT("FriendlyLife"));
	const auto Hostile = Rect(TEXT("HostileLife"));
	const auto Mana = Rect(TEXT("Energy"));
	const auto Level = Rect(TEXT("LevelFit"));
	const auto Shield = Rect(TEXT("Protection"));
	TestTrue(TEXT("Same HP bounds, 90 wide and at least 10 high"),
		Friendly == Hostile && Friendly.GetSize().X >= 90. && Friendly.GetSize().Y >= 10.);
	TestTrue(TEXT("Distinct mana band"),
		Mana.Min.Y > Friendly.Max.Y && Mana.GetSize().Y >= 3.);
	TestTrue(TEXT("Shield has independent pixels"),
		Shield.GetSize().Y >= 3. && Shield.Max.Y <= Friendly.Min.Y);
	TestTrue(TEXT("Badge has its own space for two digits"),
		Level.Max.X <= Friendly.Min.X && Level.GetSize().X >= 25. && Level.GetSize().Y >= 26.);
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
			if (Id == TEXT("BoardHUD") || Id == TEXT("ShopDrawer") || Id == TEXT("UnitInspector") ||
				Id == TEXT("BattleStatsDrawer"))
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
