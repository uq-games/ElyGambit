#include "Validation/EGCatalogValidator.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "EGGameConfigDataAsset.h"
#include "EGRunDataAsset.h"
#include "Engine/AssetManager.h"
#include "Engine/Texture2D.h"
#include "Misc/DataValidation.h"
#include "UObject/UnrealType.h"

namespace
{
    bool IsCatalogRow(const UScriptStruct* Type)
    {
        return Type == FEGUnitStatsRow::StaticStruct() || Type == FEGStigmataCatalogRow::StaticStruct() ||
            Type == FEGEnemyFormationRow::StaticStruct() || Type == FEGCampaignStageRow::StaticStruct();
    }

    // Includes soft references inside audio banks, attachments, clip arrays and map values.
    void CollectReferences(const FProperty& Field, const void* Address, TSet<FSoftObjectPath>& References)
    {
        if (const auto* Soft = CastField<FSoftObjectProperty>(&Field))
        {
            const auto Path = Soft->GetPropertyValue(Address).ToSoftObjectPath();
            if (!Path.IsNull()) References.Add(Path);
        }
        else if (const auto* Struct = CastField<FStructProperty>(&Field))
        {
            for (TFieldIterator<FProperty> Child(Struct->Struct); Child; ++Child)
            {
                CollectReferences(**Child, Child->ContainerPtrToValuePtr<void>(Address), References);
            }
        }
        else if (const auto* Array = CastField<FArrayProperty>(&Field))
        {
            FScriptArrayHelper Helper(Array, Address);
            for (int32 Index = 0; Index < Helper.Num(); ++Index)
                CollectReferences(*Array->Inner, Helper.GetRawPtr(Index), References);
        }
        else if (const auto* Map = CastField<FMapProperty>(&Field))
        {
            FScriptMapHelper Helper(Map, Address);
            for (int32 Index = 0; Index < Helper.GetMaxIndex(); ++Index)
                if (Helper.IsValidIndex(Index)) CollectReferences(*Map->ValueProp, Helper.GetValuePtr(Index), References);
        }
    }

    bool Resolves(const FSoftObjectPath& Path, const IAssetRegistry& Registry)
    {
        if (Path.IsNull()) return false;
        if (FPackageName::IsScriptPackage(Path.GetLongPackageName())) return Path.ResolveObject() != nullptr;
        if (Registry.GetAssetByObjectPath(Path).IsValid()) return true;
        // A generated class is an export of its Blueprint package, not a separate registry asset.
        FString Name = Path.GetAssetName();
        if (!Name.RemoveFromEnd(TEXT("_C"))) return false;
        const FSoftObjectPath BP(Path.GetLongPackageName() + TEXT(".") + Name);
        return Registry.GetAssetByObjectPath(BP).IsValid() && Cast<UClass>(Path.TryLoad()) != nullptr;
    }
}

bool UEGCatalogValidator::CanValidateAsset_Implementation(const FAssetData&, UObject* Asset, FDataValidationContext&) const
{
    if (!Asset) return false;
    if (const auto* Table = Cast<UDataTable>(Asset)) return IsCatalogRow(Table->GetRowStruct());
    if (Asset->IsA<UCurveTable>()) return Asset->GetFName() == TEXT("CT_UnitGrowth");
    return Asset->IsA<UEGHeroDataAsset>() || Asset->IsA<UEGCardDataAsset>() || Asset->IsA<UEGAbilitySet>() ||
        Asset->IsA<UEGStigmataDataAsset>() || Asset->IsA<UEGGameConfigDataAsset>() || Asset->IsA<UEGRunDataAsset>();
}

EDataValidationResult UEGCatalogValidator::ValidateLoadedAsset_Implementation(
    const FAssetData&, UObject* Asset, FDataValidationContext&)
{
    bool bValid = true;
    auto Fail = [&](const FString& Error)
    {
        bValid = false;
        AssetFails(Asset, FText::FromString(Asset->GetName() + TEXT(" - ") + Error));
    };

    if (const auto* Table = Cast<UDataTable>(Asset))
    {
        if (Table->GetRowMap().IsEmpty()) Fail(TEXT("Empty data table."));
        if (Table->GetRowStruct() == FEGUnitStatsRow::StaticStruct())
        {
            Table->ForeachRow<FEGUnitStatsRow>(TEXT("Stats"), [&](FName Id, const FEGUnitStatsRow& Row)
            {
                if (!(Row.BaseStats.MaxHealth > 0.f && Row.BaseStats.AttackPower >= 0.f && Row.AttackRange >= 0.f &&
                    Row.MoveSpeed >= 0.f && Row.AwakeningCardCount > 0 && Row.SkillTierStep > 0))
                    Fail(TEXT("Invalid unit stats: ") + Id.ToString());
            });
        }
    }
    else if (const auto* Curves = Cast<UCurveTable>(Asset))
    {
        if (Curves->GetRowMap().IsEmpty()) Fail(TEXT("Empty growth table."));
        for (const auto& Pair : Curves->GetRowMap())
            if (!Pair.Value || Pair.Value->GetNumKeys() < 2 || !FMath::IsNearlyZero(Pair.Value->Eval(1.f)))
                Fail(TEXT("Invalid level-one growth: ") + Pair.Key.ToString());
    }
    else
    {
        const FPrimaryAssetId Id = Asset->GetPrimaryAssetId();
        if (!Id.IsValid() || UAssetManager::Get().GetPrimaryAssetPath(Id) != FSoftObjectPath(Asset))
            Fail(TEXT("AssetManager does not resolve the declared primary id to this object."));

        TSet<FSoftObjectPath> References;
        for (TFieldIterator<FProperty> It(Asset->GetClass(), EFieldIteratorFlags::ExcludeSuper); It; ++It)
            CollectReferences(**It, It->ContainerPtrToValuePtr<void>(Asset), References);
        const auto& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
        for (const auto& Reference : References)
            if (!Resolves(Reference, Registry)) Fail(TEXT("Unresolved soft reference: ") + Reference.ToString());

        if (const auto* Unit = Cast<UEGHeroDataAsset>(Asset))
        {
            const auto* Set = Unit->AbilitySet.LoadSynchronous();
            if (!Set || Set->SourceTag != Unit->HeroTag) Fail(TEXT("Ability set identity mismatch."));
            for (const auto& Child : Unit->SummonUnits)
            {
                const auto* Summon = Child.LoadSynchronous();
                if (!Summon || Summon == Unit || !Summon->SummonUnits.IsEmpty() ||
                    (Summon->Role != EEGUnitRole::Device && Summon->Role != EEGUnitRole::Summon))
                    Fail(TEXT("Summon must be a terminal device or summoned unit."));
            }
        }
        if (const auto* Card = Cast<UEGCardDataAsset>(Asset); Card && !Card->UpgradedCardAsset.IsNull())
        {
            const auto* Next = Card->UpgradedCardAsset.LoadSynchronous();
            if (!Card->HeroAsset || !Next || !Next->HeroAsset || !Next->UpgradedCardAsset.IsNull() ||
                Card->HeroAsset->EnhancedHeroAsset.ToSoftObjectPath() != FSoftObjectPath(Next->HeroAsset.Get()) ||
                Next->HeroAsset->PlacementFootprint != Card->HeroAsset->PlacementFootprint)
                Fail(TEXT("Card upgrade does not match the terminal hero form and footprint."));
        }
        if (const auto* Signet = Cast<UEGStigmataDataAsset>(Asset))
        {
            const auto* Set = Signet->GrantedAbilitySet.LoadSynchronous();
            if (!Set || Set->SourceTag != Signet->StigmataTag) Fail(TEXT("Reward set identity mismatch."));
            if (Signet->Grant == EEGRunGrant::Promote)
            {
                const auto* Base = Signet->GrantCard.LoadSynchronous();
                if (!Base || Base->UpgradeRequirement != Signet->StigmataTag) Fail(TEXT("Wrong promotion source."));
            }
        }
    }
    if (!bValid) return EDataValidationResult::Invalid;
    AssetPasses(Asset);
    return EDataValidationResult::Valid;
}
