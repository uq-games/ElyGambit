#include "EGAbilitySet.h"

#include "EGCardDataAsset.h"
#include "EGHeroDataAsset.h"
#include "EGStigmataDataAsset.h"
#include "Misc/DataValidation.h"

FPrimaryAssetId UEGAbilitySet::GetPrimaryAssetId() const { return FPrimaryAssetId(TEXT("AbilitySet"), GetFName()); }
FPrimaryAssetId UEGHeroDataAsset::GetPrimaryAssetId() const { return FPrimaryAssetId(TEXT("Hero"), GetFName()); }
FPrimaryAssetId UEGCardDataAsset::GetPrimaryAssetId() const { return FPrimaryAssetId(TEXT("Card"), GetFName()); }
FPrimaryAssetId UEGStigmataDataAsset::GetPrimaryAssetId() const { return FPrimaryAssetId(TEXT("Stigmata"), GetFName()); }

float UEGAbilitySet::Value(FName Key, float DefaultValue) const
{
    const float* V = Parameters.Find(Key);
    return V ? *V : DefaultValue;
}

float UEGAbilitySet::TierValue(FName Key, int32 Tier, float DefaultValue) const
{
    const FVector* Levels = Tiers.Find(Key);
    return Levels ? float((*Levels)[FMath::Clamp(Tier, 0, 2)]) : Value(Key, DefaultValue);
}

bool UEGAbilitySet::Validate(FString& Error) const
{
    if (!SourceTag.IsValid() || !CanGrant())
    {
        Error = TEXT("A grant needs a source, a nonempty set and usable local abilities or effects.");
        return false;
    }
    TSet<FSoftObjectPath> Unique;
    for (const FEGAbilityGrant& Grant : Abilities)
    {
        if (Grant.Ability.IsNull() || Grant.Level < 1 || Unique.Contains(Grant.Ability.ToSoftObjectPath()))
        {
            Error = TEXT("Invalid or duplicated ability grant.");
            return false;
        }
        Unique.Add(Grant.Ability.ToSoftObjectPath());
    }
    for (const auto& Effect : Effects)
    {
        if (Effect.IsNull() || Unique.Contains(Effect.ToSoftObjectPath()))
        {
            Error = TEXT("Invalid or duplicated effect grant.");
            return false;
        }
        Unique.Add(Effect.ToSoftObjectPath());
    }
    for (const auto& Entry : Parameters)
    {
        if (Entry.Key.IsNone() || !FMath::IsFinite(Entry.Value))
        {
            Error = TEXT("Ability parameter is unnamed or non-finite.");
            return false;
        }
    }
    for (const auto& Entry : Tiers)
    {
        if (Entry.Key.IsNone() || Entry.Value.ContainsNaN() || Parameters.Contains(Entry.Key))
        {
            Error = TEXT("Invalid or ambiguous tier parameter.");
            return false;
        }
    }
    return true;
}

const FEGUnitStatsRow* UEGHeroDataAsset::FindStats() const
{
    const auto* Table = StatRowHandle.DataTable.Get();
    return Table && Table->GetRowStruct() == FEGUnitStatsRow::StaticStruct()
        ? Table->FindRow<FEGUnitStatsRow>(StatRowHandle.RowName, TEXT("Unit"), false) : nullptr;
}

FEGStatBlock UEGHeroDataAsset::EvaluateStats(int32 Level, float HealthScale, float AttackScale) const
{
    const auto* Row = FindStats();
    if (!Row) return FEGUnitStatsRow::ZeroGrowth();
    auto Stats = GrowthCurveHandle.Evaluate(*Row, Level);
    Stats.MaxHealth = FMath::Max(1.f, Stats.MaxHealth * HealthScale);
    Stats.AttackPower = FMath::Max(0.f, Stats.AttackPower * AttackScale);
    return Stats;
}

bool UEGHeroDataAsset::Validate(FString& Error) const
{
    if (!HeroTag.IsValid() || DisplayName.IsEmpty() || AbilitySet.IsNull() || PresentationProfile.Mesh.IsNull() ||
        PlacementFootprint.X < 1 || PlacementFootprint.Y < 1 ||
        PresentationProfile.MeshScale.ContainsNaN() || PresentationProfile.MeshScale.GetMin() <= 0 ||
        !(PresentationProfile.BoardModelScale > 0.f))
    {
        Error = TEXT("A form requires an identity, display name, mesh, valid scale, footprint and an ability set.");
        return false;
    }
    const auto* Row = FindStats();
    if (!Row || !GrowthCurveHandle.IsValid() || !(Row->BaseStats.MaxHealth > 0 && Row->BaseStats.AttackPower >= 0 &&
        Row->BaseStats.MaxMana >= 0 && Row->BaseStats.AttackSpeed >= 0 && Row->MoveSpeed >= 0 && Row->AttackRange >= 0 &&
        Row->ManaOnHit >= 0 && Row->ManaOnDamage >= 0 && Row->SkillTierStep >= 1 && Row->SameNameLevelGain >= 1 && Row->AwakeningCardCount >= 1))
    {
        Error = TEXT("Missing or invalid base stats, growth curves or level progression.");
        return false;
    }
    TSet<FSoftObjectPath> Children;
    for (const auto& Child : SummonUnits)
    {
        if (Child.IsNull() || Child.ToSoftObjectPath() == FSoftObjectPath(this) || Children.Contains(Child.ToSoftObjectPath()))
        {
            Error = TEXT("Invalid, recursive or duplicate summon.");
            return false;
        }
        Children.Add(Child.ToSoftObjectPath());
    }
    TSet<FIntPoint> Offsets;
    for (const auto& Device : DeviceOffsets)
    {
        if (Device == FIntPoint::ZeroValue || Offsets.Contains(Device))
        {
            Error = TEXT("Device placement offsets overlap.");
            return false;
        }
        Offsets.Add(Device);
    }
    if (DeploymentRule.IsNull()!=DeviceOffsets.IsEmpty() || (!DeviceOffsets.IsEmpty() && DeviceOffsets.Num() != SummonUnits.Num()) ||
        EnhancedHeroAsset.ToSoftObjectPath() == FSoftObjectPath(this))
    {
        Error = TEXT("An enhancement is recursive or the device layout has missing parts.");
        return false;
    }
    return true;
}

bool UEGCardDataAsset::Validate(FString& Error) const
{
    if (!CardTag.IsValid() || DisplayName.IsEmpty() || !HeroAsset || HeroAsset->Role != EEGUnitRole::Hero ||
        CardArtwork.IsNull() || Cost < 0 || !FrameStyleTag.IsValid() ||
        UpgradedCardAsset.ToSoftObjectPath() == FSoftObjectPath(this) ||
        UpgradedCardAsset.IsNull() == UpgradeRequirement.IsValid() ||
        UpgradedCardAsset.IsNull() != HeroAsset->EnhancedHeroAsset.IsNull())
    {
        Error = TEXT("Invalid card identity, art, price, hero or promotion relationship.");
        return false;
    }
    return true;
}

bool UEGStigmataDataAsset::Validate(FString& Error) const
{
    if (!StigmataTag.IsValid() || DisplayName.IsEmpty() || Category.IsEmpty() || RichDescription.IsEmpty() ||
        Icon.IsNull() || Artwork.IsNull() || GrantedAbilitySet.IsNull() ||
        (RouteType == EEGRewardType::Bond && Prerequisites.Num() < 2) ||
        ((Grant == EEGRunGrant::FuseDeployed || Grant == EEGRunGrant::Promote) && GrantCard.IsNull()) ||
        (Scope==EEGRewardScope::Selected && Recipients.IsEmpty()) ||
        (Scope==EEGRewardScope::Members && Prerequisites.IsEmpty()) ||
        (Scope==EEGRewardScope::ClaimOnly && Grant==EEGRunGrant::None) ||
        MinimumHeld < 0 || MinimumHeld > Prerequisites.Num() || LastOfferStage < 1 ||
        GrantAmount < 0 || ExtraRefreshes < 0)
    {
        Error = TEXT("Invalid reward identity, description, art, prerequisites, grant or ability set.");
        return false;
    }
    return true;
}

#if WITH_EDITOR
namespace
{
    template<typename T>
    EDataValidationResult ValidateCatalogAsset(const T& Asset, EDataValidationResult Parent, FDataValidationContext& Context)
    {
        FString Error;
        if (!Asset.Validate(Error))
        {
            Context.AddError(FText::FromString(Asset.GetName() + TEXT(" - ") + Error));
            return EDataValidationResult::Invalid;
        }
        return Parent == EDataValidationResult::Invalid ? Parent : EDataValidationResult::Valid;
    }
}
EDataValidationResult UEGAbilitySet::IsDataValid(FDataValidationContext& Context) const
{
    return ValidateCatalogAsset(*this, Super::IsDataValid(Context), Context);
}
EDataValidationResult UEGHeroDataAsset::IsDataValid(FDataValidationContext& Context) const
{
    return ValidateCatalogAsset(*this, Super::IsDataValid(Context), Context);
}
EDataValidationResult UEGCardDataAsset::IsDataValid(FDataValidationContext& Context) const
{
    return ValidateCatalogAsset(*this, Super::IsDataValid(Context), Context);
}
EDataValidationResult UEGStigmataDataAsset::IsDataValid(FDataValidationContext& Context) const
{
    return ValidateCatalogAsset(*this, Super::IsDataValid(Context), Context);
}
#endif
