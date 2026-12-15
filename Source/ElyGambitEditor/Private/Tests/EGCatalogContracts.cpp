#if WITH_DEV_AUTOMATION_TESTS

#include "AssetRegistry/AssetRegistryModule.h"
#include "Editor.h"
#include "EditorValidatorSubsystem.h"
#include "EGGameConfigDataAsset.h"
#include "EGRunDataAsset.h"
#include "Engine/AssetManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/DataValidation.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGDataValidationContract, "ElyGambit.Contract.Data.AssetManagerAndDataValidation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGDataValidationContract::RunTest(const FString&)
{
    auto& Manager = UAssetManager::Get();
    auto& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
    auto* Validation = GEditor->GetEditorSubsystem<UEditorValidatorSubsystem>();
    if (!TestNotNull(TEXT("Editor validation subsystem"), Validation)) return false;
    const auto* Run = EGGameData::Campaign();
    if (!TestNotNull(TEXT("Primary run"), Run) || !TestNotNull(TEXT("Primary config"), EGGameData::Config())) return false;

    const TMap<FName, int32> Expected = {
        {TEXT("Hero"), 21}, {TEXT("Card"), 12}, {TEXT("Run"), 1},
        {TEXT("Stigmata"), 20}, {TEXT("AbilitySet"), 41}, {TEXT("Config"), 1}
    };
    TSet<FSoftObjectPath> IdPaths;
    for (const auto& Type : Expected)
    {
        TArray<FPrimaryAssetId> Ids;
        Manager.GetPrimaryAssetIdList(Type.Key, Ids);
        TestEqual(*Type.Key.ToString(), Ids.Num(), Type.Value);
        for (const FPrimaryAssetId& Id : Ids)
        {
            const auto Path = Manager.GetPrimaryAssetPath(Id);
            TestTrue(TEXT("A unique object for every id"), Path.IsValid() && !IdPaths.Contains(Path));
            IdPaths.Add(Path);
            auto* Object = Path.TryLoad();
            if (TestNotNull(*Id.ToString(), Object))
                TestTrue(TEXT("Disk identity round-trip"), Object->GetPrimaryAssetId() == Id);
        }
    }

    const FString Folder = FPackageName::GetLongPackagePath(FPackageName::GetLongPackagePath(Run->GetPackage()->GetName()));
    TArray<FAssetData> Assets;
    Registry.GetAssetsByPath(FName(*Folder), Assets, true, true);
    TestEqual(TEXT("Entire catalog including 4 data tables and 1 curve table"), Assets.Num(), IdPaths.Num() + 5);
    for (const auto& Asset : Assets)
        if (!IdPaths.Contains(Asset.GetSoftObjectPath()))
            TestTrue(*Asset.AssetName.ToString(), Asset.IsInstanceOf<UDataTable>() || Asset.IsInstanceOf<UCurveTable>());

    FValidateAssetsSettings Settings;
    Settings.bShowIfNoFailures = false;
    Settings.bSkipExcludedDirectories = false;
    Settings.bLoadAssetsForValidation = true;
    Settings.bCollectPerAssetDetails = true;
    Settings.ValidationUsecase = EDataValidationUsecase::Commandlet;
    FValidateAssetsResults Results;
    Validation->ValidateAssetsWithSettings(Assets, Settings, Results);
    AddInfo(FString::Printf(TEXT("Catalog DataValidation disk=%d checked=%d valid=%d invalid=%d skipped=%d warnings=%d"),
        Assets.Num(), Results.NumChecked, Results.NumValid, Results.NumInvalid, Results.NumSkipped, Results.NumWarnings));
    TestEqual(TEXT("All on-disk assets checked"), Results.NumChecked, Assets.Num());
    TestEqual(TEXT("Every package validated"), Results.NumValid, Assets.Num());
    TestEqual(TEXT("Zero invalid assets"), Results.NumInvalid, 0);
    TestEqual(TEXT("No skips"), Results.NumSkipped, 0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGCampaignContracts, "ElyGambit.Contract.Data.GrowthPromotionsAndRewards",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGCampaignContracts::RunTest(const FString&)
{
    const auto* Run = EGGameData::Campaign();
    if (!TestNotNull(TEXT("Run"), Run)) return false;
    FString Error;
    if (!TestTrue(TEXT("Cross references"), Run->CheckCampaign(Error))) { AddError(Error); return false; }
    TestEqual(TEXT("Starting card plus a random other unit"), Run->StartingCards.Num() + Run->RandomOpeningCards, 2);
    TestEqual(TEXT("Base pool"), Run->CardPool.Num(), 9);
    TestEqual(TEXT("Signs"), Run->RewardIds(false).Num(), 17);
    TestEqual(TEXT("Routes"), Run->RewardIds(true).Num(), 3);
    TestTrue(TEXT("Sixth stage grants both choices"), Run->Stage(6)->bOfferSignet && Run->Stage(6)->bOfferRoute);
    TestTrue(TEXT("Boss has no preparation timer for combat"), Run->Stage(7)->Seconds == 0);
    TestNull(TEXT("No eighth stage"), Run->Stage(8));
    int32 Upgrades = 0;
    for (const auto& Card : Run->CardPool)
    {
        const auto* Hero = Card->HeroAsset.Get();
        auto Base = Hero->EvaluateStats(1);
        const auto Level6 = Hero->EvaluateStats(6);
        const auto Level11 = Hero->EvaluateStats(11);
        const auto Level16 = Hero->EvaluateStats(16);
        TestTrue(TEXT("Growth never reverses"), Level16.MaxHealth >= Level11.MaxHealth &&
            Level11.MaxHealth >= Level6.MaxHealth && Level6.MaxHealth >= Base.MaxHealth);
        const auto Elite = Hero->EvaluateStats(1, 2.f, 1.25f);
        TestEqual(TEXT("Encounter multipliers apply to values"), Elite.MaxHealth, Base.MaxHealth * 2.f);
        TestEqual(TEXT("Definition unaffected"), Hero->EvaluateStats(1).MaxHealth, Base.MaxHealth);
        if (const auto* Promotion = Card->UpgradedCardAsset.LoadSynchronous())
        {
            ++Upgrades;
            TestTrue(TEXT("Bound upgrade"), Promotion->HeroAsset == Hero->EnhancedHeroAsset.LoadSynchronous());
        }
    }
    TestEqual(TEXT("Two promotion sources"), Upgrades, 2);
    const auto& Prices = EGGameData::Balance();
    TestEqual(TEXT("No sale profit on gifts"), Prices.SaleValue(0), 0);
    TestEqual(TEXT("Cost-basis refund"), Prices.SaleValue(9), 6);
    TestEqual(TEXT("Saturate overflow"), Prices.SaleValue(MAX_int64), MAX_int32);
    TStrongObjectPtr<UEGCardDataAsset> Broken(NewObject<UEGCardDataAsset>());
    TestFalse(TEXT("An unconfigured card is rejected"), Broken->Validate(Error));
    TStrongObjectPtr<UEGHeroDataAsset> BadForm(NewObject<UEGHeroDataAsset>());
    TestFalse(TEXT("Stats and presentation required"), BadForm->Validate(Error));
    TStrongObjectPtr<UEGRunDataAsset> BadRun(DuplicateObject<UEGRunDataAsset>(Run, GetTransientPackage()));
    BadRun->CardPool.Add(BadRun->CardPool[0].Get());
    TestFalse(TEXT("Duplicate card identity rejected"), BadRun->CheckCampaign(Error));
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGAuthoredGrowthContract, "ElyGambit.Contract.Data.AuthoredGrowthAndEliteScaling",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGAuthoredGrowthContract::RunTest(const FString&)
{
    const auto* Run = EGGameData::Campaign();
    if (!TestNotNull(TEXT("Campaign"), Run)) return false;
    auto LoadUnit = [](FName Name)
    {
        const auto Path = UAssetManager::Get().GetPrimaryAssetPath(FPrimaryAssetId(TEXT("Hero"), Name));
        return Cast<UEGHeroDataAsset>(Path.TryLoad());
    };
    const auto* Starter = LoadUnit(TEXT("DA_Hero_Elysia"));
    const auto* Fusion = LoadUnit(TEXT("DA_Hero_Human"));
    const auto* Support = LoadUnit(TEXT("DA_Hero_Pardo"));
    if (!TestNotNull(TEXT("Starter form"), Starter) || !TestNotNull(TEXT("Fusion form"), Fusion) ||
        !TestNotNull(TEXT("Support form"), Support)) return false;

    TestEqual(TEXT("Level is clamped to one"), Starter->EvaluateStats(-4).MaxHealth, 950.f);
    TestEqual(TEXT("Five base increments"), Starter->EvaluateStats(6).MaxHealth, 1275.f);
    TestEqual(TEXT("Middle interval"), Starter->EvaluateStats(11).MaxHealth, 1616.25f, .01f);
    TestEqual(TEXT("Late interval"), Starter->EvaluateStats(16).AttackPower, 247.5f, .01f);
    TestEqual(TEXT("Defense uses its own curve"), Starter->EvaluateStats(16).Defense, 29.f, .01f);
    TestEqual(TEXT("Base defense correction"), Support->EvaluateStats(1).Defense, 5.f);
    TestEqual(TEXT("Defense growth correction"), Support->EvaluateStats(11).Defense, 10.f, .01f);
    TestEqual(TEXT("Long term fusion health"), Fusion->EvaluateStats(81).MaxHealth, 5012.5f, .01f);
    TestEqual(TEXT("Long term fusion attack"), Fusion->EvaluateStats(81).AttackPower, 725.f, .01f);
    TestEqual(TEXT("Fusion mana remains fixed"), Fusion->EvaluateStats(81).MaxMana, 100.f);

    for (int32 Number : {3, 6})
    {
        const auto* Row = Run->Stage(Number);
        if (!TestNotNull(TEXT("Corruption stage"), Row)) return false;
        const FEGStatBlock Scaled = Starter->EvaluateStats(6, Row->CopyHealthScale, Row->CopyAttackScale);
        TestEqual(TEXT("Elite copy minimum"), Row->CopyMinimumLevel, Number);
        TestEqual(TEXT("Elite bonus level"), Row->CopyExtraLevel, Number / 3);
        TestEqual(TEXT("Elite health applies after growth"), Scaled.MaxHealth, Number == 3 ? 2550.f : 2932.5f, .01f);
        TestEqual(TEXT("Elite attack applies after growth"), Scaled.AttackPower, Number == 3 ? 172.5f : 187.5f, .01f);
    }
    TestEqual(TEXT("All shared rows remain immutable"), Starter->EvaluateStats(6).AttackPower, 150.f);
    return true;
}

#endif
