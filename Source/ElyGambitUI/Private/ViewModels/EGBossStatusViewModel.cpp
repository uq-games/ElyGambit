#include "ViewModels/EGCombatViewModels.h"

#include "Abilities/EGBossPhaseComponent.h"
#include "Board/EGChessUnit.h"
#include "Combat/EGBattleSubsystem.h"
#include "EGGameplayTags.h"
#include "GAS/EGAttributeSet.h"
#include "Layout/EGViewModelSubsystem.h"
#include "ViewModels/EGViewText.h"

void UEGBossStatusViewModel::Clear()
{
	Unit.Reset();
	Behavior.Reset();
	UE_MVVM_SET_PROPERTY_VALUE(BossVisible, ESlateVisibility::Collapsed);
	UE_MVVM_SET_PROPERTY_VALUE(BarrierVisible, ESlateVisibility::Collapsed);
	UE_MVVM_SET_PROPERTY_VALUE(BarrierRatio, 0.f);
	UE_MVVM_SET_PROPERTY_VALUE(LifeRatio, 0.f);
	UE_MVVM_SET_PROPERTY_VALUE(Countdown, FText::GetEmpty());
}

void UEGBossStatusViewModel::Read()
{
	const auto& Fight = Session().Battle();
	if (!Fight.Running())
	{
		Clear();
		return;
	}
	if (!Unit.IsValid() || !Behavior.IsValid() || Unit->Round() != Fight.RoundId())
	{
		Clear();
		for (AEGChessUnit* Actor : Fight.Units())
		{
			if (!IsValid(Actor) || Actor->Team() != EEGTeam::Enemies || !Actor->Spec().Definition ||
				Actor->Spec().Definition->Role != EEGUnitRole::Boss)
			{
				continue;
			}
			Unit = Actor;
			Behavior = Actor->FindComponentByClass<UEGBossPhaseComponent>();
			break;
		}
	}
	auto* Boss = Unit.Get();
	auto* Status = Behavior.Get();
	if (!Status || !Boss || !Boss->IsFighting())
	{
		Clear();
		return;
	}
	const auto& Stats = Boss->Attributes();
	const auto* Wall = Status->Life() == EEGBossLife::Barrier ? Status->Wall() : nullptr;
	const auto* ASC = Boss->GetAbilitySystemComponent();
	const TCHAR* State = Wall													  ? TEXT("侵蚀障壁")
						 : Status->Life() == EEGBossLife::First					  ? TEXT("第一阶段")
						 : ASC->HasMatchingGameplayTag(EGTags::StateBossWeakness) ? TEXT("第二阶段  ·  虚弱")
						 : ASC->HasMatchingGameplayTag(EGTags::StateBossEnraged)  ? TEXT("第二阶段  ·  狂暴")
																				  : TEXT("第二阶段");
	UE_MVVM_SET_PROPERTY_VALUE(BossVisible, EGView::Label(true));
	UE_MVVM_SET_PROPERTY_VALUE(Name, Boss->Spec().Definition->DisplayName);
	UE_MVVM_SET_PROPERTY_VALUE(Phase, FText::FromString(State));
	UE_MVVM_SET_PROPERTY_VALUE(
		Health, EGView::Fraction(FMath::CeilToInt(Stats.GetHealth()), FMath::CeilToInt(Stats.GetMaxHealth())));
	UE_MVVM_SET_PROPERTY_VALUE(LifeRatio, EGView::Ratio(Stats.GetHealth(), Stats.GetMaxHealth()));
	UE_MVVM_SET_PROPERTY_VALUE(BarrierVisible, EGView::Label(Wall != nullptr));
	UE_MVVM_SET_PROPERTY_VALUE(BarrierRatio, Wall ? EGView::Ratio(Wall->Health(), Wall->MaxHealth()) : 0.f);
	const FText WallText =
		Wall ? EGView::Fraction(FMath::CeilToInt(Wall->Health()), FMath::CeilToInt(Wall->MaxHealth())) : FText();
	const FText Seconds =
		Wall ? FText::FromString(FString::Printf(TEXT("击破障壁   %.1f 秒"), Wall->Remaining())) : FText();
	UE_MVVM_SET_PROPERTY_VALUE(Barrier, WallText);
	UE_MVVM_SET_PROPERTY_VALUE(Countdown, Seconds);
}
