#include "EGRunDataAsset.h"
#include "Misc/DataValidation.h"

FName UEGRunDataAsset::StageId(int32 Number)
{
	return FName(*FString::Printf(TEXT("Campaign_%02d"), Number));
}

FPrimaryAssetId UEGRunDataAsset::GetPrimaryAssetId() const
{
	return FPrimaryAssetId(TEXT("Run"), GetFName());
}


const FEGCampaignStageRow* UEGRunDataAsset::Stage(int32 Number) const
{
    if (!CampaignStages || Number < 1 || Number > StageCount) return nullptr;
    return CampaignStages->FindRow<FEGCampaignStageRow>(StageId(Number), TEXT("Stage"), false);
}

const FEGEnemyFormationRow* UEGRunDataAsset::Formation(int32 Number) const
{
    const auto* StageRow = Stage(Number);
    return EnemyFormations && StageRow
        ? EnemyFormations->FindRow<FEGEnemyFormationRow>(StageRow->Formation, TEXT("Formation"), false) : nullptr;
}

const UEGStigmataDataAsset* UEGRunDataAsset::Reward(FName Id) const
{
    if (!StigmataCatalog) return nullptr;
    const auto* Row = StigmataCatalog->FindRow<FEGStigmataCatalogRow>(Id, TEXT("Reward"), false);
    return Row ? Row->Reward.Get() : nullptr;
}

TArray<FName> UEGRunDataAsset::RewardIds(bool bRoutes) const
{
    TArray<FName> Result;
    if (!StigmataCatalog) return Result;
    TMap<FName, int32> Order;
    StigmataCatalog->ForeachRow<FEGStigmataCatalogRow>(TEXT("Rewards"),
        [&](const FName& Id, const FEGStigmataCatalogRow& Row)
        {
            if (Row.Reward && (Row.Reward->RouteType == EEGRewardType::Route) == bRoutes)
            {
                Result.Add(Id);
                Order.Add(Id, Row.SortOrder);
            }
        });
    Result.Sort([&](FName A, FName B)
    {
        return Order[A] != Order[B] ? Order[A] < Order[B] : A.LexicalLess(B);
    });
    return Result;
}

bool UEGRunDataAsset::CheckCampaign(FString& Error) const
{
	Error.Reset();
	if (!CampaignStages || CampaignStages->GetRowStruct() != FEGCampaignStageRow::StaticStruct() ||
		!EnemyFormations || EnemyFormations->GetRowStruct() != FEGEnemyFormationRow::StaticStruct() ||
		CampaignStages->GetRowMap().Num() != StageCount)
	{
		Error = TEXT("Expected a seven-row campaign and a matching formation table.");
		return false;
	}

    if (!CopyAbilitySet || !CopyAbilitySet->Validate(Error))
    {
        if (Error.IsEmpty()) Error=TEXT("Missing elite copy ability set.");
        return false;
    }
    if (!StigmataCatalog || StigmataCatalog->GetRowStruct() != FEGStigmataCatalogRow::StaticStruct() ||
        StigmataCatalog->GetRowMap().Num() != 20 || RewardIds(false).Num() != 17 || RewardIds(true).Num() != 3)
    {
        Error = TEXT("Expected 17 signets and 3 final routes.");
        return false;
    }
    TSet<FGameplayTag> RewardTags;
    for (const auto& Entry : StigmataCatalog->GetRowMap())
    {
        const auto* Row = StigmataCatalog->FindRow<FEGStigmataCatalogRow>(Entry.Key, TEXT("Catalog"), false);
        if (!Row || !Row->Reward || !Row->Reward->Validate(Error) || Row->Weight <= 0 ||
            RewardTags.Contains(Row->Reward->StigmataTag))
        {
            Error = Entry.Key.ToString() + TEXT(" - invalid or duplicated reward. ") + Error;
            return false;
        }
        RewardTags.Add(Row->Reward->StigmataTag);
    }
    if (DisplayName.IsEmpty() || StartingGold < 0 || StartingCorruption < 0 || StartingCorruption >= 200 ||
        CardPool.IsEmpty() || StartingCards.IsEmpty() || RandomOpeningCards < 0 ||
        int64(StartingCards.Num()) + RandomOpeningCards > HandLimit ||
        RandomOpeningCards > CardPool.Num() - StartingCards.Num())
    {
        Error = TEXT("Invalid starting resources, hand limit or opening cards.");
        return false;
    }
    TSet<FGameplayTag> CardTags, HeroTags;
    for (const auto& Card : CardPool)
    {
        if (!Card || !Card->Validate(Error) || CardTags.Contains(Card->CardTag) || HeroTags.Contains(Card->HeroAsset->HeroTag))
        {
            Error = TEXT("Missing or duplicated shop card. ") + Error;
            return false;
        }
        CardTags.Add(Card->CardTag);
        HeroTags.Add(Card->HeroAsset->HeroTag);
    }
    for (const auto& Card : StartingCards)
    {
        if (!CardPool.Contains(Card))
        {
            Error = TEXT("Opening card outside pool.");
            return false;
        }
    }
    for (const auto Family : { EEGEncounterPawn::Chest, EEGEncounterPawn::Eye, EEGEncounterPawn::Spore,
        EEGEncounterPawn::Flower, EEGEncounterPawn::Boss })
    {
        const auto* Definition = Enemies.FindRef(Family).Get();
        const auto Required = Family == EEGEncounterPawn::Boss ? EEGUnitRole::Boss : EEGUnitRole::Monster;
        if (!Definition || Definition->Role != Required || HeroTags.Contains(Definition->HeroTag))
        {
            Error = TEXT("Missing, duplicated or invalid encounter family.");
            return false;
        }
        HeroTags.Add(Definition->HeroTag);
    }
	for (int32 Number = 1; Number <= StageCount; ++Number)
	{
		const FName Id = StageId(Number);
		const bool bFinal = Number == StageCount;
		const auto* StageRow = CampaignStages->FindRow<FEGCampaignStageRow>(Id, TEXT("Campaign"), false);
		auto Reject = [&Error, Id](const TCHAR* Reason)
		{
			Error = Id.ToString() + TEXT(" - ") + Reason;
			return false;
		};
		if (!StageRow || StageRow->DisplayName.IsEmpty() || StageRow->Population < 1 || StageRow->Population > 21 ||
            StageRow->CorruptionDelta < 0 || StageRow->bOfferRoute != (Number == StageCount - 1) ||
            StageRow->bOfferSignet != (Number == 2 || Number == 4 || Number == 6) ||
            (StageRow->Encounter == EEGEncounterType::Boss) != bFinal ||
            StageRow->CopyMinimumLevel < 1 || StageRow->CopyExtraLevel < 0 ||
            !FMath::IsFinite(StageRow->CopyAttackScale) || !FMath::IsFinite(StageRow->CopyHealthScale) ||
            StageRow->CopyHealthScale <= 0.f || StageRow->CopyAttackScale <= 0.f ||
            StageRow->Level < 1 || StageRow->Income < 0 || (bFinal ? StageRow->Seconds != 0 : StageRow->Seconds <= 0) ||
			!FMath::IsFinite(StageRow->HealthScale) || StageRow->HealthScale <= 0.f ||
			!FMath::IsFinite(StageRow->AttackScale) || StageRow->AttackScale <= 0.f)
		{
			return Reject(TEXT("Missing row or invalid level, time, income or multipliers."));
		}
		const auto* FormationRow = EnemyFormations->FindRow<FEGEnemyFormationRow>(StageRow->Formation, TEXT("Campaign"), false);
		if (!FormationRow || FormationRow->Enemies.IsEmpty())
		{
			return Reject(TEXT("Missing or empty formation."));
		}
		TSet<FIntPoint> Occupied;
		auto Reserve = [&Occupied](FIntPoint Cell)
		{
			if (Cell.X < 0 || Cell.X > 6 || Cell.Y < 4 || Cell.Y > 6 || Occupied.Contains(Cell)) return false;
			Occupied.Add(Cell);
			return true;
		};
		int32 Copies = 0;
		for (const FEGEncounterPosition& Position : FormationRow->Enemies)
		{
			if (!Reserve(Position.Cell) || Position.Pawn > EEGEncounterPawn::Boss ||
				bFinal != (Position.Pawn == EEGEncounterPawn::Boss))
			{
				return Reject(TEXT("Invalid enemy, cell, or boss placement."));
			}
			Copies += Position.Pawn == EEGEncounterPawn::Copy;
		}
		if ((Copies > 0) != (StageRow->Encounter == EEGEncounterType::Corruption) || Copies != (Number == 3 ? 1 : Number == 6 ? 2 : 0))
		{
			return Reject(TEXT("Incorrect number of corrupted copies."));
		}
		for (const auto& Trap : StageRow->Traps)
        {
            if (Trap.AbilitySet.IsNull() || Trap.Cell.X < 0 || Trap.Cell.X >= 7 || Trap.Cell.Y < 0 || Trap.Cell.Y >= 7 ||
                Occupied.Contains(Trap.Cell)) return Reject(TEXT("Invalid trap placement."));
            Occupied.Add(Trap.Cell);
        }
        if (bFinal)
		{
			if (FormationRow->Enemies.Num() != 1 || FormationRow->RemoveIndex != INDEX_NONE)
				return Reject(TEXT("The final encounter requires a single boss."));
		}
		else if (!FormationRow->Enemies.IsValidIndex(FormationRow->RemoveIndex) ||
			FormationRow->Enemies[FormationRow->RemoveIndex].Pawn == EEGEncounterPawn::Copy ||
			FormationRow->Extra.Pawn >= EEGEncounterPawn::Copy || !Reserve(FormationRow->Extra.Cell))
		{
			return Reject(TEXT("Invalid low/high corruption variant."));
		}
	}
	return true;
}

#if WITH_EDITOR
EDataValidationResult UEGRunDataAsset::IsDataValid(FDataValidationContext& Context) const
{
	const auto Parent = Super::IsDataValid(Context);
	FString Error;
	if (!CheckCampaign(Error))
	{
		Context.AddError(FText::FromString(Error));
		return EDataValidationResult::Invalid;
	}
	return Parent == EDataValidationResult::Invalid ? Parent : EDataValidationResult::Valid;
}
#endif
