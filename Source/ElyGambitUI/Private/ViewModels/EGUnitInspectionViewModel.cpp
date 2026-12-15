#include "ViewModels/EGCombatViewModels.h"

#include "Board/EGChessUnit.h"
#include "EGGameConfigDataAsset.h"
#include "Engine/Texture2D.h"
#include "GAS/EGAttributeSet.h"
#include "Layout/EGViewModelSubsystem.h"
#include "Run/EGEconomySubsystem.h"
#include "Run/EGRunDirectorSubsystem.h"
#include "ViewModels/EGBoardViewModels.h"
#include "ViewModels/EGViewText.h"

namespace
{
	FString EscapeMarkup(const FText& Text)
	{
		return Text.ToString()
			.Replace(TEXT("&"), TEXT("&amp;"))
			.Replace(TEXT("<"), TEXT("&lt;"))
			.Replace(TEXT(">"), TEXT("&gt;"));
	}

	FText DescribeSkills(const FEGUnitInfo& Info)
	{
		FString Lines;
		auto Append = [&](const TCHAR* Type, const FEGSkillDescription& Ability)
		{
			if (Ability.Title.IsEmpty() && Ability.Description.IsEmpty())
			{
				return;
			}
			if (!Lines.IsEmpty())
			{
				Lines += TEXT("\n\n");
			}
			Lines += FString::Printf(TEXT("<Skill>%s   ·   %s</>\n%s"), Type, *EscapeMarkup(Ability.Title),
									 *EscapeMarkup(Ability.Description));
		};
		Append(TEXT("普攻"), Info.Attack);
		Append(TEXT("被动"), Info.Passive);
		Append(TEXT("必杀"), Info.Ultimate);
		if (Lines.IsEmpty())
		{
			Lines = EscapeMarkup(Info.Summary);
		}
		return FText::FromString(Lines);
	}
} // namespace

bool UEGUnitInspectionViewModel::Inspect(AEGChessUnit* Target)
{
	if (!IsValid(Target) || Target->IsHidden() || !Target->Spec().Definition)
	{
		return false;
	}
	Clear();
	Unit = Target;
	bObservedActor = true;
	const auto& Spec = Target->Spec();
	ObservedId = Spec.Id;
	const bool bOwnPiece = Spec.Team == EEGTeam::Allies && Spec.Part == INDEX_NONE && !Spec.OwnerId.IsValid();
	Selection = Session().Economy().NewOrder(EEGOrder::Move, bOwnPiece ? Spec.Id : FGuid());
	Commands(bOwnPiece ? Session().Economy().Party().Find(Spec.Id) : nullptr);
	if (!Describe(*Spec.Definition, Spec.Level, Spec.bAwakened, Spec.Stats,
				  Spec.Definition->PresentationProfile.Portrait.Get(), Spec.bEliteCopy))
	{
		return false;
	}
	return Refresh();
}

bool UEGUnitInspectionViewModel::Inspect(const FEGOrder& Card)
{
	auto& Trade = Session().Economy();
	if (Card.Revision != Trade.Revision())
	{
		return false;
	}
	const auto* Record = Trade.Party().Find(Card.Unit);
	const auto* DA = Record									 ? Record->Card.Get()
					 : Card.Action == EEGOrder::BuyAndDeploy ? Trade.ShopCard(Card.Slot)
															 : nullptr;
	if (!DA || !DA->HeroAsset)
	{
		return false;
	}
	Clear();
	Selection = Card;
	ObservedId = Card.Unit;
	Commands(Record);
	const int32 Rank = Record ? Record->Level : Trade.Party().LevelFloor;
	auto Values = DA->HeroAsset->EvaluateStats(Rank);
	if (Record)
	{
		Values.AttackPower += Record->PermanentAttack;
		Values.MaxHealth += Record->PermanentHealth;
	}
	else
	{
		UE_MVVM_SET_PROPERTY_VALUE(BuyLabel, FText::FromString(FString::Printf(TEXT("购买   %d"), DA->Cost)));
	}
	return Describe(*DA->HeroAsset, Rank, Record && Record->IsAwakened(), Values, DA->CardArtwork.Get(), false);
}

void UEGUnitInspectionViewModel::Clear()
{
	Unit.Reset();
	ObservedId.Invalidate();
	bObservedActor = false;
	Selection = {};
	UE_MVVM_SET_PROPERTY_VALUE(Portrait, TObjectPtr<UTexture2D>());
}

void UEGUnitInspectionViewModel::Commands(const FEGUnitRecord* Record)
{
	auto& Trade = Session().Economy();
	const bool bPrep = Session().Director().CanTrade();
	const bool bSelling = bPrep && Record;
	const bool bRecall = bSelling && Record->IsDeployed();
	const bool bShop = bPrep && Selection.Action == EEGOrder::BuyAndDeploy;
	auto Allowed = [&](EEGOrder Type)
	{
		FEGOrder Query = Selection;
		Query.Action = Type;
		return Trade.Preview(Query) == EEGOrderResult::Success;
	};
	UE_MVVM_SET_PROPERTY_VALUE(RecallVisible, EGView::Action(bRecall));
	UE_MVVM_SET_PROPERTY_VALUE(SellVisible, EGView::Action(bSelling));
	UE_MVVM_SET_PROPERTY_VALUE(BuyVisible, EGView::Action(bShop));
	UE_MVVM_SET_PROPERTY_VALUE(bCanRecall, bRecall && Allowed(EEGOrder::Withdraw));
	UE_MVVM_SET_PROPERTY_VALUE(bCanSell, bSelling && Allowed(EEGOrder::Sell));
	UE_MVVM_SET_PROPERTY_VALUE(bCanBuy, bShop && Allowed(EEGOrder::Buy));
	const FText Sale = Trade.Protected(Selection.Unit)
						   ? FText::FromString(TEXT("初始英桀"))
						   : FText::FromString(FString::Printf(TEXT("出售  +%d"), Trade.SaleValue(Selection.Unit)));
	UE_MVVM_SET_PROPERTY_VALUE(SellLabel, Sale);
}

bool UEGUnitInspectionViewModel::Describe(const UEGHeroDataAsset& Hero, int32 Rank, bool bAwake,
										  const FEGStatBlock& Values, UTexture2D* Artwork, bool bElite)
{
	const auto* Stats = Hero.FindStats();
	if (!Stats)
	{
		return false;
	}
	const auto& Info = Hero.Info;
	UE_MVVM_SET_PROPERTY_VALUE(Name, Hero.DisplayName);
	UE_MVVM_SET_PROPERTY_VALUE(Role, Info.Roles);
	UE_MVVM_SET_PROPERTY_VALUE(Overview, Info.Summary);
	UE_MVVM_SET_PROPERTY_VALUE(Portrait, TObjectPtr<UTexture2D>(Artwork));
	UE_MVVM_SET_PROPERTY_VALUE(PortraitVisible, EGView::Label(Artwork != nullptr));
	const auto Tier = FText::FromString(FString::Printf(
		TEXT("Lv.%d%s%s"), Rank, bElite ? TEXT("  ·  侵蚀镜像") : TEXT(""), bAwake ? TEXT("  ·  已觉醒") : TEXT("")));
	UE_MVVM_SET_PROPERTY_VALUE(Level, Tier);
	UE_MVVM_SET_PROPERTY_VALUE(AbilityText, DescribeSkills(Info));
	const float Initial = Hero.Role == EEGUnitRole::Hero ? EGGameData::Balance().InitialHeroMana * Values.MaxMana : 0.f;
	UE_MVVM_SET_PROPERTY_VALUE(
		Health, EGView::Fraction(FMath::RoundToInt(Values.MaxHealth), FMath::RoundToInt(Values.MaxHealth)));
	UE_MVVM_SET_PROPERTY_VALUE(HealthRatio, 1.f);
	UE_MVVM_SET_PROPERTY_VALUE(Mana, EGView::Fraction(FMath::RoundToInt(Initial), FMath::RoundToInt(Values.MaxMana)));
	UE_MVVM_SET_PROPERTY_VALUE(ManaRatio, EGView::Ratio(Initial, Values.MaxMana));
	UE_MVVM_SET_PROPERTY_VALUE(Attack, EGView::Number(FMath::RoundToInt(Values.AttackPower)));
	UE_MVVM_SET_PROPERTY_VALUE(Defense, EGView::Number(FMath::RoundToInt(Values.Defense)));
	UE_MVVM_SET_PROPERTY_VALUE(Speed, FText::FromString(FString::Printf(TEXT("%.2f"), Values.AttackSpeed)));
	UE_MVVM_SET_PROPERTY_VALUE(Reach, EGView::Number(FMath::RoundToInt(Stats->AttackRange)));
	UE_MVVM_SET_PROPERTY_VALUE(ShieldVisible, ESlateVisibility::Collapsed);
	return true;
}

bool UEGUnitInspectionViewModel::Refresh()
{
	if (!bObservedActor)
	{
		return Selection.Revision == Session().Economy().Revision();
	}
	const auto* Actor = Unit.Get();
	if (!Actor || Actor->Id() != ObservedId || Actor->IsEliminated())
	{
		return false;
	}
	if (Actor->Mode() == EEGUnitMode::Preparation)
	{
		return Selection.Revision == Session().Economy().Revision();
	}
	const auto& Live = Actor->Attributes();
	UE_MVVM_SET_PROPERTY_VALUE(
		Health, EGView::Fraction(FMath::CeilToInt(Live.GetHealth()), FMath::CeilToInt(Live.GetMaxHealth())));
	UE_MVVM_SET_PROPERTY_VALUE(
		Mana, EGView::Fraction(FMath::FloorToInt(Live.GetMana()), FMath::RoundToInt(Live.GetMaxMana())));
	UE_MVVM_SET_PROPERTY_VALUE(HealthRatio, EGView::Ratio(Live.GetHealth(), Live.GetMaxHealth()));
	UE_MVVM_SET_PROPERTY_VALUE(ManaRatio, EGView::Ratio(Live.GetMana(), Live.GetMaxMana()));
	UE_MVVM_SET_PROPERTY_VALUE(Attack, EGView::Number(FMath::RoundToInt(Live.GetAttackPower())));
	UE_MVVM_SET_PROPERTY_VALUE(Defense, EGView::Number(FMath::RoundToInt(Live.GetDefense())));
	UE_MVVM_SET_PROPERTY_VALUE(Speed, FText::FromString(FString::Printf(TEXT("%.2f"), Live.GetAttackSpeed())));
	UE_MVVM_SET_PROPERTY_VALUE(Reach, EGView::Number(FMath::RoundToInt(Live.GetAttackRange())));
	UE_MVVM_SET_PROPERTY_VALUE(ShieldVisible, EGView::Label(Live.GetShield() > 0.f));
	UE_MVVM_SET_PROPERTY_VALUE(
		Shield, FText::FromString(FString::Printf(TEXT("护盾  +%d"), FMath::CeilToInt(Live.GetShield()))));
	return true;
}

void UEGUnitInspectionViewModel::Issue(EEGOrder Type)
{
	auto Intent = Selection;
	Intent.Action = Type;
	if (Session().Model<UEGEconomyViewModel>()->Submit(Intent) == EEGOrderResult::Success)
	{
		Session().Back();
	}
}
void UEGUnitInspectionViewModel::Recall()
{
	if (bCanRecall)
	{
		Issue(EEGOrder::Withdraw);
	}
}
void UEGUnitInspectionViewModel::Sell()
{
	if (bCanSell)
	{
		Issue(EEGOrder::Sell);
	}
}
void UEGUnitInspectionViewModel::Buy()
{
	if (bCanBuy)
	{
		Issue(EEGOrder::Buy);
	}
}
