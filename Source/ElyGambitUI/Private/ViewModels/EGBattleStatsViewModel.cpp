#include "ViewModels/EGCombatViewModels.h"

#include "Combat/EGBattleSubsystem.h"
#include "Engine/AssetManager.h"
#include "Engine/Texture2D.h"
#include "Layout/EGViewModelSubsystem.h"
#include "Run/EGRunDirectorSubsystem.h"
#include "ViewModels/EGViewText.h"

void UEGBattleStatsViewModel::Reset()
{
	Faces.Reset();
	auto& Catalog = UAssetManager::Get();
	TArray<FPrimaryAssetId> Ids;
	Catalog.GetPrimaryAssetIdList(TEXT("Hero"), Ids);
	for (const auto& Id : Ids)
	{
		if (const auto* Hero = Cast<UEGHeroDataAsset>(Catalog.GetPrimaryAssetPath(Id).ResolveObject()))
		{
			Faces.Add(Hero->HeroTag, Hero->PresentationProfile.Portrait.Get());
		}
	}
	Selected = EEGStatistic::Dealt;
	Side = EEGTeam::Allies;
	Read();
}

void UEGBattleStatsViewModel::Select(EEGStatistic Type)
{
	Selected = Type;
	Read();
}

void UEGBattleStatsViewModel::SwitchSide()
{
	Side = Side == EEGTeam::Allies ? EEGTeam::Enemies : EEGTeam::Allies;
	Read();
}

void UEGBattleStatsViewModel::Read()
{
	const auto& Flow = Session().Director();
	const auto& Results = Flow.Results();
	const bool bLive = Flow.Phase() == EEGRunPhase::Combat;
	const auto* Entries = bLive ? &Session().Battle().Stats() : Results.Num() ? &Results.Last().Totals : nullptr;
	const int32 Stage = bLive ? Flow.Stage() : Results.Num();
	const TCHAR* Title = TEXT("造成伤害");
	float FEGCombatTotals::* Field = &FEGCombatTotals::DamageDealt;
	switch (Selected)
	{
		case EEGStatistic::Received:
			Title = TEXT("承受伤害");
			Field = &FEGCombatTotals::DamageTaken;
			break;
		case EEGStatistic::Healing:
			Title = TEXT("有效治疗");
			Field = &FEGCombatTotals::Healing;
			break;
		case EEGStatistic::Shield:
			Title = TEXT("护盾吸收");
			Field = &FEGCombatTotals::ShieldAbsorbed;
			break;
		default:
			break;
	}
	UE_MVVM_SET_PROPERTY_VALUE(Metric, FText::FromString(Title));
	UE_MVVM_SET_PROPERTY_VALUE(SideLabel,
							   FText::FromString(Side == EEGTeam::Allies ? TEXT("我方  ›") : TEXT("敌方  ›")));
	const FText Context =
		Entries
			? FText::FromString(FString::Printf(TEXT("第 %d 关   ·   %s"), Stage, bLive ? TEXT("实时") : TEXT("结算")))
			: FText::FromString(TEXT("本轮统计"));
	UE_MVVM_SET_PROPERTY_VALUE(Scope, Context);
	TArray<FEGCombatTotals> Scores;
	float Sum = 0.f;
	if (Entries)
	{
		for (const auto& Item : *Entries)
		{
			const auto& Row = Item.Value;
			if (Row.Team != Side)
			{
				continue;
			}
			Scores.Add(Row);
			Sum += Row.*Field;
		}
	}
	Scores.Sort(
		[Field](const FEGCombatTotals& First, const FEGCombatTotals& Second)
		{ return First.*Field != Second.*Field ? First.*Field > Second.*Field : First.RosterId < Second.RosterId; });
	UE_MVVM_SET_PROPERTY_VALUE(EmptyVisible, EGView::Label(Scores.IsEmpty()));
	UE_MVVM_SET_PROPERTY_VALUE(Total, EGView::Number(FMath::RoundToInt(Sum)));

	TArray<FEGStatisticRow> Next;
	FNumberFormattingOptions Percent;
	Percent.SetMaximumFractionalDigits(1);
	bool bChanged = Scores.Num() != Ranking.Num();
	for (const auto& Score : Scores)
	{
		const int32 I = Next.Num();
		auto& Row = Next.AddDefaulted_GetRef();
		Row.Id = Score.RosterId;
		Row.Name = Score.DisplayName;
		Row.Rank = EGView::Number(I + 1);
		Row.Value = EGView::Number(FMath::RoundToInt(Score.*Field));
		Row.Share = FText::AsPercent(EGView::Ratio(Score.*Field, Sum), &Percent);
		Row.Ratio = EGView::Ratio(Score.*Field, Scores[0].*Field);
		Row.Face = Faces.FindRef(Score.UnitTag).Get();
		bChanged |= !Ranking.IsValidIndex(I) || Row.Id != Ranking[I].Id || Row.Ratio != Ranking[I].Ratio ||
					Row.Face != Ranking[I].Face || !Row.Value.EqualTo(Ranking[I].Value) ||
					!Row.Share.EqualTo(Ranking[I].Share);
	}
	if (bChanged)
	{
		Ranking = MoveTemp(Next);
		UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(Ranking);
	}
}
