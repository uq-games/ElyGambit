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
	Recall->OnClicked().AddUObject(Inspection, &UEGUnitInspectionViewModel::Recall);
	Sell->OnClicked().AddUObject(Inspection, &UEGUnitInspectionViewModel::Sell);
	Buy->OnClicked().AddUObject(Inspection, &UEGUnitInspectionViewModel::Buy);
}

void UEGUnitInspector::NativeOnActivated()
{
	Super::NativeOnActivated();
	ResetScroll();
}

void UEGUnitInspector::ResetScroll()
{
	Skills->ScrollToStart();
	// The MVVM binding swaps only the resource. Crop the artwork in UV space to keep a 5:7 portrait undistorted.
	auto Frame = HeroFace->GetBrush();
	// Start below the baked crest so tall ears and headdresses do not push the eyes into the lower fade.
	constexpr double Top = .18;
	Frame.SetUVRegion(FBox2D(FVector2D(0., Top), FVector2D(1., Top + 251. / (402. * 1.4))));
	HeroFace->SetBrush(Frame);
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
