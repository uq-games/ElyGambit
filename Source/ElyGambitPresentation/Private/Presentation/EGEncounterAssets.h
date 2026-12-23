#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "UObject/ObjectKey.h"

class UEGAbilitySet;
class UEGHeroDataAsset;

// The menu and each run use independent histories. The stream handles own all pins.
struct FEGPreloadHistory
{
	void RetainNew(TSet<FSoftObjectPath>& Paths);

	TSet<FSoftObjectPath> Requested;
	TSet<TObjectKey<UEGHeroDataAsset>> Profiles;
};

// A short-lived plan for one revision. Traversal is synchronous on the game thread.
struct FEGEncounterAssets
{
	explicit FEGEncounterAssets(FEGPreloadHistory& InHistory) : History(InHistory) {}

	void Add(const UEGAbilitySet* Set);
	void Add(const UEGHeroDataAsset* Form, bool bOffer = false);
	void IncludeNotifies(bool bRewards, bool bPrepareScripts = false);

	TSet<FSoftObjectPath> Paths;
	TSet<FSoftObjectPath> Notifies;
	TSet<FGameplayTag> Cues;

private:
	FEGPreloadHistory& History;
	TSet<const UEGHeroDataAsset*> CombatForms;
};
