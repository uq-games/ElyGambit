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
#include "Run/EGRunPublication.h"
#include "Run/EGRunResourceSubsystem.h"

void UEGRunDirectorSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Collection.InitializeDependency<UEGBoardNavigationSubsystem>();
	Economy = Collection.InitializeDependency<UEGEconomySubsystem>();
	RewardsService = Collection.InitializeDependency<UEGStigmataSubsystem>();
	Battle = Collection.InitializeDependency<UEGBattleSubsystem>();
	Resources = Collection.InitializeDependency<UEGRunResourceSubsystem>();
	Economy->OnDeploymentChanged.AddUObject(this, &ThisClass::DeploymentChanged);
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
		Economy->OnDeploymentChanged.RemoveAll(this);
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
	if (bChanging)
	{
		bStopRequested = Rules != nullptr;
		return;
	}
	RetireRun();
}

void UEGRunDirectorSubsystem::RetireRun()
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
	bStopRequested = false;
}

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
	const FGuid Ticket = RunIdentity;
	ChangePhase(EEGRunPhase::Loading);
	// A phase observer can retire this run synchronously, before streaming even starts.
	if (RunIdentity != Ticket)
	{
		return false;
	}
	auto Ready = FEGResourcesReady::CreateUObject(this, &ThisClass::Loaded, Ticket);
	if (!Resources->Request(Campaign, MoveTemp(Ready), bBlocking))
	{
		Fail(TEXT("Could not start campaign resource request"));
	}
	return RunIdentity == Ticket;
}

void UEGRunDirectorSubsystem::Loaded(bool bReady, FGuid ExpectedRun)
{
	if (ExpectedRun != RunIdentity || CurrentPhase != EEGRunPhase::Loading || !Rules)
	{
		return;
	}
	FEGInventory Opening;
	if (!bReady || !UEGEconomySubsystem::PlanOpening(*Rules, InitialSeed, OpeningGold, Opening) ||
		!Economy->Install(FKey(), *Rules, RunIdentity, MoveTemp(Opening)))
	{
		Fail(TEXT("Opening inventory could not be created"));
		return;
	}
	FEGStigmataSnapshot Rewards;
	Rewards.Random.Initialize(InitialSeed ^ 0x1223F);
	RewardsService->Publish(FKey(), MoveTemp(Rewards));
	ChangePhase(EEGRunPhase::Opening);
	if (RunIdentity != ExpectedRun)
	{
		return;
	}
	if (OnOpeningRequested.IsBound())
	{
		OnOpeningRequested.Broadcast(ExpectedRun);
	}
	else
	{
		FinishOpening(ExpectedRun);
	}
}

void UEGRunDirectorSubsystem::Fail(const TCHAR* Reason)
{
	// A cancelled command has no failure to publish. Internal failures are
	// reported only at a rollback boundary, after releasing the old run.
	if (!Rules || bStopRequested)
	{
		return;
	}
	UE_LOG(LogTemp, Error, TEXT("Campaign transaction failed: %s"), Reason);
	RetireRun();
	OnFailure.Broadcast();
}

bool UEGRunDirectorSubsystem::FinishOpening(FGuid ExpectedRun)
{
	if (bChanging || ExpectedRun != RunIdentity || CurrentPhase != EEGRunPhase::Opening)
	{
		return false;
	}
	return ChangePhase(EEGRunPhase::Preparation);
}

bool UEGRunDirectorSubsystem::ChangePhase(EEGRunPhase Next)
{
	FPublication Guard(*this);
	if (Guard.Cancelled())
	{
		return false;
	}
	const auto Previous = CurrentPhase;
	CurrentPhase = Next;
	if (auto* Board = GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->Board())
	{
		Board->SetPlanning(false);
	}
	if (Next == EEGRunPhase::Preparation)
	{
		RefreshEncounter();
		if (Guard.Cancelled())
		{
			return false;
		}
	}
	Clock.Reset(Next, *Rules->Stage(StageNumber), EGGameData::Balance());
	DisplayedSecond = INDEX_NONE;
	OnPhaseChanged.Broadcast(Previous, Next);
	return !Guard.Cancelled();
}

void UEGRunDirectorSubsystem::DeploymentChanged()
{
	// The economy holds the publication guard through both notifications.
	if (bChanging && !bStopRequested && CurrentPhase == EEGRunPhase::Preparation)
	{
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
	return !bChanging && !bCombatQueued &&
		   (CurrentPhase == EEGRunPhase::Preparation || CurrentPhase == EEGRunPhase::Combat) && GetWorld() &&
		   !GetWorld()->bIsTearingDown && !GetWorld()->IsPaused() && GetWorld()->GetNetMode() == NM_Standalone;
}

bool UEGRunDirectorSubsystem::BeginCombat()
{
	if (!CanEditBoard() || !Rules || !Resources->IsReady())
	{
		return false;
	}
	FPublication Scope(*this);
	auto Candidate = Economy->Snapshot();
	if (!UEGEconomySubsystem::PlanOverflow(*Rules, Candidate))
	{
		return false;
	}
	if (Candidate.Party.Count(EEGLocation::Board) == 0)
	{
		if (Battle->RoundId().IsValid() || !Economy->Install(FKey(), *Rules, RunIdentity, MoveTemp(Candidate)))
		{
			return false;
		}
		const auto Receipt = Battle->EmptyDefeat(FKey(), StageNumber);
		if (Scope.Cancelled())
		{
			return false;
		}
		Settle(Receipt);
		if (!Scope.Cancelled())
		{
			OnEmptyBoardForfeit.Broadcast(Receipt.RoundId);
		}
		return !Scope.Cancelled();
	}
	// The same accepted request covers the HUD, keyboard and automatic timeout.
	// Do not install inventory, consume encounter RNG or start the clock while waiting.
	const bool bReady = !CombatReadiness.IsBound() || CombatReadiness.Execute();
	if (Scope.Cancelled())
	{
		return false;
	}
	bCombatQueued = !bReady;
	return bCombatQueued || CommitCombat(MoveTemp(Candidate));
}

void UEGRunDirectorSubsystem::PollQueuedCombat()
{
	FPublication Scope(*this);
	if (CombatReadiness.IsBound() && !CombatReadiness.Execute())
	{
		return;
	}
	// A readiness provider can cancel the run. A successful poll is the only
	// readiness decision for this tick, never dispatch the public command again.
	if (Scope.Cancelled() || !bCombatQueued)
	{
		return;
	}
	bCombatQueued = false;
	auto Candidate = Economy->Snapshot();
	if (!Resources->IsReady() || !UEGEconomySubsystem::PlanOverflow(*Rules, Candidate) ||
		!CommitCombat(MoveTemp(Candidate)))
	{
		Fail(TEXT("Queued combat could not start"));
	}
}

bool UEGRunDirectorSubsystem::CommitCombat(FEGInventory&& Candidate)
{
	check(bChanging && !bCombatQueued && CurrentPhase == EEGRunPhase::Preparation);
	TArray<FEGUnitSpec> Enemies;
	auto Random = EncounterRandom;
	if (!Battle->PlanEncounter(*Rules, StageNumber, CorruptionValue, Candidate.Party, Random, Enemies) ||
		!Battle->Queue(FKey(), MoveTemp(Enemies)) || bStopRequested)
	{
		return false;
	}
	auto Before = Economy->Snapshot();
	if (!Economy->Install(FKey(), *Rules, RunIdentity, MoveTemp(Candidate)))
	{
		if (!bStopRequested)
		{
			Battle->Clear(FKey());
			RefreshEncounter();
		}
		return false;
	}
	const bool bStarted = Battle->Start(FKey(), StageNumber);
	if (bStopRequested)
	{
		return false;
	}
	if (!bStarted)
	{
		Battle->Clear(FKey());
		if (!Economy->Install(FKey(), *Rules, RunIdentity, MoveTemp(Before)))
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
	return ChangePhase(EEGRunPhase::Combat);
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
		PollQueuedCombat();
		return;
	}
	if (CurrentPhase == EEGRunPhase::Combat && Battle->Suspended())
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
		const auto ClockRun = RunIdentity;
		const int32 ClockStage = StageNumber;
		OnClockChanged.Broadcast(View);
		// A listener may have restarted into the same phase or already queued
		// combat. Never apply the former clock's expiry to the replacement.
		if (RunIdentity != ClockRun || StageNumber != ClockStage || CurrentPhase != ClockPhase || bCombatQueued)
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
		if (!BeginCombat() && Rules)
		{
			Fail(TEXT("Failed to commit preparation timeout"));
		}
	}
}

TStatId UEGRunDirectorSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UEGRunDirectorSubsystem, STATGROUP_Tickables);
}
