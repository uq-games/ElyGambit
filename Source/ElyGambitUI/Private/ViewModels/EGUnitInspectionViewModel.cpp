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
	return Describe(*DA->HeroAsset, Rank, Record && Record->IsAwakened(), Values, DA->HeroAsset->PresentationProfile.Portrait.Get(), false);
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
	const bool bPrep = Session().Director().CanEditBoard();
	const bool bTrade = Session().Director().CanTradeShop();
	const bool bSelling = Record && (bPrep || (bTrade && !Record->IsDeployed()));
	const bool bRecall = bSelling && Record->IsDeployed();
	const bool bShop = bTrade && Selection.Action == EEGOrder::BuyAndDeploy;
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
	FText Primary, Secondary;
	EGView::Roles(Info.RoleLabels, Info.Roles, Primary, Secondary);
	UE_MVVM_SET_PROPERTY_VALUE(Role, Primary);
	UE_MVVM_SET_PROPERTY_VALUE(Specialty, Secondary);
	UE_MVVM_SET_PROPERTY_VALUE(RoleVisible, EGView::Label(!Primary.IsEmpty()));
	UE_MVVM_SET_PROPERTY_VALUE(SpecialtyVisible, EGView::Label(!Secondary.IsEmpty()));
	UE_MVVM_SET_PROPERTY_VALUE(TipSummary, EGView::Highlight(Info.Summary));
	UE_MVVM_SET_PROPERTY_VALUE(Overview, Info.Summary);
	UE_MVVM_SET_PROPERTY_VALUE(Portrait, TObjectPtr<UTexture2D>(Artwork));
	UE_MVVM_SET_PROPERTY_VALUE(PortraitVisible, EGView::Label(Artwork != nullptr));
	const auto Tier = FText::FromString(FString::Printf(TEXT("Lv.%d%s%s"), Rank, bElite ? TEXT("　侵蚀镜像") : TEXT(""),
														bAwake ? TEXT("　已觉醒") : TEXT("")));
	UE_MVVM_SET_PROPERTY_VALUE(Level, Tier);
	const bool bSummary = Info.Attack.Description.IsEmpty() && Info.Ultimate.Description.IsEmpty();
	UE_MVVM_SET_PROPERTY_VALUE(BasicTitle, bSummary ? FText::FromString(TEXT("特性")) : Info.Attack.Title);
	UE_MVVM_SET_PROPERTY_VALUE(PassiveTitle, Info.Passive.Title);
	UE_MVVM_SET_PROPERTY_VALUE(UltimateTitle, Info.Ultimate.Title);
	UE_MVVM_SET_PROPERTY_VALUE(AbilityText, EGView::Highlight(bSummary ? Info.Summary : Info.Attack.Description));
	UE_MVVM_SET_PROPERTY_VALUE(PassiveText, EGView::Highlight(Info.Passive.Description));
	UE_MVVM_SET_PROPERTY_VALUE(UltimateText, EGView::Highlight(Info.Ultimate.Description));
	UE_MVVM_SET_PROPERTY_VALUE(BasicVisible, EGView::Label(!AbilityText.IsEmpty()));
	UE_MVVM_SET_PROPERTY_VALUE(PassiveVisible, EGView::Label(!PassiveText.IsEmpty()));
	UE_MVVM_SET_PROPERTY_VALUE(UltimateVisible, EGView::Label(!UltimateText.IsEmpty()));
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
