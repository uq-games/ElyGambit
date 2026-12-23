#include "Run/EGRunDirectorSubsystem.h"

#include "Board/EGBoardNavigationSubsystem.h"
#include "Board/EGChessBoard.h"
#include "Combat/EGBattleSubsystem.h"
#include "EGGameConfigDataAsset.h"
#include "EGRunConfig.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/CommandLine.h"
#include "Run/EGEconomySubsystem.h"
#include "Run/EGRunResourceSubsystem.h"

void UEGRunDirectorSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Collection.InitializeDependency<UEGBoardNavigationSubsystem>();
	Economy = Collection.InitializeDependency<UEGEconomySubsystem>();
	RewardsService = Collection.InitializeDependency<UEGStigmataSubsystem>();
	Battle = Collection.InitializeDependency<UEGBattleSubsystem>();
	Resources = Collection.InitializeDependency<UEGRunResourceSubsystem>();
	Economy->OnChanged.AddUObject(this, &ThisClass::InventoryChanged);
	Battle->OnResolved.AddUObject(this, &UEGRunDirectorSubsystem::ReceiveResult);
}

void UEGRunDirectorSubsystem::Deinitialize()
{
	OnPhaseChanged.Clear();
	OnOpeningRequested.Clear();
	OnClockChanged.Clear();
	OnEmptyBoardForfeit.Clear();
	OnFailure.Clear();
	if (Economy)
	{
		Economy->OnChanged.RemoveAll(this);
	}
	if (Battle)
	{
		Battle->OnResolved.RemoveAll(this);
	}
	StopRun();
	Super::Deinitialize();
}

void UEGRunDirectorSubsystem::StopRun()
{
	if (CurrentPhase == EEGRunPhase::Inactive && !Rules)
	{
		return;
	}
	TGuardValue<bool> Lock(bChanging, true);
	bCombatQueued = false;
	CombatReadiness.Unbind();
	RestoreSpeed();
	if (Resources)
	{
		Resources->Release();
	}
	if (Battle)
	{
		Battle->Clear(FKey());
	}
	if (Economy)
	{
		Economy->ReleaseBoard(FKey());
	}
	if (RewardsService)
	{
		RewardsService->Publish(FKey(), {});
	}
	History.Reset();
	Pending = {};
	FinalCheckpoint = {};
	Rules = nullptr;
	RunIdentity.Invalidate();
	StageNumber = 0;
	bVictory = false;
	Clock = {};
	CurrentPhase = EEGRunPhase::Inactive;
}

#if WITH_DEV_AUTOMATION_TESTS
bool UEGRunDirectorSubsystem::PrepareBossReviewPIE()
{
	if (!GetWorld()->IsPlayInEditor() || !CanEditBoard() || StageNumber != 1 || !Rules ||
		!Rules->Stage(UEGRunDataAsset::StageCount)) return false;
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
		if (!Found) return false;
		auto& Record = UEGEconomySubsystem::AddCard(Inventory, Found, 0);
		if (SkillTier)
		{
			const auto* Row = Record.Hero() ? Record.Hero()->FindStats() : nullptr;
			if (!Row || SkillTier < 0 || SkillTier > 2) return false;
			Record.Level = FMath::Max(Record.Level, 1 + SkillTier * Row->SkillTierStep);
		}
	}
	auto Chosen = RewardsService->Read();
	Chosen.Acquired = Signets;
	if (!UEGStigmataSubsystem::Validate(*Rules, Chosen) || !Economy->Install(FKey(), *Rules, RunIdentity, Inventory))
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
	TGuardValue<bool> Guard(bChanging, true);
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
		if (!Card || Count >= 3 || Stock.Party.Records.ContainsByPredicate(
			[Card](const FEGUnitRecord& R){return R.BaseCard == Card;})) return;
		UEGEconomySubsystem::AddCard(Stock, Card, 0);
	};
	for (UEGCardDataAsset* Card : Rules->CardPool)
	{
		if (Card && Card->HeroAsset && (Choice.Prerequisites.HasTagExact(Card->HeroAsset->HeroTag) ||
			(Choice.Grant == EEGRunGrant::Promote && Choice.GrantCard.Get() == Card))) Add(Card);
	}
	for (const FName Name : {FName(TEXT("Elysia")), FName(TEXT("Sakura")), FName(TEXT("Mobius"))})
	{
		for (auto& Card : Rules->CardPool)
		{
			if (Card && Card->HeroAsset && Card->HeroAsset->StatRowHandle.RowName == Name) Add(Card);
		}
	}
	if (!Economy->PlanReviewPIE(Stock) || !UEGStigmataSubsystem::IsEffective(Choice, Stock.Party)) return false;
	FEGStigmataSnapshot Owned;
	if (bRoute) Owned.Acquired = {TEXT("Gold"), TEXT("Wisdom")};
	FEGRewardOffer Options;
	for (int32 Seed = 1; Seed <= 2048; ++Seed)
	{
		Owned.Random.Initialize(Seed);
		if (!UEGStigmataSubsystem::Draw(*Rules, Stock.Party, Number, RunIdentity, Owned, Options)) return false;
		if (Options.Ids.Contains(Requested) && (bRoute || Options.Ids[1] == Requested)) break;
	}
	if (!Options.Ids.Contains(Requested) || !UEGStigmataSubsystem::Validate(*Rules, Owned) ||
		!Economy->Install(FKey(), *Rules, RunIdentity, Stock)) return false;
	StageNumber = Number;
	Pending = {};
	RewardsService->Publish(FKey(), MoveTemp(Owned), MoveTemp(Options));
	ChangePhase(EEGRunPhase::Reward);
	return true;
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
		const auto* Card = Rules->CardPool.FindByPredicate([Name](const UEGCardDataAsset* Item)
		{
			return Item && Item->HeroAsset && Item->HeroAsset->StatRowHandle.RowName == Name;
		});
		if (!Card || !Initial.Wallet.Shop.IsValidIndex(Index))
		{
			return false;
		}
		UEGEconomySubsystem::AddCard(Initial, *Card, 0);
		Initial.Wallet.Shop[Index++] = *Card;
	}
	auto Chosen = RewardsService->Read();
	Chosen.Acquired = {TEXT("DuskStreet"), TEXT("Setsuna"), TEXT("Wisdom"), TEXT("Helix"), TEXT("Infinity")};
	if (!UEGStigmataSubsystem::Validate(*Rules, Chosen) || !Economy->Install(FKey(), *Rules, RunIdentity, Initial))
	{
		return false;
	}
	RewardsService->Publish(FKey(), MoveTemp(Chosen));
	return true;
}
#endif

bool UEGRunDirectorSubsystem::StartCampaign()
{
	if (CurrentPhase != EEGRunPhase::Inactive || !GetWorld()->HasBegunPlay())
	{
		return false;
	}
	const auto* Campaign = EGGameData::Campaign();
	int32 Seed = FMath::Rand();
#if !UE_BUILD_SHIPPING
	FParse::Value(FCommandLine::Get(), TEXT("EGBalanceSeed="), Seed);
#endif
	if (!Campaign || !BeginRun(*Campaign, Seed))
	{
		return false;
	}
	UE_LOG(LogTemp, Log, TEXT("Campaign %s started. Seed %d"), *RunId().ToString(), Seed);
	return true;
}

bool UEGRunDirectorSubsystem::BeginRun(const UEGRunDataAsset& Campaign, int32 RandomSeed, bool bBlocking)
{
	if (bChanging || CurrentPhase != EEGRunPhase::Inactive || GetWorld()->bIsTearingDown ||
		!GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->Board() || !GetWorld()->GetGameInstance() ||
		!EGGameData::Config() || GetWorld()->GetNetMode() != NM_Standalone)
	{
		return false;
	}
	FString Error;
	if (!Campaign.CheckCampaign(Error))
	{
		UE_LOG(LogTemp, Error, TEXT("Campaign rejected: %s"), *Error);
		return false;
	}
	Rules = &Campaign;
	RunIdentity = FGuid::NewGuid();
	InitialSeed = RandomSeed;
	StageNumber = 1;
	CorruptionValue = Campaign.StartingCorruption;
	EncounterRandom.Initialize(InitialSeed ^ 0x613BE2);
	OpeningGold = EGRunConfig::Capture(GetWorld()->GetGameInstance()).StartingGold.Get(Campaign.StartingGold);
	ChangePhase(EEGRunPhase::Loading);
	if (!Resources->Request(Campaign, FEGResourcesReady::CreateUObject(this, &UEGRunDirectorSubsystem::Loaded),
							bBlocking))
	{
		Fail(TEXT("Could not start campaign resource request"));
	}
	return CurrentPhase != EEGRunPhase::Inactive;
}

void UEGRunDirectorSubsystem::Loaded(bool bReady)
{
	if (CurrentPhase != EEGRunPhase::Loading || !Rules)
	{
		return;
	}
	FEGInventory Opening;
	if (!bReady || !UEGEconomySubsystem::PlanOpening(*Rules, InitialSeed, OpeningGold, Opening) ||
		!Economy->Install(FKey(), *Rules, RunIdentity, Opening))
	{
		Fail(TEXT("Opening inventory could not be created"));
		return;
	}
	FEGStigmataSnapshot Rewards;
	Rewards.Random.Initialize(InitialSeed ^ 0x1223F);
	RewardsService->Publish(FKey(), Rewards);
	ChangePhase(EEGRunPhase::Opening);
	if (OnOpeningRequested.IsBound())
	{
		OnOpeningRequested.Broadcast(RunIdentity);
	}
	else
	{
		FinishOpening(RunIdentity);
	}
}

void UEGRunDirectorSubsystem::Fail(const TCHAR* Reason)
{
	UE_LOG(LogTemp, Error, TEXT("Campaign transaction failed: %s"), Reason);
	StopRun();
	OnFailure.Broadcast();
}

bool UEGRunDirectorSubsystem::FinishOpening(FGuid ExpectedRun)
{
	if (bChanging || ExpectedRun != RunIdentity || CurrentPhase != EEGRunPhase::Opening)
	{
		return false;
	}
	ChangePhase(EEGRunPhase::Preparation);
	return true;
}

void UEGRunDirectorSubsystem::ChangePhase(EEGRunPhase Next)
{
	TGuardValue<bool> Guard(bChanging, true);
	const auto Previous = CurrentPhase;
	CurrentPhase = Next;
	if (auto* Board = GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->Board())
	{
		Board->SetPlanning(false);
	}
	if (Next == EEGRunPhase::Preparation)
	{
		RefreshEncounter();
	}
	Clock.Reset(Next, *Rules->Stage(StageNumber), EGGameData::Balance());
	DisplayedSecond = INDEX_NONE;
	OnPhaseChanged.Broadcast(Previous, Next);
}

void UEGRunDirectorSubsystem::InventoryChanged(int64, EEGOrder Order)
{
	if (!bChanging && CurrentPhase == EEGRunPhase::Preparation && Order != EEGOrder::LockShop &&
		Order != EEGOrder::Refresh)
	{
		TGuardValue<bool> Guard(bChanging, true);
		RefreshEncounter();
	}
}

void UEGRunDirectorSubsystem::RefreshEncounter()
{
	auto PreviewStream = EncounterRandom;
	TArray<FEGUnitSpec> Plan;
	// A mirrored formation cannot be determined while every ally is in hand.
	Battle->PlanEncounter(*Rules, StageNumber, CorruptionValue, Economy->Party(), PreviewStream, Plan);
	if (!Battle->Preview(FKey(), MoveTemp(Plan)))
	{
		UE_LOG(LogTemp, Warning, TEXT("Cannot prepare the enemy lineup for stage %d"), StageNumber);
	}
}

bool UEGRunDirectorSubsystem::CanEditBoard() const
{
	return CurrentPhase == EEGRunPhase::Preparation && CanTradeShop();
}

bool UEGRunDirectorSubsystem::CanTradeShop() const
{
	return !bChanging && !bCombatQueued && (CurrentPhase == EEGRunPhase::Preparation || CurrentPhase == EEGRunPhase::Combat) &&
		   GetWorld() && !GetWorld()->bIsTearingDown &&
		   !GetWorld()->IsPaused() && GetWorld()->GetNetMode() == NM_Standalone;
}

bool UEGRunDirectorSubsystem::BeginCombat()
{
	if (!CanEditBoard() || !Rules || !Resources->IsReady())
	{
		return false;
	}
	TGuardValue<bool> Scope(bChanging, true);
	const auto Before = Economy->Snapshot();
	auto Candidate = Before;
	if (!UEGEconomySubsystem::PlanOverflow(*Rules, Candidate))
	{
		return false;
	}
	if (Candidate.Party.Count(EEGLocation::Board) == 0)
	{
		if (Battle->RoundId().IsValid() || !Economy->Install(FKey(), *Rules, RunIdentity, Candidate))
		{
			return false;
		}
		const auto Receipt = Battle->EmptyDefeat(FKey(), StageNumber);
		Settle(Receipt);
		OnEmptyBoardForfeit.Broadcast(Receipt.RoundId);
		return true;
	}
	// The same accepted request covers the HUD, keyboard and automatic timeout.
	// Do not install inventory, consume encounter RNG or start the clock while waiting.
	if (CombatReadiness.IsBound() && !CombatReadiness.Execute())
	{
		bCombatQueued = true;
		return true;
	}
	TArray<FEGUnitSpec> Enemies;
	auto Random = EncounterRandom;
	if (!Battle->PlanEncounter(*Rules, StageNumber, CorruptionValue, Candidate.Party, Random, Enemies) ||
		!Battle->Queue(FKey(), Enemies))
	{
		return false;
	}
	if (!Economy->Install(FKey(), *Rules, RunIdentity, Candidate))
	{
		Battle->Clear(FKey());
		RefreshEncounter();
		return false;
	}
	if (!Battle->Start(FKey(), StageNumber))
	{
		Battle->Clear(FKey());
		if (!Economy->Install(FKey(), *Rules, RunIdentity, Before))
		{
			Fail(TEXT("Battle grant rollback failed"));
		}
		else
		{
			RefreshEncounter();
		}
		return false;
	}
	EncounterRandom = Random;
	ChangePhase(EEGRunPhase::Combat);
	return true;
}

bool UEGRunDirectorSubsystem::Concede()
{
	if (bChanging || CurrentPhase != EEGRunPhase::Combat || !Battle->Running())
	{
		return false;
	}
	Battle->Forfeit(FKey());
	return CurrentPhase == EEGRunPhase::Settlement;
}

void UEGRunDirectorSubsystem::ReceiveResult(const FEGRoundReceipt& Result)
{
	if (bChanging || CurrentPhase != EEGRunPhase::Combat || !Result.RoundId.IsValid() ||
		Result.RoundId != Battle->RoundId() || Result.Stage != StageNumber)
	{
		return;
	}
	TGuardValue<bool> Guard(bChanging, true);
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
	return int32(FMath::Clamp<int64>(int64(CorruptionValue) + Pending.CorruptionChange, 0,
									 EGGameData::Balance().MaxCorruption));
}

bool UEGRunDirectorSubsystem::FinishSettlement(FGuid RoundId)
{
	if (bChanging || CurrentPhase != EEGRunPhase::Settlement || !RoundId.IsValid() || RoundId != Pending.RoundId ||
		RoundId != Battle->RoundId())
	{
		return false;
	}
	TGuardValue<bool> Guard(bChanging, true);
	const auto* Row = Rules->Stage(StageNumber);
	auto Inventory = Economy->Snapshot();
	auto Rewards = RewardsService->Read();
	const int32 Limit = EGGameData::Balance().MaxCorruption;
	const int32 After = ProjectedCorruption();
	const bool bFinal = StageNumber == UEGRunDataAsset::StageCount;
	const bool bEnds = bFinal || After >= Limit;
	const bool bReward = !bEnds && (Row->bOfferRoute || Row->bOfferSignet);
	FEGRewardOffer Offer;
	if (!UEGEconomySubsystem::Credit(Inventory, Pending.Gold) ||
		!UEGEconomySubsystem::Credit(Inventory, Pending.TotalBonusGold() - Pending.PaidGold))
	{
		return false;
	}
	for (const auto& Bonus : Pending.BonusGold)
	{
		if (!Rewards.Acquired.Contains(Bonus.Key) && Rewards.Route != Bonus.Key)
		{
			continue;
		}
		int32& Earned = Rewards.GoldEarned.FindOrAdd(Bonus.Key);
		if (Bonus.Value > MAX_int32 - Earned)
		{
			return false;
		}
		Earned += Bonus.Value;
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
	if (!Economy->Install(FKey(), *Rules, RunIdentity, Inventory))
	{
		return false;
	}
	RewardsService->Publish(FKey(), Rewards, Offer);
	Pending.CorruptionChange = After - CorruptionValue;
	CorruptionValue = After;
	History.Add(Pending);
	Battle->Clear(FKey());
	if (bEnds)
	{
		bVictory = bFinal && Pending.bWon && After < Limit;
		ChangePhase(EEGRunPhase::Finished);
	}
	else if (bReward)
	{
		if (Row->bOfferRoute)
		{
			FinalCheckpoint = Capture();
		}
		ChangePhase(EEGRunPhase::Reward);
	}
	else
	{
		++StageNumber;
		ChangePhase(EEGRunPhase::Preparation);
	}
	return true;
}

bool UEGRunDirectorSubsystem::Advance(FEGInventory Next, FEGStigmataSnapshot Rewards)
{
	if (!UEGEconomySubsystem::PlanStage(*Rules, StageNumber + 1, CorruptionValue, Next) ||
		!Economy->Install(FKey(), *Rules, RunIdentity, Next))
	{
		return false;
	}
	RewardsService->Publish(FKey(), MoveTemp(Rewards));
	++StageNumber;
	ChangePhase(EEGRunPhase::Preparation);
	return true;
}

bool UEGRunDirectorSubsystem::Choose(FName Id, int64 OfferRevision)
{
	if (bChanging || CurrentPhase != EEGRunPhase::Reward || GetWorld()->IsPaused())
	{
		return false;
	}
	TGuardValue<bool> Guard(bChanging, true);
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
	if (!Rules || !Candidate.RunId.IsValid() || Candidate.RunId != RunIdentity || Candidate.Campaign != Rules ||
		Candidate.Stage != UEGRunDataAsset::StageCount - 1 || !Rules->Stage(Candidate.Stage)->bOfferRoute ||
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
	TSet<FGuid> Rounds;
	int32 Rebuilt = Rules->StartingCorruption;
	int32 ExpectedClaims = 0;
	int64 ExpectedRefreshes = 0;
	TMap<FName, int32> Earned;
	TMap<FName, int32> ClaimedAfter;
	for (int32 I = 0; I < Candidate.History.Num(); ++I)
	{
		const auto& Result = Candidate.History[I];
		if (Result.bEmptyBoard &&
			(Result.bWon || Result.Time != 0.f || Result.Survivors || Result.Fallen || !Result.BonusGold.IsEmpty() ||
			 !Result.Totals.IsEmpty() || !Result.RewardStats.IsEmpty() || !Result.RewardContributions.IsEmpty()))
		{
			return false;
		}
		if (!Result.RoundId.IsValid() || Rounds.Contains(Result.RoundId) || Result.Stage != I + 1)
		{
			return false;
		}
		const auto* Row = Rules->Stage(Result.Stage);
		if (!Row || !FMath::IsFinite(Result.Time) || Result.Time < 0.f || Result.Gold != Row->Income ||
			Result.PaidGold < 0 || Result.TotalBonusGold() < Result.PaidGold || Result.Survivors < 0 || Result.Fallen < 0)
		{
			return false;
		}
		for (const auto& Bonus : Result.BonusGold)
		{
			// Unit passives can also pay out. Only reward sources enter the signet ledger.
			if (!Rules->Reward(Bonus.Key))
			{
				continue;
			}
			if (!ClaimedAfter.Contains(Bonus.Key))
			{
				return false;
			}
			int32& Amount = Earned.FindOrAdd(Bonus.Key);
			if (Bonus.Value > MAX_int32 - Amount)
			{
				return false;
			}
			Amount += Bonus.Value;
		}
		for (const auto& Item : Result.RewardStats)
		{
			if (!ClaimedAfter.Contains(Item.Key))
			{
				return false;
			}
		}
		const int32 After =
			int32(FMath::Clamp<int64>(int64(Rebuilt) + (Result.bWon ? -1ll : 1ll) * Row->CorruptionDelta, 0,
									  EGGameData::Balance().MaxCorruption));
		if (After >= EGGameData::Balance().MaxCorruption || Result.CorruptionChange != After - Rebuilt)
		{
			return false;
		}
		if (Row->bOfferSignet && !Row->bOfferRoute)
		{
			if (!Candidate.Stigmata.Acquired.IsValidIndex(ExpectedClaims))
			{
				return false;
			}
			const auto Id = Candidate.Stigmata.Acquired[ExpectedClaims++];
			const auto* Reward = Rules->Reward(Id);
			if (!Reward || Result.Stage > Reward->LastOfferStage)
			{
				return false;
			}
			ClaimedAfter.Add(Id, Result.Stage);
			if (Reward->Grant == EEGRunGrant::Currency)
			{
				Earned.Add(Id, Reward->GrantAmount);
				ExpectedRefreshes += Reward->ExtraRefreshes;
			}
		}
		Rebuilt = After;
		Rounds.Add(Result.RoundId);
	}
	const auto Cost = EGGameData::Balance().RefreshCost;
	for (const auto& Savings : Candidate.Stigmata.RefreshSavings)
	{
		const auto* Reward = Rules->Reward(Savings.Key);
		const auto* Claimed = ClaimedAfter.Find(Savings.Key);
		if (!Claimed || !Reward || Reward->ExtraRefreshes <= 0 || Cost <= 0 || Savings.Value % Cost != 0 ||
			Savings.Value / Cost > int64(Candidate.Stage - *Claimed) * Reward->ExtraRefreshes)
		{
			return false;
		}
	}
	return ExpectedClaims == Candidate.Stigmata.Acquired.Num() && Rebuilt == Candidate.Corruption &&
		   ExpectedRefreshes == Candidate.Inventory.Wallet.BonusRefreshes &&
		   Earned.OrderIndependentCompareEqual(Candidate.Stigmata.GoldEarned);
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
	TGuardValue<bool> Guard(bChanging, true);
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
	ChangePhase(EEGRunPhase::Reward);
	return true;
}

bool UEGRunDirectorSubsystem::Restart(int32 NewSeed)
{
	if (bChanging || CurrentPhase != EEGRunPhase::Finished || !Rules)
	{
		return false;
	}
	const auto* Campaign = Rules.Get();
	StopRun();
	return BeginRun(*Campaign, NewSeed);
}

void UEGRunDirectorSubsystem::RestoreSpeed()
{
	if (PreviousDilation.IsSet() && GetWorld() && GetWorld()->GetWorldSettings())
	{
		GetWorld()->GetWorldSettings()->SetTimeDilation(PreviousDilation.GetValue());
	}
	PreviousDilation.Reset();
}

void UEGRunDirectorSubsystem::Tick(float DeltaSeconds)
{
	if (bChanging || !Rules || GetWorld()->IsPaused() || GetWorld()->bIsTearingDown)
	{
		return;
	}
	if (bCombatQueued)
	{
		if (CombatReadiness.IsBound() && !CombatReadiness.Execute())
		{
			return;
		}
		bCombatQueued = false;
		if (!BeginCombat())
		{
			Fail(TEXT("Queued combat could not start"));
		}
		return;
	}
	if (CurrentPhase == EEGRunPhase::Combat && GetWorld()->GetSubsystem<UEGBattleSubsystem>()->Suspended())
	{
		return;
	}
	if (CurrentPhase != EEGRunPhase::Preparation && CurrentPhase != EEGRunPhase::Combat &&
		CurrentPhase != EEGRunPhase::Settlement)
	{
		return;
	}
	const auto* Settings = GetWorld()->GetWorldSettings();
	const float Rate = Settings ? Settings->GetEffectiveTimeDilation() : 1.f;
	if (CurrentPhase == EEGRunPhase::Settlement && GEngine &&
		Clock.Time() < EGGameData::Balance().TotalSettlementSeconds())
	{
		// Defer only the ordinary periodic sweep for one frame during the finite presentation.
		GEngine->DelayGarbageCollection();
	}
	const bool bExpired = Clock.Advance(DeltaSeconds / FMath::Max(.001f, Rate));
	const auto View = Time();
	const bool bBeginOvertime = View.bOvertime && View.Speed > 1.f && !PreviousDilation.IsSet() && Settings;
	if (bBeginOvertime)
	{
		PreviousDilation = Settings->TimeDilation;
		GetWorld()->GetWorldSettings()->SetTimeDilation(PreviousDilation.GetValue() * View.Speed);
	}
	const int32 NewSecond = FMath::CeilToInt(View.Remaining);
	if (bBeginOvertime || DisplayedSecond != NewSecond)
	{
		DisplayedSecond = NewSecond;
		const auto ClockPhase = CurrentPhase;
		OnClockChanged.Broadcast(View);
		if (CurrentPhase != ClockPhase)
		{
			return;
		}
	}
	if (CurrentPhase == EEGRunPhase::Settlement && Clock.Time() >= EGGameData::Balance().TotalSettlementSeconds())
	{
		if (!FinishSettlement(Pending.RoundId))
		{
			Fail(TEXT("Settlement publication rejected"));
		}
	}
	else if (bExpired && CurrentPhase == EEGRunPhase::Combat)
	{
		if (!Concede())
		{
			Fail(TEXT("Combat timeout could not settle"));
		}
	}
	else if (bExpired && CurrentPhase == EEGRunPhase::Preparation)
	{
		if (!BeginCombat())
		{
			Fail(TEXT("Failed to commit preparation timeout"));
		}
	}
}

TStatId UEGRunDirectorSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UEGRunDirectorSubsystem, STATGROUP_Tickables);
}
