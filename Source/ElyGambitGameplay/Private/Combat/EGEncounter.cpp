#include "Combat/EGBattleSubsystem.h"

#include "Board/EGBoardNavigationSubsystem.h"
#include "Board/EGChessBoard.h"
#include "Board/EGChessUnit.h"
#include "EGGameConfigDataAsset.h"
#include "Engine/World.h"

bool UEGBattleSubsystem::PlanEncounter(const UEGRunDataAsset& Run, int32 Stage, int32 Corruption,
									   const FEGPartySnapshot& Party, FRandomStream& Random,
									   TArray<FEGUnitSpec>& Out) const
{
	const auto* Row = Run.Stage(Stage);
	const auto* Formation = Run.Formation(Stage);
	const auto* Board = GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->Board();
	if (!Row || !Formation || !Board)
	{
		return false;
	}
	const auto& Rules = EGGameData::Balance();
	auto Stream = Random;
	auto SpawnPoints = Formation->Enemies;
	const int32 TierIndex = Rules.CorruptionTierIndex(Corruption);
	if (!Rules.CorruptionTiers.IsValidIndex(TierIndex))
	{
		return false;
	}
	const auto& Tier = Rules.CorruptionTiers[TierIndex];
	if (Row->Encounter != EEGEncounterType::Boss)
	{
		if (Corruption < Rules.LowCorruption && SpawnPoints.IsValidIndex(Formation->RemoveIndex))
		{
			SpawnPoints.RemoveAt(Formation->RemoveIndex);
		}
		if (Rules.HasReinforcements(Corruption))
		{
			SpawnPoints.Add(Formation->Extra);
		}
	}
	TArray<const FEGUnitRecord*> Candidates;
	for (const auto& Entry : Party.Records)
	{
		if (Entry.IsDeployed() && Entry.Hero())
		{
			Candidates.Add(&Entry);
		}
	}
	if (SpawnPoints.IsEmpty())
	{
		return false;
	}
	if (Candidates.IsEmpty() && SpawnPoints.ContainsByPredicate([](const FEGEncounterPosition& Point)
																{ return Point.Pawn == EEGEncounterPawn::Copy; }))
	{
		return false;
	}
	TArray<const FEGUnitRecord*> Pool = Candidates;
	TArray<FEGUnitSpec> Plan;
	TSet<FIntPoint> Occupied;
	for (const auto& Point : SpawnPoints)
	{
		if (!Board->IsCell(Point.Cell) || Point.Cell.Y < Board->Rows - Board->PlayerRows ||
			Occupied.Contains(Point.Cell))
		{
			return false;
		}
		Occupied.Add(Point.Cell);
	}

	for (const auto& Point : SpawnPoints)
	{
		FEGUnitSpec Enemy;
		Enemy.Id = Enemy.CreditId = FGuid::NewGuid();
		Enemy.Team = EEGTeam::Enemies;
		Enemy.Cell = Point.Cell;
		Enemy.Level = Row->Level;
		Enemy.bEliteCopy = Point.Pawn == EEGEncounterPawn::Copy;
		if (Enemy.bEliteCopy)
		{
			if (Pool.Num() == 0)
			{
				Pool = Candidates;
			}
			const int32 Pick = Stream.RandHelper(Pool.Num());
			const auto& Source = *Pool[Pick];
			Pool.RemoveAt(Pick);
			Enemy.Definition = Source.Hero();
			Enemy.bAwakened = Source.IsAwakened();
			const int32 Bonus = Rules.CopyBonus(Corruption);
			const int32 Upper = FMath::Max3(Source.Level, Rules.CopyLevelCap, Row->CopyMinimumLevel);
			Enemy.Level = int32(
				FMath::Clamp<int64>(int64(Source.Level) + Row->CopyExtraLevel + Bonus, Row->CopyMinimumLevel, Upper));
		}
		else
		{
			Enemy.Definition = Run.Enemies.FindRef(Point.Pawn);
		}
		if (!Enemy.Definition)
		{
			return false;
		}
		Enemy.Stats =
			Enemy.Definition->EvaluateStats(Enemy.Level, Enemy.bEliteCopy ? Row->CopyHealthScale : Row->HealthScale,
											Enemy.bEliteCopy ? Row->CopyAttackScale : Row->AttackScale);
		Tier.Apply(Enemy.Stats);
		if (!Enemy.IsValid())
		{
			return false;
		}
		Plan.Add(Enemy);
		if (Enemy.Definition->DeviceOffsets.IsEmpty())
		{
			continue;
		}
		const auto* Rule = Enemy.Definition->DeploymentRule.Get();
		if (!Rule)
		{
			return false;
		}
		TArray<FIntPoint> Available;
		for (int32 Y = Board->Rows - Board->PlayerRows; Y < Board->Rows; ++Y)
		{
			for (int32 X = 0; X < Board->Columns; ++X)
			{
				if (!Occupied.Contains({X, Y}))
				{
					Available.Emplace(X, Y);
				}
			}
		}
		TArray<FEGSubUnitPlacement> SubUnits;
		if (!Rule->GetDefaultObject<UEGDeploymentRule>()->Plan(Enemy.Cell, -1, Enemy.Definition->DeviceOffsets,
															   Available, SubUnits) ||
			SubUnits.Num() != Enemy.Definition->DeviceOffsets.Num())
		{
			return false;
		}
		for (const auto& Placement : SubUnits)
		{
			const int32 I = Placement.Slot;
			const auto Cell = Placement.Cell;
			if (!Available.Contains(Cell) || Occupied.Contains(Cell) || !Enemy.Definition->SummonUnits.IsValidIndex(I))
			{
				return false;
			}
			auto* Device = Enemy.Definition->SummonUnits[I].Get();
			if (!Device)
			{
				return false;
			}
			Occupied.Add(Cell);
			FEGUnitSpec Part = Enemy;
			Part.OwnerId = Enemy.Id;
			Part.Id = FGuid::NewGuid();
			Part.Definition = Device;
			Part.Cell = Cell;
			Part.Part = I;
			Part.bInheritsVitals = true;
			Part.Stats = Device->EvaluateStats(Part.Level);
			Tier.Apply(Part.Stats);
			Plan.Add(Part);
		}
	}
	Out = MoveTemp(Plan);
	Random = Stream;
	return true;
}

TConstArrayView<TObjectPtr<AEGChessUnit>> UEGBattleSubsystem::PreviewUnits() const
{
	if (CurrentRound.IsValid() || !Queued.IsEmpty())
	{
		return {};
	}
	return Temporary;
}

bool UEGBattleSubsystem::Preview(TEGWriteKey<UEGRunDirectorSubsystem>, TArray<FEGUnitSpec> Plan)
{
	if (CurrentRound.IsValid() || !Participants.IsEmpty() || !Queued.IsEmpty())
	{
		return false;
	}
	return PrepareEncounter(Plan);
}

bool UEGBattleSubsystem::PrepareEncounter(TArray<FEGUnitSpec>& Enemies)
{
	auto* Grid = GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->Board();
	if (!Grid || GetWorld()->bIsTearingDown)
	{
		return false;
	}
	TArray<TObjectPtr<AEGChessUnit>> Pending;
	TArray<AEGChessUnit*> Created;
	TMap<FGuid, FGuid> Continuity;
	for (const auto& Spec : Enemies)
	{
		const auto* Found = Temporary.FindByPredicate(
			[&](const AEGChessUnit* Piece)
			{
				return IsValid(Piece) && Piece->Mode() == EEGUnitMode::Preparation && Piece->Spec().Cell == Spec.Cell &&
					   Piece->Spec().Definition == Spec.Definition && Piece->Spec().Part == Spec.Part &&
					   !Pending.Contains(Piece);
			});
		auto* Unit = Found ? Found->Get() : SpawnTransient(Spec);
		if (!Unit || Spec.Team != EEGTeam::Enemies || !Spec.IsValid())
		{
			if (!Found && Unit)
			{
				Unit->Destroy();
			}
			for (auto* NewUnit : Created)
			{
				NewUnit->Destroy();
			}
			return false;
		}
		if (!Found)
		{
			Created.Add(Unit);
		}
		else
		{
			Continuity.Add(Spec.Id, Unit->Id());
		}
		Pending.Add(Unit);
	}
	Swap(Temporary, Pending);
	for (auto& Old : Pending)
	{
		if (IsValid(Old) && !Temporary.Contains(Old))
		{
			Old->Destroy();
		}
	}

	// Preserve owner, credit and part identity together when projected copies change in preparation.
	for (int32 Index = 0; Index < Enemies.Num(); ++Index)
	{
		auto& Spec = Enemies[Index];
		for (auto* Key : {&Spec.Id, &Spec.OwnerId, &Spec.CreditId})
		{
			if (const auto* Prior = Continuity.Find(*Key))
			{
				*Key = *Prior;
			}
		}
		auto* Unit = Temporary[Index].Get();
		const auto& Was = Unit->Spec();
		if (Was.Id != Spec.Id || Was.Level != Spec.Level || Was.OwnerId != Spec.OwnerId ||
			Was.CreditId != Spec.CreditId || Was.bAwakened != Spec.bAwakened || Was.bEliteCopy != Spec.bEliteCopy ||
			Was.Stats.Defense != Spec.Stats.Defense || Was.Stats.MaxHealth != Spec.Stats.MaxHealth ||
		    Was.Stats.AttackPower != Spec.Stats.AttackPower)
		{
			Unit->Prepare(TEGWriteKey<UEGBattleSubsystem>(), Spec, Grid->CellToWorld(Spec.Cell));
		}
	}
	return true;
}
