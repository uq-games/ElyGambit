#include "Run/EGRunDirectorSubsystem.h"

#include "Combat/EGBattleSubsystem.h"
#include "EGGameConfigDataAsset.h"
#include "Engine/World.h"
#include "Run/EGEconomySubsystem.h"
#include "Run/EGRunPublication.h"

namespace
{
	int32 ApplyCorruption(int32 Current, int32 Delta)
	{
		return int32(FMath::Clamp<int64>(int64(Current) + Delta, 0, EGGameData::Balance().MaxCorruption));
	}

	bool ValidAmount(float Value)
	{
		return FMath::IsFinite(Value) && Value >= 0.f;
	}

	// A reward can only contribute in rounds after its claim. Unit passives have
	// independent source names and never enter the signet earnings ledger.
	bool RecordRewards(const UEGRunDataAsset& Run, const FEGRoundReceipt& Round, TFunctionRef<bool(FName)> Owns,
					   TMap<FName, int32>& Earned)
	{
		for (const auto& Item : Round.RewardStats)
		{
			const auto& Stats = Item.Value;
			if (!Owns(Item.Key) || Stats.Triggers < 0 || !ValidAmount(Stats.BonusDamage) ||
				!ValidAmount(Stats.Healing) || !ValidAmount(Stats.Prevention) || !ValidAmount(Stats.ManaRestored))
			{
				return false;
			}
		}
		for (const auto& Item : Round.RewardContributions)
		{
			if (Item.Key.IsNone() || !ValidAmount(Item.Value) || (Run.Reward(Item.Key) && !Owns(Item.Key)))
			{
				return false;
			}
		}
		for (const auto& Bonus : Round.BonusGold)
		{
			if (!Run.Reward(Bonus.Key))
			{
				continue;
			}
			if (!Owns(Bonus.Key))
			{
				return false;
			}
			int32& Total = Earned.FindOrAdd(Bonus.Key);
			if (Bonus.Value > MAX_int32 - Total)
			{
				return false;
			}
			Total += Bonus.Value;
		}
		return true;
	}

	bool ApplyPayout(const UEGRunDataAsset& Run, const FEGRoundReceipt& Round, FEGInventory& Inventory,
					 FEGStigmataSnapshot& Rewards)
	{
		const int32 Total = Round.TotalBonusGold();
		// The first-kill transfer is already in the wallet, but the full reward
		// still counts towards lifetime earnings. Check before subtracting.
		return Round.PaidGold >= 0 && Round.PaidGold <= Total && UEGEconomySubsystem::Credit(Inventory, Round.Gold) &&
			   UEGEconomySubsystem::Credit(Inventory, Total - Round.PaidGold) &&
			   RecordRewards(Run, Round, [&Rewards](FName Id) { return Rewards.Owns(Id); }, Rewards.GoldEarned);
	}

	bool ValidReceipt(const FEGRoundReceipt& Result, const FEGCampaignStageRow& Row)
	{
		if (!ValidAmount(Result.Time) || Result.Gold != Row.Income || Result.PaidGold < 0 ||
			Result.TotalBonusGold() < Result.PaidGold || Result.Survivors < 0 || Result.Fallen < 0 ||
			(Result.bFinalElimination && Result.LastDefeatPoint.ContainsNaN()))
		{
			return false;
		}
		return !Result.bEmptyBoard ||
			   (!Result.bWon && !Result.bFinalElimination && Result.Time == 0.f && Result.Survivors == 0 &&
				Result.Fallen == 0 && Result.BonusGold.IsEmpty() && Result.Totals.IsEmpty() &&
				Result.RewardStats.IsEmpty() && Result.RewardContributions.IsEmpty());
	}

	// Replay claims in stage order instead of trusting the final snapshot for
	// earlier rounds. No live campaign state or random stream is touched.
	struct FClaimHistory
	{
		TMap<FName, int32> ClaimedAfter;
		TMap<FName, int32> Earned;
		int64 ExtraRefreshes = 0;

		bool Record(const UEGRunDataAsset& Run, const FEGRoundReceipt& Round, const FEGCampaignStageRow& Row,
					const TArray<FName>& Acquired)
		{
			if (!RecordRewards(Run, Round, [this](FName Id) { return ClaimedAfter.Contains(Id); }, Earned))
			{
				return false;
			}
			if (!Row.bOfferSignet || Row.bOfferRoute)
			{
				return true;
			}
			const int32 Next = ClaimedAfter.Num();
			if (!Acquired.IsValidIndex(Next))
			{
				return false;
			}
			const FName Id = Acquired[Next];
			const auto* Reward = Run.Reward(Id);
			if (!Reward || Round.Stage > Reward->LastOfferStage)
			{
				return false;
			}
			ClaimedAfter.Add(Id, Round.Stage);
			if (Reward->Grant == EEGRunGrant::Currency)
			{
				Earned.Add(Id, Reward->GrantAmount);
				ExtraRefreshes += Reward->ExtraRefreshes;
			}
			return true;
		}

		bool Matches(const UEGRunDataAsset& Run, const FEGRunCheckpoint& Candidate) const
		{
			const auto Cost = EGGameData::Balance().RefreshCost;
			for (const auto& Savings : Candidate.Stigmata.RefreshSavings)
			{
				const auto* Reward = Run.Reward(Savings.Key);
				const auto* Claimed = ClaimedAfter.Find(Savings.Key);
				if (!Claimed || !Reward || Reward->ExtraRefreshes <= 0 || Cost <= 0 || Savings.Value % Cost != 0 ||
					Savings.Value / Cost > int64(Candidate.Stage - *Claimed) * Reward->ExtraRefreshes)
				{
					return false;
				}
			}
			return ClaimedAfter.Num() == Candidate.Stigmata.Acquired.Num() &&
				   ExtraRefreshes == Candidate.Inventory.Wallet.BonusRefreshes &&
				   Earned.OrderIndependentCompareEqual(Candidate.Stigmata.GoldEarned);
		}
	};
} // namespace

void UEGRunDirectorSubsystem::ReceiveResult(const FEGRoundReceipt& Result)
{
	if (bChanging || CurrentPhase != EEGRunPhase::Combat || !Result.RoundId.IsValid() ||
		Result.RoundId != Battle->RoundId() || Result.Stage != StageNumber)
	{
		return;
	}
	FPublication Guard(*this);
	Settle(Result);
}

void UEGRunDirectorSubsystem::Settle(const FEGRoundReceipt& Result)
{
	check(bChanging && Result.RoundId.IsValid() && Result.RoundId == Battle->RoundId() && Result.Stage == StageNumber);
	RestoreSpeed();
	Pending = Result;
	const auto* StageRow = Rules->Stage(StageNumber);
	Pending.CorruptionChange = StageRow->CorruptionDelta * (Result.bWon ? -1 : 1);
	Pending.Gold = StageRow->Income;
	ChangePhase(EEGRunPhase::Settlement);
}

int32 UEGRunDirectorSubsystem::ProjectedCorruption() const
{
	if (CurrentPhase != EEGRunPhase::Settlement)
	{
		return CorruptionValue;
	}
	return ApplyCorruption(CorruptionValue, Pending.CorruptionChange);
}

bool UEGRunDirectorSubsystem::FinishSettlement(FGuid RoundId)
{
	if (bChanging || CurrentPhase != EEGRunPhase::Settlement || !RoundId.IsValid() || RoundId != Pending.RoundId ||
		RoundId != Battle->RoundId())
	{
		return false;
	}
	FPublication Guard(*this);
	const auto* Row = Rules->Stage(StageNumber);
	auto Inventory = Economy->Snapshot();
	auto Rewards = RewardsService->Read();
	const int32 Limit = EGGameData::Balance().MaxCorruption;
	const int32 After = ProjectedCorruption();
	const bool bFinal = StageNumber == UEGRunDataAsset::StageCount;
	const bool bEnds = bFinal || After >= Limit;
	const bool bReward = !bEnds && (Row->bOfferRoute || Row->bOfferSignet);
	FEGRewardOffer Offer;
	if (!ApplyPayout(*Rules, Pending, Inventory, Rewards))
	{
		return false;
	}
	if (bReward && !UEGStigmataSubsystem::Draw(*Rules, Inventory.Party, StageNumber, RunIdentity, Rewards, Offer))
	{
		return false;
	}
	// Cleanse before publishing a reward or taking the stage-six checkpoint.
	// A subsequent increase never re-infects an already locked shop.
	if (EGGameData::Balance().PollutionChance(After) == 0)
	{
		Inventory.Wallet.ContaminatedSlot = INDEX_NONE;
	}
	if (!bReward && !bEnds && !UEGEconomySubsystem::PlanStage(*Rules, StageNumber + 1, After, Inventory))
	{
		return false;
	}
	if (!Economy->Install(FKey(), *Rules, RunIdentity, MoveTemp(Inventory)))
	{
		return false;
	}
	RewardsService->Publish(FKey(), MoveTemp(Rewards), MoveTemp(Offer));
	Pending.CorruptionChange = After - CorruptionValue;
	CorruptionValue = After;
	History.Add(Pending);
	Battle->Clear(FKey());
	if (Guard.Cancelled())
	{
		return false;
	}
	if (bEnds)
	{
		bVictory = bFinal && Pending.bWon && After < Limit;
		return ChangePhase(EEGRunPhase::Finished);
	}
	if (bReward)
	{
		if (Row->bOfferRoute)
		{
			FinalCheckpoint = Capture();
		}
		return ChangePhase(EEGRunPhase::Reward);
	}
	++StageNumber;
	return ChangePhase(EEGRunPhase::Preparation);
}

bool UEGRunDirectorSubsystem::Advance(FEGInventory Next, FEGStigmataSnapshot Rewards)
{
	if (!UEGEconomySubsystem::PlanStage(*Rules, StageNumber + 1, CorruptionValue, Next) ||
		!Economy->Install(FKey(), *Rules, RunIdentity, MoveTemp(Next)))
	{
		return false;
	}
	RewardsService->Publish(FKey(), MoveTemp(Rewards));
	++StageNumber;
	return ChangePhase(EEGRunPhase::Preparation);
}

bool UEGRunDirectorSubsystem::Choose(FName Id, int64 OfferRevision)
{
	if (bChanging || CurrentPhase != EEGRunPhase::Reward || GetWorld()->IsPaused())
	{
		return false;
	}
	FPublication Guard(*this);
	auto Inventory = Economy->Snapshot();
	FEGStigmataSnapshot Rewards;
	if (!RewardsService->Claim(*Rules, Id, RunIdentity, StageNumber, OfferRevision, Rewards, Inventory))
	{
		return false;
	}
	return Advance(MoveTemp(Inventory), MoveTemp(Rewards));
}

FEGRunCheckpoint UEGRunDirectorSubsystem::Capture() const
{
	FEGRunCheckpoint Snapshot;
	Snapshot.Campaign = Rules;
	Snapshot.RunId = RunIdentity;
	Snapshot.Stage = StageNumber;
	Snapshot.Corruption = CorruptionValue;
	Snapshot.Inventory = Economy->Snapshot();
	Snapshot.Stigmata = RewardsService->Read();
	Snapshot.Encounters = EncounterRandom;
	Snapshot.History = History;
	return Snapshot;
}

bool UEGRunDirectorSubsystem::ValidateCheckpoint(const FEGRunCheckpoint& Candidate) const
{
	const auto* CheckpointStage = Rules ? Rules->Stage(Candidate.Stage) : nullptr;
	if (!CheckpointStage || !CheckpointStage->bOfferRoute || Candidate.Stage != UEGRunDataAsset::StageCount - 1 ||
		!Candidate.RunId.IsValid() || Candidate.RunId != RunIdentity || Candidate.Campaign != Rules ||
		Candidate.Corruption < 0 || Candidate.Corruption >= EGGameData::Balance().MaxCorruption ||
		(Candidate.Inventory.Wallet.ContaminatedSlot != INDEX_NONE &&
		 EGGameData::Balance().PollutionChance(Candidate.Corruption) == 0) ||
		Candidate.Inventory.Wallet.PreparationStage != Candidate.Stage || Candidate.History.Num() != Candidate.Stage ||
		!Candidate.Stigmata.Route.IsNone() ||
		(Candidate.Inventory.Party.Count(EEGLocation::Board) == 0) != Candidate.History.Last().bEmptyBoard ||
		!UEGStigmataSubsystem::Validate(*Rules, Candidate.Stigmata) || !Economy->Validate(*Rules, Candidate.Inventory))
	{
		return false;
	}
	FClaimHistory Claims;
	TSet<FGuid> Rounds;
	int32 CorruptionAtStart = Rules->StartingCorruption;
	for (int32 I = 0; I < Candidate.History.Num(); ++I)
	{
		const auto& Round = Candidate.History[I];
		const auto* Row = Rules->Stage(I + 1);
		if (!Row || Round.Stage != I + 1 || !Round.RoundId.IsValid() || Rounds.Contains(Round.RoundId) ||
			!ValidReceipt(Round, *Row) || !Claims.Record(*Rules, Round, *Row, Candidate.Stigmata.Acquired))
		{
			return false;
		}
		const int32 After =
			ApplyCorruption(CorruptionAtStart, Round.bWon ? -Row->CorruptionDelta : Row->CorruptionDelta);
		if (After >= EGGameData::Balance().MaxCorruption || Round.CorruptionChange != After - CorruptionAtStart)
		{
			return false;
		}
		CorruptionAtStart = After;
		Rounds.Add(Round.RoundId);
	}
	return CorruptionAtStart == Candidate.Corruption && Claims.Matches(*Rules, Candidate);
}

bool UEGRunDirectorSubsystem::CanRetryFinal() const
{
	return CurrentPhase == EEGRunPhase::Finished && !bVictory && StageNumber == UEGRunDataAsset::StageCount &&
		   ValidateCheckpoint(FinalCheckpoint);
}

bool UEGRunDirectorSubsystem::RetryFinal()
{
	if (bChanging || !CanRetryFinal())
	{
		return false;
	}
	FPublication Guard(*this);
	auto Rewards = FinalCheckpoint.Stigmata;
	FEGRewardOffer Offer;
	if (!UEGStigmataSubsystem::Draw(*Rules, FinalCheckpoint.Inventory.Party, FinalCheckpoint.Stage, RunIdentity,
									Rewards, Offer))
	{
		return false;
	}
	if (!Economy->Install(FKey(), *Rules, RunIdentity, FinalCheckpoint.Inventory))
	{
		return false;
	}
	RewardsService->Publish(FKey(), MoveTemp(Rewards), MoveTemp(Offer));
	StageNumber = FinalCheckpoint.Stage;
	CorruptionValue = FinalCheckpoint.Corruption;
	EncounterRandom = FinalCheckpoint.Encounters;
	History = FinalCheckpoint.History;
	Pending = History.Last();
	return ChangePhase(EEGRunPhase::Reward);
}
