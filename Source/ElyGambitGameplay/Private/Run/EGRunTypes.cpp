#include "Run/EGRunTypes.h"
#include "Algo/Count.h"

bool FEGUnitRecord::IsAwakened() const
{
	const auto* Row = Hero() ? Hero()->FindStats() : nullptr;
	return Row && Copies >= Row->AwakeningCardCount;
}

bool FEGUnitRecord::Contains(FIntPoint Address) const
{
	if (!IsDeployed() || !Hero())
	{
		return false;
	}
	const FIntPoint Half = Hero()->PlacementFootprint / 2;
	return (FMath::Abs(Address.X - Cell.X) <= Half.X && FMath::Abs(Address.Y - Cell.Y) <= Half.Y) ||
		   Devices.Contains(Address);
}

const FEGUnitRecord* FEGPartySnapshot::Find(FGuid Id) const
{
	return Records.FindByPredicate([Id](const auto& R) { return R.Id == Id; });
}

FEGUnitRecord* FEGPartySnapshot::Find(FGuid Id)
{
	return Records.FindByPredicate([Id](const auto& R) { return R.Id == Id; });
}

FEGUnitRecord* FEGPartySnapshot::FindAt(FIntPoint Address)
{
	return Records.FindByPredicate([Address](const auto& R) { return R.Contains(Address); });
}

UEGCardDataAsset* FEGPartySnapshot::Resolve(UEGCardDataAsset* Base) const
{
	if (Base)
	{
		if (const auto* Upgraded = Unlocked.Find(Base->CardTag))
		{
			return Upgraded->Get();
		}
	}
	return Base;
}

int32 FEGPartySnapshot::Count(EEGLocation Location) const
{
	return Algo::CountIf(Records, [Location](const auto& R) { return R.Location == Location; });
}

FGameplayTagContainer FEGPartySnapshot::Tags(bool bDeployedOnly) const
{
	FGameplayTagContainer Tags;
	for (const auto& R : Records)
	{
		if (bDeployedOnly && !R.IsDeployed())
		{
			continue;
		}
		if (R.BaseCard && R.BaseCard->HeroAsset)
		{
			Tags.AddTag(R.BaseCard->HeroAsset->HeroTag);
		}
		if (R.Hero())
		{
			Tags.AddTag(R.Hero()->HeroTag);
		}
	}
	return Tags;
}

bool FEGUnitSpec::IsValid() const
{
	return Id.IsValid() && ::IsValid(Definition) && Definition->FindStats() && Level > 0 && Stats.MaxHealth > 0.f &&
		   FMath::IsFinite(Stats.MaxHealth) && FMath::IsFinite(Stats.AttackPower) && Stats.AttackPower >= 0.f &&
		   FMath::IsFinite(Stats.AttackSpeed) && Stats.AttackSpeed >= 0.f;
}

int32 FEGRoundReceipt::TotalBonusGold() const
{
	int64 Total = 0;
	for (const auto& Item : BonusGold)
	{
		if (Item.Key.IsNone() || Item.Value <= 0)
		{
			return INDEX_NONE;
		}
		Total += Item.Value;
		if (Total > MAX_int32)
		{
			return INDEX_NONE;
		}
	}
	return int32(Total);
}

FText EGOrders::Describe(EEGOrderResult Reason)
{
	switch (Reason)
	{
		case EEGOrderResult::Success:
			return FText::GetEmpty();
		case EEGOrderResult::Busy:
			return NSLOCTEXT("EGOrders", "Busy", "正在结算，请稍候");
		case EEGOrderResult::WrongPhase:
			return NSLOCTEXT("EGOrders", "Preparation", "准备阶段才能调整阵容");
		case EEGOrderResult::Stale:
			return NSLOCTEXT("EGOrders", "Changed", "阵容或商店已更新，请重新选择");
		case EEGOrderResult::InsufficientGold:
			return NSLOCTEXT("EGOrders", "Cost", "崩坏能不足");
		case EEGOrderResult::HandFull:
			return NSLOCTEXT("EGOrders", "Hand", "备战席已满，可直接拖到棋盘");
		case EEGOrderResult::PopulationFull:
			return NSLOCTEXT("EGOrders", "Cap", "上阵人数已满");
		case EEGOrderResult::InvalidCell:
			return NSLOCTEXT("EGOrders", "Zone", "只能部署在己方区域");
		case EEGOrderResult::Occupied:
			return NSLOCTEXT("EGOrders", "Occupied", "落点已被占用");
		case EEGOrderResult::Mismatched:
			return NSLOCTEXT("EGOrders", "Merge", "只有同名卡牌可以合成");
		case EEGOrderResult::Contaminated:
			return NSLOCTEXT("EGOrders", "Contaminated", "牌库污染，无法购买");
		case EEGOrderResult::Protected:
			return NSLOCTEXT("EGOrders", "Protected", "初始英桀不可出售");
		default:
			return NSLOCTEXT("EGOrders", "Missing", "当前操作不可用");
	}
}
