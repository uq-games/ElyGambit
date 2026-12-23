#if WITH_DEV_AUTOMATION_TESTS
#include "Run/EGRunDirectorSubsystem.h"

#include "Combat/EGBattleSubsystem.h"
#include "EGGameConfigDataAsset.h"
#include "Engine/World.h"
#include "Run/EGEconomySubsystem.h"
#include "Run/EGRunPublication.h"

bool UEGRunDirectorSubsystem::PrepareBossReviewPIE()
{
	if (!GetWorld()->IsPlayInEditor() || !CanEditBoard() || StageNumber != 1 || !Rules ||
		!Rules->Stage(UEGRunDataAsset::StageCount))
	{
		return false;
	}
	// Isolated macro review only. Production still plans, preloads, queues and spawns the encounter.
	StageNumber = UEGRunDataAsset::StageCount;
	RefreshEncounter();
	Clock.Reset(CurrentPhase, *Rules->Stage(StageNumber), EGGameData::Balance());
	return true;
}

bool UEGRunDirectorSubsystem::ExtendEffectReviewPIE()
{
	// Macro photography of an 80 ms projectile can take several real seconds. Use a private
	// row copy for the review fixture only. No clocks or data assets are shared with normal runs.
	if (!GetWorld()->IsPlayInEditor() || CurrentPhase != EEGRunPhase::Combat || StageNumber != 1 || !Rules)
	{
		return false;
	}
	auto ReviewStage = *Rules->Stage(StageNumber);
	ReviewStage.Seconds = 240;
	Clock.Reset(CurrentPhase, ReviewStage, EGGameData::Balance());
	return true;
}

bool UEGRunDirectorSubsystem::SeedReviewPIE(const TArray<FName>& Forms, const TArray<FName>& Signets, int32 SkillTier)
{
	if (!GetWorld()->IsPlayInEditor() || !CanEditBoard() || StageNumber != 1 || !Rules || Forms.IsEmpty())
	{
		return false;
	}
	auto Inventory = Economy->Snapshot();
	Inventory.Party.Records.Reset();
	for (const FName Name : Forms)
	{
		UEGCardDataAsset* Found = nullptr;
		for (UEGCardDataAsset* Card : Rules->CardPool)
		{
			if (Card && Card->HeroAsset && Card->HeroAsset->StatRowHandle.RowName == Name)
			{
				Found = Card;
				break;
			}
			auto* Upgrade = Card ? Card->UpgradedCardAsset.Get() : nullptr;
			if (Upgrade && Upgrade->HeroAsset && Upgrade->HeroAsset->StatRowHandle.RowName == Name)
			{
				Inventory.Party.Unlocked.Add(Card->CardTag, Upgrade);
				Found = Card;
				break;
			}
		}
		if (!Found)
		{
			for (const auto Route : Rules->RewardIds(true))
			{
				auto* Card = Rules->Reward(Route)->GrantCard.Get();
				if (Card && Card->HeroAsset && Card->HeroAsset->StatRowHandle.RowName == Name)
				{
					Found = Card;
					break;
				}
			}
		}
		if (!Found)
		{
			return false;
		}
		auto& Record = UEGEconomySubsystem::AddCard(Inventory, Found, 0);
		if (SkillTier)
		{
			const auto* Row = Record.Hero() ? Record.Hero()->FindStats() : nullptr;
			if (!Row || SkillTier < 0 || SkillTier > 2)
			{
				return false;
			}
			Record.Level = FMath::Max(Record.Level, 1 + SkillTier * Row->SkillTierStep);
		}
	}
	auto Chosen = RewardsService->Read();
	Chosen.Acquired = Signets;
	if (!UEGStigmataSubsystem::Validate(*Rules, Chosen) ||
		!Economy->Install(FKey(), *Rules, RunIdentity, MoveTemp(Inventory)))
	{
		return false;
	}
	RewardsService->Publish(FKey(), MoveTemp(Chosen));
	return true;
}

// Only for graphical review. Rebuild a legal stage-two or stage-six shop and use
// the real weighted draw. No fake widget items or calls past Claim/PlanGrant.
bool UEGRunDirectorSubsystem::OfferForReviewPIE(FName Requested)
{
	if (!CanEditBoard() || !GetWorld()->IsPlayInEditor() || !Rules || !Rules->Reward(Requested) || Battle->Running())
	{
		return false;
	}
	FPublication Guard(*this);
	const auto& Choice = *Rules->Reward(Requested);
	const bool bRoute = Choice.RouteType == EEGRewardType::Route;
	const int32 Number = bRoute ? UEGRunDataAsset::StageCount - 1 : 2;
	FEGInventory Stock;
	if (!UEGEconomySubsystem::PlanOpening(*Rules, InitialSeed, OpeningGold, Stock))
	{
		return false;
	}
	for (int32 N = 2; N <= Number; ++N)
	{
		if (!UEGEconomySubsystem::PlanStage(*Rules, N, CorruptionValue, Stock))
		{
			return false;
		}
	}
	Stock.Party.Records.Reset();
	auto Add = [&](UEGCardDataAsset* Card)
	{
		const int32 Count = Stock.Party.Records.Num();
		if (!Card || Count >= 3 ||
			Stock.Party.Records.ContainsByPredicate([Card](const FEGUnitRecord& R) { return R.BaseCard == Card; }))
		{
			return;
		}
		UEGEconomySubsystem::AddCard(Stock, Card, 0);
	};
	for (UEGCardDataAsset* Card : Rules->CardPool)
	{
		if (Card && Card->HeroAsset &&
			(Choice.Prerequisites.HasTagExact(Card->HeroAsset->HeroTag) ||
			 (Choice.Grant == EEGRunGrant::Promote && Choice.GrantCard.Get() == Card)))
		{
			Add(Card);
		}
	}
	for (const FName Name : {FName(TEXT("Elysia")), FName(TEXT("Sakura")), FName(TEXT("Mobius"))})
	{
		for (auto& Card : Rules->CardPool)
		{
			if (Card && Card->HeroAsset && Card->HeroAsset->StatRowHandle.RowName == Name)
			{
				Add(Card);
			}
		}
	}
	if (!Economy->PlanReviewPIE(Stock) || !UEGStigmataSubsystem::IsEffective(Choice, Stock.Party))
	{
		return false;
	}
	FEGStigmataSnapshot Owned;
	if (bRoute)
	{
		Owned.Acquired = {TEXT("Gold"), TEXT("Wisdom")};
	}
	FEGRewardOffer Options;
	for (int32 Seed = 1; Seed <= 2048; ++Seed)
	{
		Owned.Random.Initialize(Seed);
		if (!UEGStigmataSubsystem::Draw(*Rules, Stock.Party, Number, RunIdentity, Owned, Options))
		{
			return false;
		}
		if (Options.Ids.Contains(Requested) && (bRoute || Options.Ids[1] == Requested))
		{
			break;
		}
	}
	if (!Options.Ids.Contains(Requested) || !UEGStigmataSubsystem::Validate(*Rules, Owned) ||
		!Economy->Install(FKey(), *Rules, RunIdentity, MoveTemp(Stock)))
	{
		return false;
	}
	StageNumber = Number;
	Pending = {};
	RewardsService->Publish(FKey(), MoveTemp(Owned), MoveTemp(Options));
	return ChangePhase(EEGRunPhase::Reward);
}

// Only the starting roster, offers and owned rewards are fixed. All actions use production transactions.
bool UEGRunDirectorSubsystem::SeedSignetPIE()
{
	if (!CanEditBoard() || !GetWorld()->IsPlayInEditor() || StageNumber != 1 || !Rules)
	{
		return false;
	}
	auto Initial = Economy->Snapshot();
	Initial.Party.Records.Reset();
	Initial.Wallet.Gold = 16;
	int32 Index = 0;
	for (FName Name : {FName(TEXT("Pardo")), FName(TEXT("Sakura")), FName(TEXT("Aponia"))})
	{
		const auto* Card = Rules->CardPool.FindByPredicate(
			[Name](const UEGCardDataAsset* Item)
			{ return Item && Item->HeroAsset && Item->HeroAsset->StatRowHandle.RowName == Name; });
		if (!Card || !Initial.Wallet.Shop.IsValidIndex(Index))
		{
			return false;
		}
		UEGEconomySubsystem::AddCard(Initial, *Card, 0);
		Initial.Wallet.Shop[Index++] = *Card;
	}
	auto Chosen = RewardsService->Read();
	Chosen.Acquired = {TEXT("DuskStreet"), TEXT("Setsuna"), TEXT("Wisdom"), TEXT("Helix"), TEXT("Infinity")};
	if (!UEGStigmataSubsystem::Validate(*Rules, Chosen) ||
		!Economy->Install(FKey(), *Rules, RunIdentity, MoveTemp(Initial)))
	{
		return false;
	}
	RewardsService->Publish(FKey(), MoveTemp(Chosen));
	return true;
}

bool UEGEconomySubsystem::PlanReviewPIE(FEGInventory& Stock) const
{
	if (!GetWorld()->IsPlayInEditor() || Stock.Party.Records.Num() != 3)
	{
		return false;
	}
	// Never hand-place a reviewed unit. Vill-V's compound footprint, in particular,
	// requires two legal device cells as well as her own cell.
	for (int32 Index = 0; Index < 3; ++Index)
	{
		auto& Member = Stock.Party.Records[Index];
		auto Order = NewOrder(EEGOrder::Deploy, Member.Id);
		Order.Cell = FIntPoint(1 + 2 * Index, 1);
		if (Deploy(Stock, Member, Order) != EEGOrderResult::Success || Stock.Party.Records.Num() != 3)
		{
			return false;
		}
	}
	return true;
}
#endif
