#include "ViewModels/EGBoardViewModels.h"

#include "EGGameConfigDataAsset.h"
#include "EGHeroDataAsset.h"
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
	UE_MVVM_SET_PROPERTY_VALUE(bCanFight, bPrep && !Flow.IsCombatQueued());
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
	// Keep the tray available for read-only card previews during combat.
	UE_MVVM_SET_PROPERTY_VALUE(PreparationVisible, EGView::Group(bPrep || Next == EEGRunPhase::Combat));
	UE_MVVM_SET_PROPERTY_VALUE(bTradeEnabled, bPrep || Next == EEGRunPhase::Combat);
	UE_MVVM_SET_PROPERTY_VALUE(BattleLabel, FText::FromString(bPrep ? TEXT("开战") : TEXT("战斗中")));
	UE_MVVM_SET_PROPERTY_VALUE(CombatVisible, EGView::Group(Next == EEGRunPhase::Combat));
	if (Next == EEGRunPhase::Settlement)
	{
		UE_MVVM_SET_PROPERTY_VALUE(OvertimeVisible, ESlateVisibility::Hidden);
		UE_MVVM_SET_PROPERTY_VALUE(Phase, FText::FromString(Flow.Settlement().bWon ? TEXT("本轮胜利") : TEXT("本轮战败")));
		UE_MVVM_SET_PROPERTY_VALUE(Time, FText::GetEmpty());
		UE_MVVM_SET_PROPERTY_VALUE(TimeRatio, 1.f);
	}
	else
	{
		ClockChanged(Flow.Time());
	}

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
		Preview += FString::Printf(TEXT("%s  %02d    %s　%s"), Item.bCurrent ? TEXT("›") : TEXT(" "), I,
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
	const FString State = Current == EEGRunPhase::Preparation ? TEXT("准备阶段")
						  : !View.bOvertime					  ? TEXT("战斗阶段")
						  : !View.bHasCountdown
							  ? TEXT("决战")
							  : FString::Printf(TEXT("加时 ×%s"), *FString::SanitizeFloat(View.Speed));
	const int32 Seconds = FMath::CeilToInt(View.Remaining);
	UE_MVVM_SET_PROPERTY_VALUE(Phase, FText::FromString(State));
	UE_MVVM_SET_PROPERTY_VALUE(
		Time, FText::FromString(View.bHasCountdown ? FString::Printf(TEXT("%d"), Seconds) : TEXT("∞")));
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
	if (!Session().Director().CanEditBoard() || !Session().Player() || Session().Player()->IsDragging())
	{
		return;
	}
	if (!Session().Director().BeginCombat())
	{
		Notice(FText::FromString(TEXT("请检查阵容和手牌")));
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
	if (Result == EEGOrderResult::WrongPhase && Session().Director().Phase() == EEGRunPhase::Combat)
	{
		Notice(FText::FromString(TEXT("战斗中无法布阵，卡牌已保留在手牌")));
		return;
	}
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
	const auto& Flow = Session().Director();
	if (Flow.Phase() == EEGRunPhase::Settlement && Session().Scene())
	{
		const auto& Balance = EGGameData::Balance();
		const float Age = Session().Scene()->SettlementImpactAge();
		const int32 Delta = Flow.ProjectedCorruption() - Flow.Corruption();
		const int32 Value = Flow.Corruption() + FMath::RoundToInt(Delta * FMath::SmoothStep(0.f, .31f, Age));
		UE_MVVM_SET_PROPERTY_VALUE(TimeRatio, FMath::Clamp(1.f - Flow.SettlementElapsed() /
														 Balance.TotalSettlementSeconds(), 0.f, 1.f));
		if (Age >= 0.f && Time.IsEmpty() && Delta != 0)
		{
			UE_MVVM_SET_PROPERTY_VALUE(Time, FText::FromString(FString::Printf(TEXT("%+d"), Delta)));
		}
		const float Shown = EGView::Ratio(Value, Balance.MaxCorruption);
		if (Pressure != Shown)
		{
			UE_MVVM_SET_PROPERTY_VALUE(Pressure, Shown);
			UE_MVVM_SET_PROPERTY_VALUE(Corruption, EGView::Number(Value));
		}
	}
	if (Flow.IsCombatQueued() && bTradeEnabled)
	{
		UE_MVVM_SET_PROPERTY_VALUE(bCanFight, false);
		UE_MVVM_SET_PROPERTY_VALUE(bTradeEnabled, false);
		UE_MVVM_SET_PROPERTY_VALUE(BattleLabel, FText::FromString(TEXT("备战中")));
		UE_MVVM_SET_PROPERTY_VALUE(Phase, FText::FromString(TEXT("正在准备战斗")));
	}
	if (Flow.Phase() == EEGRunPhase::Preparation || Flow.Phase() == EEGRunPhase::Combat)
	{
		UE_MVVM_SET_PROPERTY_VALUE(TimeRatio, Flow.Time().Normalized);
	}
	if (HideAt && Session().GetWorld()->GetTimeSeconds() >= HideAt)
	{
		DismissNotice();
	}
}


FEGPressureView UEGMatchViewModel::DescribePressure(int32 Requested) const
{
	FEGPressureView Out;
	const auto& Flow = Session().Director();
	const auto* Run = Flow.Run();
	const auto* Row = Run ? Run->Stage(Flow.Stage()) : nullptr;
	const auto* Formation = Run ? Run->Formation(Flow.Stage()) : nullptr;
	const auto& B = EGGameData::Balance();
	const auto& Levels = B.CorruptionTiers;
	const int32 Value = Flow.Corruption();
	const int32 Current = B.CorruptionTierIndex(Value);
	if (!Row || !Formation || !Levels.IsValidIndex(Current)) return Out;

	// Keep the measured position independent of the point the player is inspecting.
	const auto End = [&](int32 I) { return Levels.IsValidIndex(I + 1) ? Levels[I + 1].StartAt : B.MaxCorruption; };
	const int32 From = Levels[Current].StartAt;
	const float Progress = float(Value - From) / FMath::Max(1, End(Current) - From);
	Out.Fill = (Current + FMath::Clamp(Progress, 0.f, 1.f)) / Levels.Num();
	Out.Active = Current;
	Out.Selection = Levels.IsValidIndex(Requested) ? Requested : Current;
	const auto& Tier = Levels[Out.Selection];
	const bool bLive = Current == Out.Selection;
	const int32 Inspect = bLive ? Value : Tier.StartAt;
	const bool bReinforced = B.HasReinforcements(Inspect);
	const bool bRetreat = Inspect < B.LowCorruption;
	const bool bBoss = Row->Encounter == EEGEncounterType::Boss;
	const int32 Change = Row->CorruptionDelta;
	Out.Title = FText::FromString(FString::Printf(TEXT("%s  ·  %s"), bLive ? TEXT("当前") : TEXT("预览"),
												  *Tier.Label.ToString()));
	Out.Outcome = FText::FromString(bBoss ? TEXT("终局决战") :
		FString::Printf(TEXT("本轮   胜 -%d    败 +%d"), FMath::Min(Value, Change), FMath::Min(B.MaxCorruption - Value, Change)));
	Out.Modifiers = FIntVector(Tier.AttackPct, Tier.DefensePct, Tier.HealthPct);
	auto Name = [Run](EEGEncounterPawn Kind)
	{
		auto* Asset = Run->Enemies.FindRef(Kind).Get();
		return Asset ? Asset->DisplayName.ToString() : FString();
	};
	FString Army;
	if (bBoss)
	{
		Army = TEXT("终局  ·  侵蚀之律者独自出战，生命另计阶段倍率");
	}
	else if (bRetreat && Formation->Enemies.IsValidIndex(Formation->RemoveIndex))
	{
		Army = FString::Printf(TEXT("撤退    %s  ×1"), *Name(Formation->Enemies[Formation->RemoveIndex].Pawn));
	}
	else if (bReinforced)
	{
		Army = FString::Printf(TEXT("增援    %s  ×1"), *Name(Formation->Extra.Pawn));
	}
	else
	{
		Army = FString::Printf(TEXT("敌阵    常规编队    ·    %d 名敌人"), Formation->Enemies.Num());
	}
	if (Formation->Enemies.ContainsByPredicate([](const auto& P) { return P.Pawn == EEGEncounterPawn::Copy; }))
	{
		Army += FString::Printf(TEXT("    镜像等级 +%d"), Row->CopyExtraLevel + B.CopyBonus(Inspect));
	}
	Out.Army = FText::FromString(Army);
	const int32 Chance = B.PollutionChance(Inspect);
	Out.Shop = FText::FromString(Chance > 0 ?
		FString::Printf(TEXT("污染    每次刷新 %d%% 概率出现 1 张侵蚀之律者"), Chance) :
		FString::Printf(TEXT("商店    正常    ·    %d 点起刷新有概率受污染"), B.HighCorruption + 1));
	FString Tip;
	if (!bLive)
	{
		Tip = FString::Printf(TEXT("%d – %d 点    ·    再次点击返回当前档"), Tier.StartAt, End(Out.Selection) - 1);
	}
	else if (Levels.IsValidIndex(Current + 1))
	{
		Tip = FString::Printf(TEXT("再增 %d 点进入%s    ·    点击节点查看详情"), End(Current) - Value,
							   *Levels[Current + 1].Label.ToString());
	}
	else
	{
		Tip = FString::Printf(TEXT("达到 %d 点将失败    ·    点击节点查看详情"), B.MaxCorruption);
	}
	Out.Note = FText::FromString(Tip);
	return Out;
}
