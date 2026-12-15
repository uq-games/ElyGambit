#include "ViewModels/EGBoardViewModels.h"

#include "EGGameConfigDataAsset.h"
#include "Engine/World.h"
#include "Game/EGChessPlayerController.h"
#include "Layout/EGViewModelSubsystem.h"
#include "Run/EGEconomySubsystem.h"
#include "Run/EGRunDirectorSubsystem.h"
#include "ViewModels/EGViewText.h"

void UEGMatchViewModel::Connect()
{
	Session().Director().OnClockChanged.AddUObject(this, &ThisClass::ClockChanged);
}

void UEGMatchViewModel::Disconnect()
{
	Session().Director().OnClockChanged.RemoveAll(this);
}

void UEGMatchViewModel::Read()
{
	const auto& Flow = Session().Director();
	const auto* Run = Flow.Run();
	if (!Run)
	{
		return;
	}
	const int32 Step = Flow.Stage();
	const auto* Current = Run->Stage(Step);
	if (!Current)
	{
		return;
	}
	const auto Next = Flow.Phase();
	const bool bPrep = Next == EEGRunPhase::Preparation;
	const bool bNew = LatestRun != Flow.RunId() || LatestStage != Step || LatestPhase != Next;
	const bool bDeployed = Session().Economy().Party().Count(EEGLocation::Board) > 0;
	UE_MVVM_SET_PROPERTY_VALUE(bCanFight, bPrep && bDeployed);
	UE_MVVM_SET_PROPERTY_VALUE(bCanRetry, Flow.CanRetryFinal());
	if (!bNew)
	{
		return;
	}
	LatestRun = Flow.RunId();
	LatestStage = Step;
	LatestPhase = Next;
	bMapOpen = false;
	UE_MVVM_SET_PROPERTY_VALUE(MapVisible, ESlateVisibility::Collapsed);
	DismissNotice();
	UE_MVVM_SET_PROPERTY_VALUE(StageName, Current->DisplayName);
	UE_MVVM_SET_PROPERTY_VALUE(StageCount, EGView::Fraction(Step, Run->StageCount));
	UE_MVVM_SET_PROPERTY_VALUE(Corruption, EGView::Number(Flow.Corruption()));
	UE_MVVM_SET_PROPERTY_VALUE(Pressure, EGView::Ratio(Flow.Corruption(), EGGameData::Balance().MaxCorruption));
	UE_MVVM_SET_PROPERTY_VALUE(PreparationVisible, EGView::Group(bPrep));
	UE_MVVM_SET_PROPERTY_VALUE(CombatVisible, EGView::Group(Next == EEGRunPhase::Combat));
	ClockChanged(Flow.Time());

	Stages.Reset();
	FString Preview;
	for (int32 I = 1; I <= Run->StageCount; ++I)
	{
		const auto* Row = Run->Stage(I);
		if (!Row)
		{
			continue;
		}
		FEGStagePreview& Item = Stages.AddDefaulted_GetRef();
		Item.bReached = I <= Flow.Results().Num();
		Item.bCurrent = I == Step;
		Item.Number = I;
		Item.Name = Row->DisplayName;
		const TCHAR* Detail = Row->bOfferRoute								   ? TEXT("终局抉择")
							  : Row->bOfferSignet							   ? TEXT("刻印三选一")
							  : Row->Encounter == EEGEncounterType::Boss	   ? TEXT("决战")
							  : Row->Encounter == EEGEncounterType::Corruption ? TEXT("侵蚀镜像")
																			   : TEXT("常规战斗");
		if (Item.bReached)
		{
			Detail = Flow.Results()[I - 1].bWon ? TEXT("胜利") : TEXT("战败");
		}
		Item.Detail = FText::FromString(Detail);
		if (!Preview.IsEmpty())
		{
			Preview += TEXT("\n\n");
		}
		Preview += FString::Printf(TEXT("%s  %02d    %s    ·    %s"), Item.bCurrent ? TEXT("›") : TEXT(" "), I,
								   *Item.Name.ToString(), Detail);
	}
	UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(Stages);
	UE_MVVM_SET_PROPERTY_VALUE(StagesText, FText::FromString(Preview));
	FText Change, Receipt;
	if (Flow.Results().Num())
	{
		const auto& Result = Flow.Results().Last();
		Change = FText::FromString(FString::Printf(TEXT("%+d"), Result.CorruptionChange));
		Receipt = FText::FromString(FString::Printf(TEXT("第 %d 关%s     崩坏能 +%d     侵蚀度 %s"), Result.Stage,
													Result.bWon ? TEXT("胜利") : TEXT("战败"),
													Result.Gold + Result.TotalBonusGold(), *Change.ToString()));
		if (bPrep)
		{
			Notice(Receipt, 2.5f);
		}
	}
	UE_MVVM_SET_PROPERTY_VALUE(CorruptionChange, Change);
	UE_MVVM_SET_PROPERTY_VALUE(LastResult, Receipt);
}

void UEGMatchViewModel::ClockChanged(const FEGPhaseClockView& View)
{
	const auto Current = Session().Director().Phase();
	if (Current != EEGRunPhase::Preparation && Current != EEGRunPhase::Combat)
	{
		return;
	}
	const FString State = Current == EEGRunPhase::Preparation ? TEXT("备战")
						  : !View.bOvertime					  ? TEXT("战斗")
						  : !View.bHasCountdown
							  ? TEXT("决战")
							  : FString::Printf(TEXT("加时 ×%s"), *FString::SanitizeFloat(View.Speed));
	const int32 Seconds = FMath::CeilToInt(View.Remaining);
	UE_MVVM_SET_PROPERTY_VALUE(Phase, FText::FromString(State));
	UE_MVVM_SET_PROPERTY_VALUE(
		Time, FText::FromString(View.bHasCountdown ? FString::Printf(TEXT("%02d"), Seconds) : TEXT("∞")));
	UE_MVVM_SET_PROPERTY_VALUE(TimeRatio, View.Normalized);
	UE_MVVM_SET_PROPERTY_VALUE(OvertimeVisible, EGView::Label(View.bOvertime || (View.bHasCountdown && Seconds <= 5)));
}

void UEGMatchViewModel::ToggleStages()
{
	bMapOpen = !bMapOpen;
	UE_MVVM_SET_PROPERTY_VALUE(MapVisible, EGView::Group(bMapOpen));
}

void UEGMatchViewModel::Start()
{
	if (!Session().Director().CanTrade() || !Session().Player() || Session().Player()->IsDragging())
	{
		return;
	}
	if (!bCanFight)
	{
		Notice(FText::FromString(TEXT("请先将英桀拖到己方三排")));
	}
	else if (!Session().Director().BeginCombat())
	{
		Notice(FText::FromString(TEXT("请检查阵容和备战席")));
	}
}

void UEGMatchViewModel::Feedback(EEGOrderResult Result)
{
	if (Result == EEGOrderResult::Success)
	{
		DismissNotice();
		return;
	}
	Session().PlayUI(TEXT("Cancel"));
	Notice(EGOrders::Describe(Result));
}

void UEGMatchViewModel::Notice(FText Text, float Duration)
{
	HideAt = Session().GetWorld()->GetTimeSeconds() + Duration;
	UE_MVVM_SET_PROPERTY_VALUE(Message, Text);
	UE_MVVM_SET_PROPERTY_VALUE(MessageVisible, EGView::Label(!Text.IsEmpty()));
}

void UEGMatchViewModel::DismissNotice()
{
	HideAt = 0.;
	UE_MVVM_SET_PROPERTY_VALUE(MessageVisible, ESlateVisibility::Collapsed);
}

void UEGMatchViewModel::Tick()
{
	if (HideAt && Session().GetWorld()->GetTimeSeconds() >= HideAt)
	{
		DismissNotice();
	}
}
