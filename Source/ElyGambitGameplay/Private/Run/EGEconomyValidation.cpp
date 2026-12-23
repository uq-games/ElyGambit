#include "Run/EGEconomySubsystem.h"

#include "Board/EGBoardNavigationSubsystem.h"
#include "EGGameConfigDataAsset.h"
#include "Engine/World.h"

bool UEGEconomySubsystem::Validate(const UEGRunDataAsset& Campaign, const FEGInventory& Candidate) const
{
	TMap<FIntPoint, FGuid> Layout;
	return ValidateLayout(Campaign, Candidate, Layout);
}

bool UEGEconomySubsystem::ValidateLayout(const UEGRunDataAsset& Campaign, const FEGInventory& Candidate,
										 TMap<FIntPoint, FGuid>& Layout) const
{
	const auto& W = Candidate.Wallet;
	const auto& P = Candidate.Party;
	const auto* Stage = Campaign.Stage(W.PreparationStage);
	if (!Stage || W.Gold < 0 || W.FreeRefreshes < 0 || W.BonusRefreshes < 0 || W.PopulationFloor < 0 ||
		W.Population != FMath::Max(Stage->Population, W.PopulationFloor) ||
		P.Count(EEGLocation::Board) > W.Population || W.Shop.Num() != EGGameData::Balance().ShopSlots ||
		(W.ContaminatedSlot != INDEX_NONE &&
		 (!W.Shop.IsValidIndex(W.ContaminatedSlot) || !W.Shop[W.ContaminatedSlot])) ||
		P.LevelFloor < 1)
	{
		return false;
	}
	for (UEGCardDataAsset* Card : W.Shop)
	{
		if (Card && !Campaign.CardPool.Contains(Card))
		{
			return false;
		}
	}
	for (const auto& Unlock : P.Unlocked)
	{
		const auto* Base =
			Campaign.CardPool.FindByPredicate([&](const auto& C) { return C && C->CardTag == Unlock.Key; });
		if (!Base || !Unlock.Value || (*Base)->UpgradedCardAsset.Get() != Unlock.Value)
		{
			return false;
		}
	}
	TSet<FGuid> Seen;
	TSet<FGameplayTag> Unique;
	for (const auto& R : P.Records)
	{
		if (!R.Id.IsValid() || Seen.Contains(R.Id) || !R.BaseCard || !R.Hero() || R.Card != P.Resolve(R.BaseCard) ||
			!R.Hero()->FindStats() || R.Level < P.LevelFloor || R.Copies < 1 || R.PaidCost < 0 ||
			!FMath::IsFinite(R.PermanentAttack) || !FMath::IsFinite(R.PermanentHealth))
		{
			return false;
		}
		if (!Campaign.CardPool.Contains(R.BaseCard))
		{
			bool bGift = false;
			for (const FName Id : Campaign.RewardIds(true))
			{
				const auto* Reward = Campaign.Reward(Id);
				if (Reward && Reward->Grant == EEGRunGrant::FuseDeployed && Reward->GrantCard.Get() == R.BaseCard)
				{
					bGift = true;
				}
			}
			if (!bGift)
			{
				return false;
			}
		}
		Seen.Add(R.Id);
		if (R.Location != EEGLocation::Hand)
		{
			if (Unique.Contains(R.BaseCard->CardTag))
			{
				return false;
			}
			Unique.Add(R.BaseCard->CardTag);
		}
		if (R.Location != EEGLocation::Board && R.Location != EEGLocation::Hand && R.Location != EEGLocation::Reserve)
		{
			return false;
		}
		if (!R.IsDeployed() && (!R.Devices.IsEmpty() || R.Cell != FIntPoint(INDEX_NONE, INDEX_NONE)))
		{
			return false;
		}
		for (int32 I = 0; I < R.Devices.Num(); ++I)
		{
			const FGuid Device = DeviceId(R.Id, I);
			if (Seen.Contains(Device) || !R.Hero()->SummonUnits.IsValidIndex(I) || !R.Hero()->SummonUnits[I].IsValid())
			{
				return false;
			}
			Seen.Add(Device);
		}
	}
	return GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->MakeOccupancy(P, Layout);
}
