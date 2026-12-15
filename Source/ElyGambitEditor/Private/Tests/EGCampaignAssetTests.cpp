#if WITH_DEV_AUTOMATION_TESTS

#include "EGGameConfigDataAsset.h"
#include "EGRunDataAsset.h"
#include "Misc/AutomationTest.h"
#include "Misc/DataValidation.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGCampaignAssetTest, "ElyGambit.SevenStage.PrimaryCampaign",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGCampaignAssetTest::RunTest(const FString&)
{
	const UEGRunDataAsset* Authored = EGGameData::Campaign();
	if (!TestNotNull(TEXT("Configured primary campaign resolves through Asset Manager"), Authored))
	{
		return false;
	}
	TestTrue(TEXT("Registry ID matches main campaign"),
			 Authored->GetPrimaryAssetId() == FPrimaryAssetId(TEXT("Run"), TEXT("DA_Run_MainCampaign")));
	FDataValidationContext Context;
	if (!TestTrue(TEXT("Production campaign passes editor validation"),
				  Authored->IsDataValid(Context) == EDataValidationResult::Valid))
	{
		return false;
	}

	const float ExpectedHealth[] = {.85f, .90f, 1.f, 1.f, 1.25f, 1.10f, 12.f};
	for (int32 Number = 1; Number <= UE_ARRAY_COUNT(ExpectedHealth); ++Number)
	{
		const FName Id = UEGRunDataAsset::StageId(Number);
		const auto* Stage = Authored->CampaignStages->FindRow<FEGCampaignStageRow>(Id, TEXT("Contract"));
		if (!TestNotNull(*Id.ToString(), Stage))
		{
			return false;
		}
		TestEqual(TEXT("Effective encounter health including boss multiplier"), Stage->HealthScale,
				  ExpectedHealth[Number - 1]);
		TestEqual(TEXT("Effective attack including boss multiplier"), Stage->AttackScale, Number == 7 ? 1.1f : 1.f);
	}

	TStrongObjectPtr<UEGRunDataAsset> Scratch(DuplicateObject<UEGRunDataAsset>(Authored, GetTransientPackage()));
	Scratch->EnemyFormations = DuplicateObject<UDataTable>(Authored->EnemyFormations, Scratch.Get());
	Scratch->CampaignStages = DuplicateObject<UDataTable>(Authored->CampaignStages, Scratch.Get());
	const FName First = UEGRunDataAsset::StageId(1);
	auto* Stage = Scratch->CampaignStages->FindRow<FEGCampaignStageRow>(First, TEXT("Contract"));
	auto* Formation = Scratch->EnemyFormations->FindRow<FEGEnemyFormationRow>(Stage->Formation, TEXT("Contract"));
	FString Error;
	Scratch->StartingCorruption = 200;
	TestFalse(TEXT("Reject an already defeated opening"), Scratch->CheckCampaign(Error));
	Scratch->StartingCorruption = 201;
	TestFalse(TEXT("Reject out-of-range corruption"), Scratch->CheckCampaign(Error));
	Scratch->StartingCorruption = Authored->StartingCorruption;
	if (!TestTrue(TEXT("Scratch formation has multiple enemies"), Formation->Enemies.Num() >= 2))
	{
		return false;
	}
	const auto Original = *Formation;
	Formation->Enemies[1].Cell = Formation->Enemies[0].Cell;
	TestFalse(TEXT("Reject duplicate cells"), Scratch->CheckCampaign(Error));
	TestTrue(TEXT("Validation identifies offending row"), Error.Contains(First.ToString()));
	*Formation = Original;
	Formation->Extra.Cell = Formation->Enemies[0].Cell;
	TestFalse(TEXT("Extra enemy cannot overlap"), Scratch->CheckCampaign(Error));
	*Formation = Original;
	Formation->Enemies[0].Pawn = EEGEncounterPawn::Copy;
	TestFalse(TEXT("Copies cannot enter a regular stage"), Scratch->CheckCampaign(Error));
	*Formation = Original;
	Stage->HealthScale = 0.f;
	TestFalse(TEXT("Reject zero health"), Scratch->CheckCampaign(Error));
	Stage->HealthScale = ExpectedHealth[0];
	Stage->Formation = NAME_None;
	TestFalse(TEXT("Reject a missing formation"), Scratch->CheckCampaign(Error));
	TestTrue(TEXT("The original tables remain valid"), Authored->CheckCampaign(Error));
	return true;
}
#endif
