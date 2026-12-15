#include "EGGameConfigDataAsset.h"

#include "EGRunDataAsset.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Misc/DataValidation.h"

namespace
{
    template<typename T>
    const T* LoadRoot(const FPrimaryAssetId& Id)
    {
        if (!IsInGameThread() || !UAssetManager::IsInitialized() || !Id.IsValid() || IsEngineExitRequested())
            return nullptr;

        UAssetManager& Manager = UAssetManager::Get();
        if (const auto* Loaded = Manager.GetPrimaryAssetObject<T>(Id)) return Loaded;
        if (!Manager.GetPrimaryAssetPath(Id).IsValid() || IsGarbageCollecting()) return nullptr;
        // Only the two small data roots are blocking. Unit visuals and screens use streamable bundles.
        if (auto Handle = Manager.LoadPrimaryAsset(Id)) Handle->WaitUntilComplete();
        return Manager.GetPrimaryAssetObject<T>(Id);
    }
}

const UEGGameConfigDataAsset* EGGameData::Config()
{
    return LoadRoot<UEGGameConfigDataAsset>(GetDefault<UEGCatalogSettings>()->GameConfig);
}

const UEGRunDataAsset* EGGameData::Campaign()
{
    return LoadRoot<UEGRunDataAsset>(GetDefault<UEGCatalogSettings>()->MainCampaign);
}

const FEGBalance& EGGameData::Balance()
{
    if (const auto* Root = Config()) return Root->Balance;
    // Non-playing asset editors and isolated tests may run before primary asset scanning.
    return GetDefault<UEGGameConfigDataAsset>()->Balance;
}

FSoftObjectPath EGGameData::Resolve(FName Key)
{
    if (const auto* Root = Config()) return Root->Resolve(Key);
    return {};
}

FString EGGameData::Path(FName Key)
{
    return Resolve(Key).ToString();
}

FName EGGameData::BoardMapName()
{
    if (const auto* Root = Config()) return Root->CombatMap.ToSoftObjectPath().GetLongPackageFName();
    return NAME_None;
}

bool FEGTitleScene::IsValid() const
{
    return !Landing.IsNull() && !PlayerIdle.IsNull() && !RivalIdle.IsNull() && !Approach.IsNull() && !ApproachStop.IsNull()
        && !PlayerSpot.ContainsNaN() && !RivalSpot.ContainsNaN() && !CameraEye.ContainsNaN() && !CameraTarget.ContainsNaN()
        && !PlayerSpot.Equals(RivalSpot) && !CameraEye.Equals(CameraTarget) && ReferenceScale>0.f && FMath::IsFinite(RivalYaw)
        && FieldOfView>5.f && FieldOfView<150.f && IdleRate>0.f && IdleRate<=2.f && MasterScale>0.f
        && LandingOffset>ApproachOffset && ApproachOffset>0.f && StepSpeed>0.f && BrakeDistance>0.f && BrakeSeconds>0.f;
}

FPrimaryAssetId UEGGameConfigDataAsset::GetPrimaryAssetId() const
{
    return FPrimaryAssetId(TEXT("Config"), GetFName());
}

FSoftObjectPath UEGGameConfigDataAsset::Resolve(FName Key) const
{
    if (const auto* Entry = SceneAssets.Find(Key)) return Entry->ToSoftObjectPath();
    if (const auto* Entry = Style.Brushes.Find(Key)) return Entry->ToSoftObjectPath();
    if (const auto* Entry = Style.Fonts.Find(Key)) return Entry->ToSoftObjectPath();
    if (const auto* Entry = Screens.Find(Key)) return Entry->ToSoftObjectPath();
    if (const auto* Bank = Audio.Find(Key); Bank && !Bank->Variations.IsEmpty())
        return Bank->Variations[0].ToSoftObjectPath();
    return {};
}

bool UEGGameConfigDataAsset::Validate(FString& Error) const
{
    if (!Balance.Validate(Error)) return false;
    if (CombatMap.IsNull() || !Title.IsValid() || Style.Brushes.IsEmpty() || Style.Fonts.IsEmpty() || Audio.IsEmpty())
    {
        Error = TEXT("Board world with integrated title, fonts, brushes and audio banks are required.");
        return false;
    }
    if (!(Boss.FirstLifeHealthMultiplier > 0.f && Boss.SecondLifeHealthMultiplier > 0.f &&
        Boss.BarrierHealthRatio > 0.f && Boss.HighHealthStepSize > 0 && Boss.LowHealthMultiplier>0.f &&
        Boss.MediumHealthMultiplier>=Boss.LowHealthMultiplier && Boss.MaximumHealthMultiplier>=Boss.MediumHealthMultiplier &&
        Boss.HighHealthBaseMultiplier>0.f && Boss.HighHealthStepMultiplier>=0.f && Boss.SupportMana>=0.f && Boss.SupportRadius>=0.f))
    {
        Error = TEXT("Invalid boss thresholds or timers.");
        return false;
    }
    TSet<FName> Keys;
    auto CheckAssets = [&](const auto& Values)
    {
        for (const auto& Pair : Values)
        {
            if (Pair.Key.IsNone() || Keys.Contains(Pair.Key) || Pair.Value.IsNull())
            {
                Error = FString::Printf(TEXT("Duplicate or empty asset key: %s"), *Pair.Key.ToString());
                return false;
            }
            Keys.Add(Pair.Key);
        }
        return true;
    };
    if (!CheckAssets(SceneAssets) || !CheckAssets(Style.Brushes) || !CheckAssets(Style.Fonts) || !CheckAssets(Screens))
        return false;
    for (const auto& Bank : Audio)
    {
        if (Bank.Key.IsNone() || Keys.Contains(Bank.Key) || Bank.Value.Variations.IsEmpty() || !(Bank.Value.Volume >= 0.f) ||
            Bank.Value.Variations.ContainsByPredicate([](const auto& Sound){ return Sound.IsNull(); }))
        {
            Error = FString::Printf(TEXT("Invalid sound bank: %s"), *Bank.Key.ToString());
            return false;
        }
    }
    return true;
}

#if WITH_EDITOR
EDataValidationResult UEGGameConfigDataAsset::IsDataValid(FDataValidationContext& Context) const
{
    const auto Parent = Super::IsDataValid(Context);
    FString Error;
    if (!Validate(Error))
    {
        Context.AddError(FText::FromString(Error));
        return EDataValidationResult::Invalid;
    }
    return Parent == EDataValidationResult::Invalid ? Parent : EDataValidationResult::Valid;
}
#endif
