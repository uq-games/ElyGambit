#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Presentation/EGEncounterAssets.h"
#include "EGAbilitySet.h"
#include "EGAssetReferences.h"
#include "EGHeroDataAsset.h"
#include "Engine/AssetManager.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGEncounterAssetsContract, "ElyGambit.Contract.Presentation.EncounterAssetPlan",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGEncounterAssetsContract::RunTest(const FString&)
{
	auto& Assets = UAssetManager::Get();
	TArray<FPrimaryAssetId> Ids;
	Assets.GetPrimaryAssetIdList(TEXT("Hero"), Ids);
	if (!TestFalse(TEXT("Hero catalog is available"), Ids.IsEmpty()))
	{
		return false;
	}
	TArray<TStrongObjectPtr<UEGHeroDataAsset>> Forms;
	TArray<TStrongObjectPtr<UEGAbilitySet>> Sets;
	TSet<FSoftObjectPath> Expected;
	TSet<FGameplayTag> ExpectedCues;
	for (const auto& Id : Ids)
	{
		auto* Form = Cast<UEGHeroDataAsset>(Assets.GetPrimaryAssetPath(Id).TryLoad());
		if (!TestNotNull(Id.ToString(), Form))
		{
			return false;
		}
		Forms.Emplace(Form);

		// Reference selection from before the incremental planner. Deliberately copy
		// here so that an erroneous property exclusion cannot pass its own test.
		auto Profile = Form->PresentationProfile;
		if (const auto* Trail = Profile.Effects.Find(TEXT("Glide")))
		{
			Expected.Add(Trail->ToSoftObjectPath());
		}
		Profile.Effects.Reset();
		Profile.FormArtwork.Reset();
		EGAssetReferences::CollectStruct(Profile, Expected);
		ExpectedCues.Add(Profile.AccentCue);
		ExpectedCues.Add(Profile.ImpactCue);
		if (auto* Set = Form->AbilitySet.LoadSynchronous())
		{
			Sets.Emplace(Set);
			for (const auto& Pair : Set->Cues)
			{
				ExpectedCues.Add(Pair.Value);
			}
		}
	}
	Expected.Remove(FSoftObjectPath());
	FEGPreloadHistory Run;
	FEGEncounterAssets Shop(Run);
	for (const auto& Form : Forms)
	{
		Shop.Add(Form.Get(), true);
	}
	Run.RetainNew(Shop.Paths);
	TestTrue(TEXT("Preview profiles match the catalog, without the gallery"),
			 !Expected.IsEmpty() && Expected.Num() == Shop.Paths.Num() && Expected.Difference(Shop.Paths).IsEmpty());
	TestTrue(TEXT("Offers alone never request combat cues"), Shop.Cues.IsEmpty());

	FEGEncounterAssets Bought(Run);
	for (const auto& Form : Forms)
	{
		Bought.Add(Form.Get());
	}
	TestTrue(TEXT("A new revision does not walk already requested profile references"), Bought.Paths.IsEmpty());
	TestTrue(TEXT("Buying an offer still activates its own and its summons' cues"),
			 !ExpectedCues.IsEmpty() && ExpectedCues.Num() == Bought.Cues.Num() &&
				 ExpectedCues.Difference(Bought.Cues).IsEmpty());
	Bought.IncludeNotifies(true);
	TestFalse(TEXT("Production notify paths available"), Bought.Notifies.IsEmpty());
	Run.RetainNew(Bought.Notifies);
	FEGEncounterAssets Repeated(Run);
	for (const auto& Form : Forms)
	{
		Repeated.Add(Form.Get());
	}
	Repeated.IncludeNotifies(true);
	TestTrue(TEXT("Repeated combat refresh does not queue pinned notifies"), Repeated.Notifies.IsEmpty());

	FEGPreloadHistory NextRun;
	FEGEncounterAssets Mixed(NextRun);
	for (const auto& Form : Forms)
	{
		Mixed.Add(Form.Get(), true);
		Mixed.Add(Form.Get());
	}
	NextRun.RetainNew(Mixed.Paths);
	TestTrue(TEXT("Menu or previous run pins cannot suppress a new run"), Expected.Difference(Mixed.Paths).IsEmpty());
	TestTrue(TEXT("Combat takes precedence even if a form was first seen in a shop"),
			 ExpectedCues.Difference(Mixed.Cues).IsEmpty());

	// Wall time is diagnostic only. Test the resulting requests, not host speed.
	for (int32 Pass = 0; Pass < 3; ++Pass)
	{
		FEGPreloadHistory Replay;
		const double Start = FPlatformTime::Seconds();
		for (int32 Revision = 0; Revision < 32; ++Revision)
		{
			FEGEncounterAssets Batch(Replay);
			for (const auto& Form : Forms)
			{
				Batch.Add(Form.Get());
			}
			Batch.IncludeNotifies(true);
			Batch.Paths.Append(Batch.Notifies);
			Replay.RetainNew(Batch.Paths);
		}
		const double Elapsed = (FPlatformTime::Seconds() - Start) * 1000.;
		TestTrue(TEXT("Same request set over repeated revisions"),
				 Run.Requested.Num() == Replay.Requested.Num() && Run.Requested.Difference(Replay.Requested).IsEmpty());
		AddInfo(FString::Printf(TEXT("ENCOUNTER_PLAN=forms %d paths %d revisions 32 ms %.3f"), Forms.Num(),
								Replay.Requested.Num(), Elapsed));
	}
	return !HasAnyErrors();
}
#endif
