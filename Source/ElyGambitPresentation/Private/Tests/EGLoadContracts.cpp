#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "AbilitySystemGlobals.h"
#include "GameplayCueSet.h"
#include "Presentation/EGScenePreload.h"
#include "Run/EGRunTypes.h"

#if WITH_EDITOR
#include "EGCardDataAsset.h"
#include "EGHeroDataAsset.h"
#include "Engine/AssetManager.h"
#include "Engine/Texture2D.h"
#endif

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGStreamingLibrary, "ElyGambit.Contract.Presentation.StreamingCueLibrary",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FEGStreamingLibrary::RunTest(const FString&)
{
	auto* Manager = UAbilitySystemGlobals::Get().GetGameplayCueManager();
	const auto* Configured = Cast<UEGStreamingCueManager>(Manager);
	if (!TestNotNull(TEXT("GAS selects the project's streaming manager"), Configured)) return false;
	TestFalse(TEXT("Discovery must not implicitly load every cue"), Configured->ShouldAsyncLoadRuntimeObjectLibraries());
	const auto* Cues = Manager->GetRuntimeCueSet();
	if (!TestNotNull(TEXT("Runtime cue registry"), Cues)) return false;
	int32 Rewards = 0;
	for (const auto& Entry : Cues->GameplayCueData)
	{
		TestTrue(Entry.GameplayCueTag.ToString(), Entry.GameplayCueNotifyObj.IsValid());
		Rewards += Entry.GameplayCueTag.ToString().StartsWith(TEXT("GameplayCue.Reward.Signet."));
	}
	TestEqual(TEXT("All signets discoverable without instantiating them"), Rewards, 20);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGPreloadPolicy, "ElyGambit.Contract.Presentation.StreamBudget",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FEGPreloadPolicy::RunTest(const FString&)
{
	using Phase = EEGRunPhase;
	TestEqual(TEXT("Idle menu"), UEGScenePreload::BudgetMs(Phase::Inactive, false), 4.);
	TestEqual(TEXT("Planning"), UEGScenePreload::BudgetMs(Phase::Preparation, false), 2.5);
	for (const auto Value : {Phase::Preparation, Phase::Opening, Phase::Reward, Phase::Inactive})
		TestEqual(TEXT("Do not submit new work during drag"), UEGScenePreload::BudgetMs(Value, true), 0.);
	for (const auto Value : {Phase::Combat, Phase::Settlement, Phase::Finished, Phase::Loading})
		TestEqual(TEXT("No presentation warmup during play or resolution"), UEGScenePreload::BudgetMs(Value, false), 0.);
#if WITH_EDITOR
	auto& Assets = UAssetManager::Get();
	TArray<FPrimaryAssetId> Cards;
	Assets.GetPrimaryAssetIdList(TEXT("Card"), Cards);
	TestTrue(TEXT("Complete roster"), Cards.Num() >= 12);
	for (const auto& Id : Cards)
	{
		const auto* Data = Cast<UEGCardDataAsset>(Assets.GetPrimaryAssetPath(Id).TryLoad());
		if (!TestNotNull(Id.ToString(), Data)) continue;
		const auto* Hero = Data->HeroAsset.Get();
		if (!TestNotNull(TEXT("Card hero"), Hero)) continue;
		for (const auto& Image : {Data->CardArtwork, Hero->PresentationProfile.Portrait})
		{
			const auto* Texture = Image.LoadSynchronous();
			if (!TestNotNull(Image.ToString(), Texture)) continue;
			TestEqual(Image.ToString() + TEXT(" maximum extent"), int32(Texture->MaxTextureSize), 1024);
			TestFalse(Image.ToString() + TEXT(" may stream"), bool(Texture->NeverStream));
			TestTrue(Image.ToString() + TEXT(" block compression"), Texture->CompressionSettings == TC_BC7);
			TestTrue(Image.ToString() + TEXT(" valid BC dimensions"), Texture->ResizeDuringBuildX > 0 &&
				Texture->ResizeDuringBuildY > 0 && Texture->ResizeDuringBuildX % 4 == 0 &&
				Texture->ResizeDuringBuildY % 4 == 0 && Texture->ResizeDuringBuildX <= 1024 && Texture->ResizeDuringBuildY <= 1024);
		}
	}
#endif
	return !HasAnyErrors();
}
#endif
