#include "ViewModels/EGBoardViewModels.h"

#include "Engine/Texture2D.h"
#include "Game/EGChessPlayerController.h"
#include "Layout/EGViewModelSubsystem.h"
#include "Run/EGEconomySubsystem.h"
#include "Run/EGRunDirectorSubsystem.h"
#include "ViewModels/EGViewText.h"

namespace
{
	void FillCard(FEGCardSlot& Item, UEGCardDataAsset* Card, const FEGPartySnapshot& Party, const FEGUnitRecord* Entry)
	{
		if (!Card || !Card->HeroAsset)
		{
			Item.bEmpty = true;
			Item.Name = FText::FromString(TEXT("已购入"));
			return;
		}
		Item.Artwork = Card->CardArtwork.Get();
		Item.Name = Card->DisplayName;
		Item.Role = Card->HeroAsset->Info.Roles;
		Item.Summary = Card->HeroAsset->Info.Summary;
		Item.Price = EGView::Number(Card->Cost);
		Item.bEnhanced = Party.Unlocked.FindKey(Card) != nullptr;
		Item.bMerge = (!Entry || Entry->Location == EEGLocation::Hand) &&
					  Party.Records.ContainsByPredicate(
						  [Card, Entry](const FEGUnitRecord& Other)
						  { return Entry != &Other && Other.Card == Card && Other.Location != EEGLocation::Hand; });
		if (Item.bMerge)
		{
			Item.Label = FText::FromString(TEXT("可合成"));
		}
		else if (Entry && Entry->IsAwakened())
		{
			Item.Label = FText::FromString(TEXT("觉醒"));
		}
		else if (Entry)
		{
			Item.Label = FText::FromString(FString::Printf(TEXT("Lv.%d"), Entry->Level));
		}
		else if (Item.bEnhanced)
		{
			Item.Label = FText::FromString(TEXT("进阶"));
		}
	}
} // namespace

void UEGEconomyViewModel::Read()
{
	auto& Trade = Session().Economy();
	const auto& State = Trade.Wallet();
	const auto& Party = Trade.Party();
	const int32 Price = Trade.RefreshCost();
	ShownRevision = Trade.Revision();
	UE_MVVM_SET_PROPERTY_VALUE(Gold, EGView::Number(State.Gold));
	UE_MVVM_SET_PROPERTY_VALUE(Population, EGView::Fraction(Party.Count(EEGLocation::Board), State.Population));
	UE_MVVM_SET_PROPERTY_VALUE(bLocked, State.bShopLocked);
	UE_MVVM_SET_PROPERTY_VALUE(LockLabel, FText::FromString(bLocked ? TEXT("解锁") : TEXT("锁定")));
	UE_MVVM_SET_PROPERTY_VALUE(LockVisible, EGView::Label(bLocked));
	UE_MVVM_SET_PROPERTY_VALUE(ShopTitle, FText::FromString(bLocked ? TEXT("商店  ·  已锁定") : TEXT("商店")));
	UE_MVVM_SET_PROPERTY_VALUE(bCanRefresh, State.Gold >= Price && Session().Director().CanTrade());
	const FString Cost = State.FreeRefreshes > 0 ? FString::Printf(TEXT("免费刷新 ×%d"), State.FreeRefreshes)
												 : FString::Printf(TEXT("刷新   %d"), Price);
	UE_MVVM_SET_PROPERTY_VALUE(RefreshLabel, FText::FromString(Cost));
	Shop.Reset(State.Shop.Num());
	for (int32 Index = 0; Index < State.Shop.Num(); ++Index)
	{
		auto& Offer = Shop.AddDefaulted_GetRef();
		auto* Card = Trade.ShopCard(Index);
		FillCard(Offer, Card, Party, nullptr);
		Offer.bUnaffordable = Card && Card->Cost > State.Gold;
		Offer.Order = Trade.NewOrder(EEGOrder::BuyAndDeploy);
		Offer.Order.Slot = Index;
	}
	UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(Shop);
}

EEGOrderResult UEGEconomyViewModel::Submit(const FEGOrder& Order)
{
	if (Session().IsClosing() || !Session().Player() || Session().Player()->IsDragging())
	{
		return EEGOrderResult::Busy;
	}
	const auto Result = Session().Economy().Execute(Order);
	Session().Model<UEGMatchViewModel>()->Feedback(Result);
	return Result;
}

void UEGEconomyViewModel::Buy(const FEGOrder& Slot)
{
	if (Slot.Action != EEGOrder::BuyAndDeploy)
	{
		return;
	}
	auto Request = Slot;
	Request.Action = EEGOrder::Buy;
	Submit(Request);
}

void UEGEconomyViewModel::Refresh()
{
	FEGOrder Request;
	Request.Action = EEGOrder::Refresh;
	Request.Revision = ShownRevision;
	Submit(Request);
}

void UEGEconomyViewModel::ToggleLock()
{
	FEGOrder Request;
	Request.Action = EEGOrder::LockShop;
	Request.Revision = ShownRevision;
	Submit(Request);
}

void UEGHandViewModel::Read()
{
	auto& Trade = Session().Economy();
	const auto* Rules = Session().Director().Run();
	if (!Rules)
	{
		return;
	}
	const auto& Party = Trade.Party();
	Cards.Reset();
	for (const auto& Entry : Party.Records)
	{
		if (Entry.IsDeployed())
		{
			continue;
		}
		auto& Item = Cards.AddDefaulted_GetRef();
		Item.Order = Trade.NewOrder(EEGOrder::Deploy, Entry.Id);
		FillCard(Item, Entry.Card, Party, &Entry);
	}
	UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(Cards);
	UE_MVVM_SET_PROPERTY_VALUE(Count, EGView::Fraction(Cards.Num(), Rules->HandLimit));
	const int32 Excess = Cards.Num() - Rules->HandLimit;
	FText Alert;
	OverflowRefund = 0;
	if (Excess > 0)
	{
		auto Preview = Trade.Snapshot();
		if (UEGEconomySubsystem::PlanOverflow(*Rules, Preview))
		{
			OverflowRefund = Preview.Wallet.Gold - Trade.Wallet().Gold;
			Alert = FText::FromString(
				FString::Printf(TEXT("超出 %d 张，开战时将从右侧自动出售，返还 %d 崩坏能"), Excess, OverflowRefund));
		}
		else
		{
			Alert = FText::FromString(TEXT("备战席已满，请先部署或出售一张牌"));
		}
	}
	UE_MVVM_SET_PROPERTY_VALUE(Warning, Alert);
	UE_MVVM_SET_PROPERTY_VALUE(WarningVisible, EGView::Label(Excess > 0));
	const bool bPrep = Session().Director().Phase() == EEGRunPhase::Preparation;
	const bool bEmptyField = Party.Count(EEGLocation::Board) == 0;
	const FString Help = bEmptyField	   ? TEXT("将英桀拖到己方三排，再开始战斗")
						 : Cards.IsEmpty() ? TEXT("从商店招募英桀，或将棋子拖回备战席")
										   : TEXT("拖至棋盘上阵，同名英桀可合成");
	UE_MVVM_SET_PROPERTY_VALUE(Hint, FText::FromString(Help));
	UE_MVVM_SET_PROPERTY_VALUE(HintVisible, EGView::Label(bPrep && !bDragging && Excess <= 0));
	UE_MVVM_SET_PROPERTY_VALUE(ShopVisible, EGView::Group(!bDragging));
}

void UEGHandViewModel::DragChanged(const FEGOrder* Intent)
{
	if (Intent && Drag)
	{
		return;
	}
	if (!Intent && !Drag)
	{
		return;
	}

	const auto& Trade = Session().Economy();
	const auto* Entry = Intent ? Trade.Party().Find(Intent->Unit) : nullptr;
	const auto* Offer = Intent && Intent->Action == EEGOrder::BuyAndDeploy ? Trade.ShopCard(Intent->Slot) : nullptr;
	const auto* Card = Entry ? Entry->Card.Get() : Offer;
	if (Intent)
	{
		Drag = *Intent;
	}
	else
	{
		Drag.Reset();
	}
	UE_MVVM_SET_PROPERTY_VALUE(bDragging, Intent != nullptr);
	const bool bSell = Entry && Intent->Part == INDEX_NONE && !Trade.Protected(Entry->Id);
	UE_MVVM_SET_PROPERTY_VALUE(DragVisible, EGView::Label(bDragging && Card));
	UE_MVVM_SET_PROPERTY_VALUE(ShopVisible, EGView::Group(!bDragging));
	UE_MVVM_SET_PROPERTY_VALUE(HintVisible, EGView::Label(!bDragging && Warning.IsEmpty()));
	UE_MVVM_SET_PROPERTY_VALUE(DragArt, TObjectPtr<UTexture2D>(Card ? Card->CardArtwork.Get() : nullptr));
	UE_MVVM_SET_PROPERTY_VALUE(DragName, Card ? Card->DisplayName : FText::GetEmpty());
	UE_MVVM_SET_PROPERTY_VALUE(SaleVisible, EGView::Label(bSell));
	const FText Price =
		bSell ? FText::FromString(FString::Printf(TEXT("出售  +%d"), Trade.SaleValue(Entry->Id))) : FText();
	UE_MVVM_SET_PROPERTY_VALUE(SaleLabel, Price);
	FText Caption;
	if (Offer)
	{
		Caption = FText::FromString(FString::Printf(TEXT("购买   %d"), Offer->Cost));
	}
	else if (Intent && Intent->Part != INDEX_NONE)
	{
		Caption = FText::FromString(TEXT("移动装置"));
	}
	else if (Entry && Entry->IsDeployed())
	{
		Caption = FText::FromString(TEXT("换位或撤回"));
	}
	else if (Entry)
	{
		Caption = FText::FromString(TEXT("部署或合成"));
	}
	UE_MVVM_SET_PROPERTY_VALUE(DragCaption, Caption);
}

bool UEGHandViewModel::ToHand(FEGOrder& Order, FGuid Target) const
{
	if (Order.Action == EEGOrder::BuyAndDeploy)
	{
		Order.Action = EEGOrder::Buy;
	}
	else if (Order.Action == EEGOrder::Move && Order.Part == INDEX_NONE)
	{
		Order.Action = EEGOrder::Withdraw;
	}
	else if (Order.Action == EEGOrder::Deploy && Target.IsValid() && Target != Order.Unit)
	{
		const auto& Party = Session().Economy().Party();
		const auto* From = Party.Find(Order.Unit);
		const auto* To = Party.Find(Target);
		if (!From || !To)
		{
			return false;
		}
		Order.Target = Target;
		Order.Action =
			From->BaseCard == To->BaseCard && From->Location == EEGLocation::Hand ? EEGOrder::Merge : EEGOrder::Reorder;
	}
	else
	{
		return false;
	}
	return true;
}

bool UEGHandViewModel::ToSale(FEGOrder& Order) const
{
	if (!Order.Unit.IsValid() || Order.Part != INDEX_NONE)
	{
		return false;
	}
	Order.Action = EEGOrder::Sell;
	return true;
}
