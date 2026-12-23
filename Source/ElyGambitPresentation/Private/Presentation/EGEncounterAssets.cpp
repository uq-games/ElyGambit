#include "Presentation/EGEncounterAssets.h"

#include "AbilitySystemGlobals.h"
#include "EGAbilitySet.h"
#include "EGAssetReferences.h"
#include "EGHeroDataAsset.h"
#include "GameplayCueManager.h"
#include "GameplayCueSet.h"

void FEGPreloadHistory::RetainNew(TSet<FSoftObjectPath>& Paths)
{
	Paths.Remove(FSoftObjectPath());
	if (Paths.IsEmpty())
	{
		return;
	}
	Paths = Paths.Difference(Requested);
	Requested.Append(Paths);
}

void FEGEncounterAssets::Add(const UEGAbilitySet* Set)
{
	if (Set)
	{
		for (const auto& Pair : Set->Cues)
		{
			Cues.Add(Pair.Value);
		}
	}
}

namespace
{
	void CollectProfile(const FEGUnitPresentationProfile& Profile, TSet<FSoftObjectPath>& Paths)
	{
		// The cue notify owns FX selection. Only the motion trail is read directly.
		if (const auto* Trail = Profile.Effects.Find(TEXT("Glide")))
		{
			Paths.Add(Trail->ToSoftObjectPath());
		}
		// Skip the gallery and unused form artwork without copying meshes, motions or audio banks.
		static const FName Gallery = GET_MEMBER_NAME_CHECKED(FEGUnitPresentationProfile, Effects);
		static const FName Artwork = GET_MEMBER_NAME_CHECKED(FEGUnitPresentationProfile, FormArtwork);
		for (TFieldIterator<FProperty> Field(FEGUnitPresentationProfile::StaticStruct()); Field; ++Field)
		{
			const FName Name = Field->GetFName();
			if (Name != Gallery && Name != Artwork)
			{
				EGAssetReferences::Collect(**Field, Field->ContainerPtrToValuePtr<void>(&Profile), Paths);
			}
		}
	}
} // namespace

void FEGEncounterAssets::Add(const UEGHeroDataAsset* Form, bool bOffer)
{
	if (!Form)
	{
		return;
	}
	// A run pins the catalog and every path requested so far. An offer can
	// become a combatant later, including within the same revision.
	bool bKnownProfile = false;
	History.Profiles.Add(Form, &bKnownProfile);
	const auto& Profile = Form->PresentationProfile;
	if (!bKnownProfile)
	{
		CollectProfile(Profile, Paths);
	}
	if (bOffer)
	{
		if (bKnownProfile)
		{
			return;
		}
	}
	else
	{
		bool bVisited = false;
		CombatForms.Add(Form, &bVisited);
		if (bVisited)
		{
			return;
		}
		Cues.Add(Profile.AccentCue);
		Cues.Add(Profile.ImpactCue);
		Add(Form->AbilitySet.Get());
	}
	for (const auto& Child : Form->SummonUnits)
	{
		Add(Child.Get(), bOffer);
	}
}

void FEGEncounterAssets::IncludeNotifies(bool bRewards, bool bPrepareScripts)
{
	auto* Manager = UAbilitySystemGlobals::Get().GetGameplayCueManager();
	const auto* Library = Manager ? Manager->GetRuntimeCueSet() : nullptr;
	if (!Library)
	{
		return;
	}
	for (const auto& Entry : Library->GameplayCueData)
	{
		if (History.Requested.Contains(Entry.GameplayCueNotifyObj))
		{
			continue;
		}
		const auto Tag = Entry.GameplayCueTag;
		const auto Name = Tag.ToString();
		if ((bPrepareScripts &&
			 (Name.StartsWith(TEXT("GameplayCue.Hero.")) || Name.StartsWith(TEXT("GameplayCue.Boss.")))) ||
			Name.StartsWith(TEXT("GameplayCue.Board.")) || Cues.Contains(Tag) ||
			Name.StartsWith(TEXT("GameplayCue.Combat.")) || Name.StartsWith(TEXT("GameplayCue.Monster.")) ||
			(bRewards && Name.StartsWith(TEXT("GameplayCue.Reward."))))
		{
			Notifies.Add(Entry.GameplayCueNotifyObj);
		}
	}
}
