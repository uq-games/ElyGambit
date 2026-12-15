#include "Data/EGStigmataDefinition.h"
#include "EGGameConfigDataAsset.h"
#include "Engine/Texture2D.h"
#include "EGRunDataAsset.h"

const TArray<FEGStigmataDefinition>& UEGStigmataCatalog::GetDefinitions()
{
    static const TArray<FEGStigmataDefinition> Definitions = [] {
        TArray<FEGStigmataDefinition> Result;
        const UEGRunDataAsset* Run = EGGameData::Campaign();
        if (!Run) return Result;
        auto Keys = Run->RewardIds(false);
        Keys.Append(Run->RewardIds(true));
        for (const FName Key : Keys)
        {
            const auto* Reward = Run->Reward(Key);
            if (!Reward) continue;
            auto& Entry = Result.AddDefaulted_GetRef();
            Entry.Id = Key;
            Entry.Name = Reward->DisplayName;
            Entry.Category = Reward->Category;
            Entry.Description = Reward->RichDescription;
            Entry.Image = Reward->Artwork;
        }
        return Result;
    }();
    return Definitions;
}

const FEGStigmataDefinition* UEGStigmataCatalog::Find(FName Id)
{
    return GetDefinitions().FindByPredicate([Id](const FEGStigmataDefinition& Definition){return Definition.Id == Id;});
}
