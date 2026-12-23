#include "Combat/EGBattleSubsystem.h"

#include "Board/EGBoardNavigationSubsystem.h"
#include "Board/EGChessBoard.h"
#include "Board/EGChessUnit.h"
#include "Board/EGUnitSpawnBatch.h"
#include "Combat/EGUnitAIComponent.h"
#include "Combat/EGCombatObject.h"
#include "Engine/World.h"
#include "Run/EGEconomySubsystem.h"
#include "Run/EGRunDirectorSubsystem.h"
#include "EGGameplayTags.h"
#include "GAS/EGCombatEffects.h"

bool UEGBattleSubsystem::Queue(TEGWriteKey<UEGRunDirectorSubsystem>, TArray<FEGUnitSpec> Enemies)
{
	if (Running() || Queued.Num() || Participants.Num() || Enemies.Num() == 0)
	{
		return false;
	}
	const auto Valid = [](const FEGUnitSpec& Spec)
	{
		const auto* Grants = Spec.Definition ? Spec.Definition->AbilitySet.Get() : nullptr;
		return Grants && Grants->Matches(*Spec.Definition) && Grants->CanGrant();
	};
	for (auto* Unit : GetWorld()->GetSubsystem<UEGEconomySubsystem>()->BoardUnits())
	{
		if (!Unit || !Valid(Unit->Spec()))
		{
			return false;
		}
	}
	for (const auto& Enemy : Enemies)
	{
		if (Enemy.Team != EEGTeam::Enemies || !Valid(Enemy))
		{
			return false;
		}
	}
	if (!PrepareEncounter(Enemies))
	{
		return false;
	}
	Queued = MoveTemp(Enemies);
	return true;
}

bool UEGBattleSubsystem::Activate(AEGChessUnit& Unit, FEGUnitSpec Spec)
{
	auto* Grid = GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->Board();
	if (!Grid || !Running() || !IsValid(&Unit))
	{
		return false;
	}
	Spec.RoundId = CurrentRound;
	Unit.OnLeaving.AddUObject(this, &UEGBattleSubsystem::HandleLeaving);
	Unit.StartRound(TEGWriteKey<UEGBattleSubsystem>(), Spec, Grid->CellToWorld(Spec.Cell));
	// StartRound broadcasts OnChanged. Never grant a set to a departed avatar.
	if (!IsValid(&Unit) || !Running() || CurrentRound != Spec.RoundId || Unit.Round() != Spec.RoundId)
	{
		return false;
	}
	if (Spec.Id == Spec.CreditId)
	{
		auto& Entry = Totals.FindOrAdd(Spec.Id);
		Entry.RosterId = Spec.Id;
		Entry.UnitTag = Spec.Definition->HeroTag;
		Entry.DisplayName = Spec.Definition->DisplayName;
		Entry.Team = Spec.Team;
	}
	if (!GrantRewards(Unit, true))
	{
		return false;
	}
	const auto* Set = Spec.Definition->AbilitySet.Get();
	if (!Set || !Unit.GrantSet(TEGWriteKey<UEGBattleSubsystem>(), *Set, true))
	{
		return false;
	}
	if (Spec.bEliteCopy && !Spec.OwnerId.IsValid())
	{
		const auto* Run = GetWorld()->GetSubsystem<UEGRunDirectorSubsystem>()->Run();
		if (!Run || !Run->CopyAbilitySet ||
			!Unit.GrantSet(TEGWriteKey<UEGBattleSubsystem>(), *Run->CopyAbilitySet, true))
		{
			return false;
		}
	}
	return GrantRewards(Unit, false);
}

bool UEGBattleSubsystem::Start(TEGWriteKey<UEGRunDirectorSubsystem>, int32 StageNumber)
{
	check(!CurrentRound.IsValid() && Queued.Num() == Temporary.Num() && Queued.Num() > 0);
	CurrentRound = FGuid::NewGuid();
	Number = StageNumber;
	CombatRandom.Initialize(GetWorld()->GetSubsystem<UEGRunDirectorSubsystem>()->Seed() ^ (StageNumber * 13331));
	Totals.Reset();
	RewardContributions.Reset();
	RoundGold.Reset();
	PaidGold = 0;
	bResolving = false;
	bPaused = false;
	bCheckVictory = false;
	Seconds = 0.f;
	TGuardValue<bool> Preparing(bOpening, true);
	if (!CollectRewards())
	{
		return false;
	}
	auto Allies = GetWorld()->GetSubsystem<UEGEconomySubsystem>()->BoardUnits();
	for (auto* Ally : Allies)
	{
		Participants.Add(Ally);
	}
	Participants.Append(Temporary);
	for (auto* Ally : Allies)
	{
		if (!IsValid(Ally) || !Activate(*Ally, Ally->Spec()))
		{
			return false;
		}
	}
	for (int32 I = 0; I < Queued.Num(); ++I)
	{
		if (!Temporary.IsValidIndex(I) || !IsValid(Temporary[I]) || Temporary[I]->Id() != Queued[I].Id ||
			!Activate(*Temporary[I], Queued[I]))
		{
			return false;
		}
	}
	Queued.Reset();
	// All targets and their attributes must exist before a passive inspects or changes the teams.
	const auto Opening = Participants;
	for (AEGChessUnit* Unit : Opening)
	{
		if (IsValid(Unit) && Unit->IsFighting() && !Unit->ActivateSets(TEGWriteKey<UEGBattleSubsystem>()))
		{
			return false;
		}
	}
	for (AEGChessUnit* Unit : Opening)
	{
		if (IsValid(Unit) && Unit->IsFighting())
		{
			OnEntered.Broadcast(*Unit);
		}
	}
	return true;
}

FGuid UEGBattleSubsystem::RequestInterlude(AEGChessUnit& Actor, FGameplayTag Cue)
{
	if (!Running() || bPaused || !Actor.IsFighting() || Actor.Round() != CurrentRound || !Cue.IsValid() ||
		GetWorld()->IsPaused() || !OnBeginInterlude.IsBound())
	{
		return {};
	}
	const FGuid Token = FGuid::NewGuid();
	Interlude = Token;
	SetSuspended(true);
	if (!OnBeginInterlude.Execute(Token, Actor, Cue))
	{
		ReleaseInterlude(Token);
	}
	return Interlude == Token ? Token : FGuid();
}

bool UEGBattleSubsystem::ReleaseInterlude(FGuid Token)
{
	if (!Token.IsValid() || Token != Interlude)
	{
		return false;
	}
	Interlude.Invalidate();
	SetSuspended(false);
	OnEndInterlude.Broadcast(Token);
	return true;
}

void UEGBattleSubsystem::SetSuspended(bool bSuspended)
{
	bPaused = bSuspended;
	if (auto* Nav = GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>())
	{
		Nav->Halt(bSuspended);
	}
}

void UEGBattleSubsystem::HandleLeaving(AEGChessUnit& Unit)
{
	Pipeline.RemoveOwner(Unit);
	Participants.Remove(&Unit);
	Temporary.Remove(&Unit);
	bCheckVictory = true;
}

AEGChessUnit* UEGBattleSubsystem::FindUnit(FGuid Id) const
{
	for (AEGChessUnit* Unit : Participants)
	{
		if (IsValid(Unit) && Unit->Id() == Id)
		{
			return Unit;
		}
	}
	return nullptr;
}

TArray<AEGChessUnit*> UEGBattleSubsystem::Team(EEGTeam Side, bool bOnlyLiving) const
{
	TArray<AEGChessUnit*> Members;
	for (AEGChessUnit* Unit : Participants)
	{
		if (IsValid(Unit) && Unit->Team() == Side && (!bOnlyLiving || Unit->IsFighting()))
		{
			Members.Add(Unit);
		}
	}
	return Members;
}

AEGChessUnit* UEGBattleSubsystem::Nearest(const AEGChessUnit& Source, EEGTeam Side, bool bIncludeSource) const
{
	double Best = DBL_MAX;
	AEGChessUnit* Result = nullptr;
	for (AEGChessUnit* Unit : Participants)
	{
		if (!IsValid(Unit) || !Unit->CanBeTargeted() || (!bIncludeSource && &Source == Unit) || Unit->Team() != Side)
		{
			continue;
		}
		const auto D = FVector::DistSquared2D(Unit->GroundPosition(), Source.GroundPosition());
		if (D < Best)
		{
			Best = D;
			Result = Unit;
		}
	}
	return Result;
}

AEGChessUnit* UEGBattleSubsystem::SpawnSummon(AEGChessUnit& Owner, UEGHeroDataAsset& Definition, FIntPoint Preferred,
											  TOptional<FEGStatBlock> Overrides)
{
	if (!Running() || !Owner.IsFighting() || Owner.Round() != CurrentRound || !Participants.Contains(&Owner))
	{
		return nullptr;
	}
	auto* Nav = GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>();
	auto* Grid = Nav->Board();
	if (!Grid || !Grid->IsCell(Preferred))
	{
		return nullptr;
	}
	FEGUnitSpec Spec;
	Spec.Id = FGuid::NewGuid();
	Spec.OwnerId = Owner.Id();
	Spec.CreditId = Owner.Spec().CreditId;
	Spec.Team = Owner.Team();
	Spec.Level = Owner.Spec().Level;
	Spec.Definition = &Definition;
	Spec.bInheritsVitals = Spec.bInheritsAttack = Overrides.IsSet();
	Spec.Stats = Overrides.Get(Definition.EvaluateStats(Spec.Level));
	int32 Best = MAX_int32;
	for (int32 Y = 0; Y < Grid->Rows; ++Y)
	{
		for (int32 X = 0; X < Grid->Columns; ++X)
		{
			const FIntPoint Candidate(X, Y);
			const int32 Cost = (Preferred - Candidate).SizeSquared();
			if (Cost < Best && Nav->Allows(Owner.Team(), Grid->CellToWorld(Candidate), Owner.Radius()) &&
				Nav->IsOpen(Candidate))
			{
				Spec.Cell = Candidate;
				Best = Cost;
			}
		}
	}
	if (Best == MAX_int32)
	{
		return nullptr;
	}
	const FGuid ExpectedRound = CurrentRound;
	FEGUnitSpawnBatch Batch(*Grid);
	auto* Unit = Batch.Spawn(Spec);
	// Spawn observers can retire the owner or the round before the new actor
	// has a membership or a GAS lease. The batch owns it until both succeed.
	if (!Unit || CurrentRound != ExpectedRound || !Running() || !IsValid(&Owner) || !Owner.IsFighting() ||
		Owner.Round() != ExpectedRound || !Participants.Contains(&Owner))
	{
		return nullptr;
	}
	Temporary.Add(Unit);
	Participants.Add(Unit);
	if (!Activate(*Unit, Spec) || !IsValid(Unit) || !Unit->ActivateSets(TEGWriteKey<UEGBattleSubsystem>()) ||
		!IsValid(Unit) || !Running() || CurrentRound != ExpectedRound || Unit->Round() != ExpectedRound)
	{
		return nullptr;
	}
	Batch.Commit();
	OnEntered.Broadcast(*Unit);
	return IsValid(Unit) && Running() && CurrentRound == ExpectedRound && Unit->Round() == ExpectedRound
			   ? Unit
			   : nullptr;
}

void UEGBattleSubsystem::Tick(float DeltaTime)
{
	if (!Running() || bPaused || !FMath::IsFinite(DeltaTime) || DeltaTime <= 0.f)
	{
		return;
	}
	// A listener can leave the battle and start another one on this same
	// subsystem. Never spend any remaining work of this frame on that round.
	const FGuid FrameRound = CurrentRound;
	const auto CanContinue = [&]() { return CurrentRound == FrameRound && Running() && !bPaused; };
	Seconds += DeltaTime;
	OnSimulationStep.Broadcast(DeltaTime);
	if (!CanContinue())
	{
		return;
	}
	const TArray<TObjectPtr<AEGCombatObject>, TInlineAllocator<16>> ObjectsForFrame(RoundObjects);
	for (AEGCombatObject* Object : ObjectsForFrame)
	{
		if (IsValid(Object))
		{
			Object->Advance(TEGWriteKey<UEGBattleSubsystem>(), DeltaTime);
			if (!CanContinue())
			{
				return;
			}
		}
	}
	RoundObjects.RemoveAll([](const auto& Object) { return !IsValid(Object); });
	// Decide on a snapshot. Abilities can add summons and remove actors during their own activation.
	const TArray<TObjectPtr<AEGChessUnit>, TInlineAllocator<24>> Frame(Participants);
	for (AEGChessUnit* Unit : Frame)
	{
		if (IsValid(Unit) && Unit->IsFighting())
		{
			Unit->Brain()->Decide(*this, DeltaTime);
			if (!CanContinue())
			{
				return;
			}
		}
	}
	if (!bCheckVictory)
	{
		return;
	}
	bCheckVictory = false;
	bool bPlayer = false, bOpponent = false;
	for (AEGChessUnit* Unit : Participants)
	{
		if (!IsValid(Unit) || !Unit->IsFighting() || Unit->Spec().OwnerId.IsValid())
		{
			continue;
		}
		if (Unit->Team() == EEGTeam::Allies)
		{
			bPlayer = true;
		}
		else
		{
			bOpponent = true;
		}
	}
	const bool bWon = bPlayer && !bOpponent;
	const auto LastDefeat = bWon ? LastFallenEnemy : LastFallenAlly;
	LastFallenAlly.Reset();
	LastFallenEnemy.Reset();
	if (!bPlayer || !bOpponent)
	{
		Resolve(bWon, LastDefeat);
	}
}

FEGRoundReceipt UEGBattleSubsystem::EmptyDefeat(TEGWriteKey<UEGRunDirectorSubsystem>, int32 Stage)
{
	// No formation or GAS grants are needed. Retain the identity through the normal settlement.
	check(!CurrentRound.IsValid());
	Cleanup();
	bResolving = true;
	CurrentRound = FGuid::NewGuid();
	Number = Stage;
	FEGRoundReceipt Receipt;
	Receipt.Stage = Number;
	Receipt.RoundId = CurrentRound;
	Receipt.bWon = false;
	Receipt.bEmptyBoard = true;
	OnResolved.Broadcast(Receipt);
	return Receipt;
}

void UEGBattleSubsystem::Forfeit(TEGWriteKey<UEGRunDirectorSubsystem>)
{
	if (Running())
	{
		Resolve(false);
	}
}

void UEGBattleSubsystem::Resolve(bool bWon, TOptional<FVector> LastDefeat)
{
	if (!Running())
	{
		return;
	}
	const FGuid Finishing = CurrentRound;
	bResolving = true;
	ReleaseInterlude(Interlude);
	if (CurrentRound != Finishing)
	{
		return;
	}
	ClearObjects();
	if (CurrentRound != Finishing)
	{
		return;
	}
	FEGRoundReceipt Result;
	Result.RoundId = Finishing;
	Result.Stage = Number;
	Result.bWon = bWon;
	if (LastDefeat.IsSet())
	{
		Result.bFinalElimination = true;
		Result.LastDefeatPoint = LastDefeat.GetValue();
	}
	Result.Time = Seconds;
	Result.Totals = Totals;
	Result.RewardContributions = RewardContributions;
	Result.RewardStats = RewardStats;
	Result.BonusGold = RoundGold;
	Result.PaidGold = PaidGold;
	const auto Frame = Participants;
	for (AEGChessUnit* Unit : Frame)
	{
		if (!IsValid(Unit))
		{
			continue;
		}
		if (Unit->Team() == EEGTeam::Allies && !Unit->Spec().OwnerId.IsValid())
		{
			if (Unit->IsFighting())
			{
				++Result.Survivors;
			}
			else
			{
				++Result.Fallen;
			}
		}
		Unit->FinishRound(TEGWriteKey<UEGBattleSubsystem>());
		if (CurrentRound != Finishing)
		{
			return;
		}
	}
	OnResolved.Broadcast(Result);
}

void UEGBattleSubsystem::Cleanup()
{
	bResolving = true;
	ReleaseInterlude(Interlude);
	ClearObjects();
	SetSuspended(false);
	for (AEGChessUnit* Unit : Participants)
	{
		if (IsValid(Unit))
		{
			Unit->OnLeaving.RemoveAll(this);
		}
	}
	const auto Frame = MoveTemp(Participants);
	for (AEGChessUnit* Unit : Frame)
	{
		if (IsValid(Unit))
		{
			Unit->FinishRound(TEGWriteKey<UEGBattleSubsystem>());
		}
	}
	auto Old = MoveTemp(Temporary);
	for (AEGChessUnit* Unit : Old)
	{
		if (IsValid(Unit))
		{
			Unit->Destroy();
		}
	}
	Queued.Reset();
	Pipeline.Reset();
	Totals.Reset();
	RewardContributions.Reset();
	RoundGold.Reset();
	ActiveIds.Reset();
	ActiveRewards.Reset();
	RewardOrder.Reset();
	SharedProcs.Reset();
	RewardStats.Reset();
	CurrentRound.Invalidate();
	LastFallenAlly.Reset();
	LastFallenEnemy.Reset();
	bResolving = false;
	bCheckVictory = false;
	Seconds = 0.f;
	Number = 0;
}

void UEGBattleSubsystem::Clear(TEGWriteKey<UEGRunDirectorSubsystem>)
{
	Cleanup();
}

void UEGBattleSubsystem::Deinitialize()
{
	OnSimulationStep.Clear();
	OnCombatResolved.Clear();
	OnAction.Clear();
	OnEntered.Clear();
	OnEliminated.Clear();
	OnResolved.Clear();
	Cleanup();
	OnBeginInterlude.Unbind();
	OnEndInterlude.Clear();
	Super::Deinitialize();
}

TStatId UEGBattleSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UEGBattleSubsystem, STATGROUP_Tickables);
}
