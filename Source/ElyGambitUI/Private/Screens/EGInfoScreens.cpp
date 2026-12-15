#include "Screens/EGInfoScreens.h"

#include "CommonTextBlock.h"
#include "Components/DynamicEntryBox.h"
#include "Components/Image.h"
#include "Components/ProgressBar.h"
#include "Components/ScrollBox.h"
#include "Engine/Texture2D.h"
#include "Layout/EGViewModelSubsystem.h"
#include "ViewModels/EGViewText.h"

void UEGUnitInspector::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	auto* Inspection = Session().Model<UEGUnitInspectionViewModel>();
	CloseInfo->OnClicked().AddUObject(&Session(), &UEGViewModelSubsystem::Back);
	Recall->OnClicked().AddUObject(Inspection, &UEGUnitInspectionViewModel::Recall);
	Sell->OnClicked().AddUObject(Inspection, &UEGUnitInspectionViewModel::Sell);
	Buy->OnClicked().AddUObject(Inspection, &UEGUnitInspectionViewModel::Buy);
}

void UEGUnitInspector::NativeOnActivated()
{
	Super::NativeOnActivated();
	Skills->ScrollToStart();
}

void UEGUnitInspector::NativeOnDeactivated()
{
	if (GetWorld() && !Session().IsClosing())
	{
		Session().Model<UEGUnitInspectionViewModel>()->Clear();
	}
	Super::NativeOnDeactivated();
}

void UEGBattleStatsDrawer::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	auto* Stats = Session().Model<UEGBattleStatsViewModel>();
	ShowDamage->OnClicked().AddUObject(Stats, &UEGBattleStatsViewModel::Select, EEGStatistic::Dealt);
	ShowTaken->OnClicked().AddUObject(Stats, &UEGBattleStatsViewModel::Select, EEGStatistic::Received);
	ShowHealing->OnClicked().AddUObject(Stats, &UEGBattleStatsViewModel::Select, EEGStatistic::Healing);
	ShowShield->OnClicked().AddUObject(Stats, &UEGBattleStatsViewModel::Select, EEGStatistic::Shield);
	TeamToggle->OnClicked().AddUObject(Stats, &UEGBattleStatsViewModel::SwitchSide);
	CloseStats->OnClicked().AddUObject(&Session(), &UEGViewModelSubsystem::Back);
}

void UEGBattleStatsDrawer::NativeOnActivated()
{
	Super::NativeOnActivated();
	Session().Model<UEGBattleStatsViewModel>()->Read();
}

void UEGBattleStatsDrawer::SetRanking(const TArray<FEGStatisticRow>& Items)
{
	if (!Leaders)
	{
		return;
	}
	if (Leaders->GetAllEntries().Num() != Items.Num())
	{
		Leaders->Reset();
		for (int32 I = 0; I < Items.Num(); ++I)
		{
			if (!ensure(Leaders->CreateEntry<UEGStatisticEntry>()))
			{
				return;
			}
		}
	}
	for (int32 I = 0; I < Items.Num(); ++I)
	{
		CastChecked<UEGStatisticEntry>(Leaders->GetAllEntries()[I])->Present(Items[I]);
	}
}

void UEGStatisticEntry::Present(const FEGStatisticRow& Row)
{
	Artwork->SetBrushFromTexture(Row.Face);
	Artwork->SetVisibility(EGView::Label(Row.Face != nullptr));
	Rank->SetText(Row.Rank);
	UnitName->SetText(Row.Name);
	Amount->SetText(Row.Value);
	Share->SetText(Row.Share);
	Proportion->SetPercent(Row.Ratio);
}
