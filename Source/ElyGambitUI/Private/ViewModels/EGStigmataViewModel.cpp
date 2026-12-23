#include "ViewModels/EGStigmataViewModel.h"

#include "Engine/Texture2D.h"
#include "Engine/AssetManager.h"
#include "Layout/EGViewModelSubsystem.h"
#include "Run/EGEconomySubsystem.h"
#include "Run/EGRunDirectorSubsystem.h"
#include "Run/EGStigmataSubsystem.h"
#include "ViewModels/EGViewText.h"

FEGSignetChoice UEGStigmataViewModel::Describe(FName Id, bool bOwned) const
{
	FEGSignetChoice Item;
	const auto& Flow = Session().Director();
	const auto* Data = Flow.Run() ? Flow.Run()->Reward(Id) : nullptr;
	if (!Data)
	{
		return Item;
	}
	Item.Id = Id;
	Item.Revision = OfferRevision;
	Item.bOwned = bOwned;
	if (bOwned && Id == ImprintId && ImprintRun == Flow.RunId() && Flow.Phase() == EEGRunPhase::Preparation)
	{
		Item.ImprintStart = ImprintTime;
	}
	Item.bRoute = Data->RouteType == EEGRewardType::Route;
	Item.bEffective = UEGStigmataSubsystem::IsEffective(*Data, Session().Economy().Party());
	Item.Name = Data->DisplayName;
	Item.Category = Data->Category;
	Item.Description = Data->RichDescription;
	Item.Icon = Data->Icon.Get();
	Item.Artwork = Data->Artwork.Get();
	const auto& Party = Session().Economy().Party();
	if (Item.bRoute)
	{
		Item.Category = FText::FromString(Item.Category.ToString().Replace(TEXT(" · "), TEXT("  ")));
		if (!Item.bEffective && !bOwned)
		{
			Item.Availability = FText::FromString(TEXT("需要上阵英桀"));
		}
	}
	else if (Data->RouteType == EEGRewardType::Bond)
	{
		const auto Deployed = Party.Tags(true);
		TArray<FString> Status;
		for (const auto& Tag : Data->Prerequisites)
		{
			for (const auto& Card : Flow.Run()->CardPool)
			{
				if (Card && Card->HeroAsset && Card->HeroAsset->HeroTag == Tag)
				{
					const bool bPresent = Deployed.HasTagExact(Tag);
					Item.Members.Add(Card->DisplayName);
					Item.Present.Add(bPresent);
					Status.Add(Card->DisplayName.ToString() + (bPresent ? TEXT(" ✓") : TEXT(" ×")));
					break;
				}
			}
		}
		Item.Availability = FText::FromString(FString::Join(Status, TEXT("  ")));
		Item.Category = FText::FromString(TEXT("羁绊刻印"));
	}
	else if (Data->Grant == EEGRunGrant::Promote)
	{
		const auto* Base = Data->GrantCard.Get();
		if (Base && Base->HeroAsset && !Party.Tags(false).HasTagExact(Base->HeroAsset->HeroTag))
		{
			Item.Availability = FText::Format(FText::FromString(TEXT("持有{0}后自动升变")), Base->DisplayName);
		}
	}
	return Item;
}

void UEGStigmataViewModel::RecordImprint()
{
	const auto& Current = Session().Stigmata().Read();
	ImprintId = !Current.Route.IsNone() ? Current.Route :
		Current.Acquired.IsEmpty() ? NAME_None : Current.Acquired.Last();
	ImprintRun = Session().Director().RunId();
	ImprintTime = FPlatformTime::Seconds();
}

void UEGStigmataViewModel::Read()
{
	bSealing = false;
	const auto& Flow = Session().Director();
	const auto& Service = Session().Stigmata();
	const auto& Offer = Service.Offer();
	const auto& Current = Service.Read();
	OfferRun = Flow.RunId();
	OfferRevision = Offer.Revision;
	Owned.Reset();
	Routes.Reset();
	Candidates.Reset();
	Previewed = NAME_None;
	UE_MVVM_SET_PROPERTY_VALUE(DetailVisible, ESlateVisibility::Collapsed);
	for (const auto Id : Current.Acquired)
	{
		Owned.Add(Describe(Id, true));
	}
	if (!Current.Route.IsNone())
	{
		Owned.Add(Describe(Current.Route, true));
	}
	UE_MVVM_SET_PROPERTY_VALUE(OwnedLabel, FText::FromString(FString::Printf(TEXT("已获刻印  %d"), Owned.Num())));
	UE_MVVM_SET_PROPERTY_VALUE(StripVisible, EGView::Group(!Owned.IsEmpty()));
	if (Flow.Run())
	{
		for (const auto Id : Flow.Run()->RewardIds(true))
		{
			Routes.Add(Describe(Id, Service.Owns(Id)));
		}
	}
	if (Flow.Phase() == EEGRunPhase::Reward && Offer.RunId == OfferRun)
	{
		for (const auto Id : Offer.Ids)
		{
			Candidates.Add(Describe(Id, false));
		}
	}
	UE_MVVM_SET_PROPERTY_VALUE(Title, FText::FromString(Offer.bRoutes ? TEXT("选择终局刻印") : TEXT("选择刻印")));
	UE_MVVM_SET_PROPERTY_VALUE(Selected, FName(NAME_None));
	UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(Owned);
	UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(Routes);
	UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(Candidates);
	ShowSelection();
}

void UEGStigmataViewModel::ShowSelection()
{
	const auto* Entry = Candidates.FindByPredicate([this](const auto& Item) { return Item.Id == Selected; });
	UE_MVVM_SET_PROPERTY_VALUE(bCanConfirm, Entry && !bSubmitting && !bSealing);
	UE_MVVM_SET_PROPERTY_VALUE(ConfirmVisible, EGView::Action(bCanConfirm));
	FText Hint;
	if (Entry)
	{
		Hint = FText::Format(NSLOCTEXT("EGRewards", "Choice", "已选「{0}」"), Entry->Name);
	}
	else
	{
		Hint = FText::FromString(Session().Stigmata().Offer().bRoutes ? TEXT("长按选择终局路线，或点击后确认")
																	  : TEXT("长按选择，或点击后确认"));
	}
	UE_MVVM_SET_PROPERTY_VALUE(Prompt, Hint);
}

bool UEGStigmataViewModel::Select(FName Id, int64 Revision)
{
	const auto& Offer = Session().Stigmata().Offer();
	if (bSealing || bSubmitting || Session().Director().Phase() != EEGRunPhase::Reward || OfferRevision != Revision ||
		Offer.Revision != Revision || OfferRun != Offer.RunId || !Offer.Ids.Contains(Id))
	{
		return false;
	}
	const auto* Choice = Candidates.FindByPredicate([Id](const auto& Item) { return Item.Id == Id; });
	if (!Choice || (Choice->bRoute && !Choice->bEffective))
	{
		return false;
	}
	UE_MVVM_SET_PROPERTY_VALUE(Selected, Id);
	ShowSelection();
	Session().PlayUI(TEXT("StigmaDetails"));
	return true;
}

bool UEGStigmataViewModel::BeginSeal(FName Id, int64 Revision)
{
	if (!Select(Id, Revision))
	{
		return false;
	}
	bSealing = true;
	ShowSelection();
	return true;
}

void UEGStigmataViewModel::EndSeal(FName Id, int64 Revision, bool bAccept)
{
	if (!bSealing || Revision != OfferRevision || Id != Selected)
	{
		return;
	}
	bSealing = false;
	ShowSelection();
	if (bAccept)
	{
		Confirm();
	}
}

void UEGStigmataViewModel::Confirm()
{
	if (bSealing || bSubmitting || !bCanConfirm || Selected.IsNone() || Session().Director().RunId() != OfferRun ||
		Session().Director().Phase() != EEGRunPhase::Reward || Session().Stigmata().Offer().Revision != OfferRevision)
	{
		return;
	}
	TGuardValue<bool> Lock(bSubmitting, true);
	UE_MVVM_SET_PROPERTY_VALUE(bCanConfirm, false);
	if (Session().Director().Choose(Selected, OfferRevision))
	{
		Session().PlayUI(TEXT("StigmaConfirm"));
		return;
	}
	UE_MVVM_SET_PROPERTY_VALUE(Prompt, FText::FromString(TEXT("无法领取，请重新选择")));
	UE_MVVM_SET_PROPERTY_VALUE(Selected, FName(NAME_None));
}

void UEGStigmataViewModel::Preview(FName Id)
{
	const auto* Entry = Owned.FindByPredicate([Id](const auto& Item) { return Item.Id == Id; });
	if (!Entry)
	{
		return;
	}
	Previewed = Id;
	UE_MVVM_SET_PROPERTY_VALUE(DetailName, Entry->Name);
	UE_MVVM_SET_PROPERTY_VALUE(DetailBody, Entry->Description);
	UE_MVVM_SET_PROPERTY_VALUE(DetailIcon, Entry->Icon);
	UE_MVVM_SET_PROPERTY_VALUE(DetailStatus, Entry->Availability);
	UE_MVVM_SET_PROPERTY_VALUE(DetailVisible, EGView::Label(true));
}

void UEGStigmataViewModel::ClearPreview(FName Id)
{
	if (Id != Previewed)
	{
		return;
	}
	Previewed = NAME_None;
	UE_MVVM_SET_PROPERTY_VALUE(DetailVisible, ESlateVisibility::Collapsed);
}

void UEGResultsViewModel::Read()
{
	const auto& Flow = Session().Director();
	const auto* Run = Flow.Run();
	if (!Run || Flow.Phase() != EEGRunPhase::Finished)
	{
		return;
	}
	const bool bWon = Flow.Won();
	const bool bCanRetry = Flow.CanRetryFinal();
	const auto& Stamps = Session().Stigmata().Read();
	const auto* Route = Stamps.Route.IsNone() ? nullptr : Run->Reward(Stamps.Route);
	const auto& Results = Flow.Results();
	UE_MVVM_SET_PROPERTY_VALUE(Title, FText::FromString(bWon ? TEXT("胜利") : TEXT("挑战失败")));
	const auto Reason = bWon		? TEXT("侵蚀已消散")
						: bCanRetry ? TEXT("可以回到终局抉择，重新选择路线")
									: TEXT("侵蚀度已达上限");
	UE_MVVM_SET_PROPERTY_VALUE(Outcome, FText::FromString(Reason));
	UE_MVVM_SET_PROPERTY_VALUE(Stage, EGView::Fraction(Flow.Stage(), Run->StageCount));
	UE_MVVM_SET_PROPERTY_VALUE(Corruption, EGView::Number(Flow.Corruption()));
	UE_MVVM_SET_PROPERTY_VALUE(Path, Route ? Route->DisplayName : FText::FromString(TEXT("尚未进入终局")));
	UE_MVVM_SET_PROPERTY_VALUE(RetryVisible, EGView::Action(bCanRetry));
	FString Names;
	for (const auto Id : Stamps.Acquired)
	{
		if (const auto* Reward = Run->Reward(Id))
		{
			if (!Names.IsEmpty())
			{
				Names += TEXT("　");
			}
			Names += Reward->DisplayName.ToString();
		}
	}
	UE_MVVM_SET_PROPERTY_VALUE(RewardList, FText::FromString(Names.IsEmpty() ? TEXT("未获得刻印") : Names));
	float TotalSeconds = 0.f;
	int32 Wins = 0;
	TMap<FGuid, float> Damage;
	FText BestName;
	float Best = 0.f;
	FGameplayTag Fighter;
	for (const auto& Round : Results)
	{
		TotalSeconds += Round.Time;
		Wins += Round.bWon;
		for (const auto& Pair : Round.Totals)
		{
			const auto& Score = Pair.Value;
			if (Score.Team != EEGTeam::Allies)
			{
				continue;
			}
			float& Value = Damage.FindOrAdd(Score.RosterId);
			Value += Score.DamageDealt;
			if (Value > Best)
			{
				Fighter = Score.UnitTag;
				Best = Value;
				BestName = Score.DisplayName;
			}
		}
	}
	UE_MVVM_SET_PROPERTY_VALUE(RoundScore,
							   FText::FromString(FString::Printf(TEXT("%d 胜  %d 负"), Wins, Results.Num() - Wins)));
	const int32 Seconds = FMath::RoundToInt(TotalSeconds);
	UE_MVVM_SET_PROPERTY_VALUE(Duration,
							   FText::FromString(FString::Printf(TEXT("%02d:%02d"), Seconds / 60, Seconds % 60)));
	UE_MVVM_SET_PROPERTY_VALUE(BestFighter, FText::Format(NSLOCTEXT("EGResult", "Leader", "主力　{0}"), BestName));
	UE_MVVM_SET_PROPERTY_VALUE(BestStat, EGView::Number(FMath::RoundToInt(Best)));
	// The final roster can lose its former leader through sale, fusion or a route change.
	TObjectPtr<UTexture2D> Artwork = nullptr;
	auto& Catalog = UAssetManager::Get();
	TArray<FPrimaryAssetId> Ids;
	Catalog.GetPrimaryAssetIdList(TEXT("Card"), Ids);
	for (const auto& Id : Ids)
	{
		const auto* Definition = Cast<UEGCardDataAsset>(Catalog.GetPrimaryAssetPath(Id).ResolveObject());
		if (Definition && Definition->HeroAsset && Definition->HeroAsset->HeroTag == Fighter &&
			Definition->CardArtwork.IsValid())
		{
			Artwork = Definition->CardArtwork.Get();
			break;
		}
	}
	UE_MVVM_SET_PROPERTY_VALUE(Portrait, Artwork);
	UE_MVVM_SET_PROPERTY_VALUE(BestVisible, EGView::Label(Best > 0.f));
}
