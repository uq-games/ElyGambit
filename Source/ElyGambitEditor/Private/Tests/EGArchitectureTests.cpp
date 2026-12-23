#if WITH_DEV_AUTOMATION_TESTS
#include "Actor/EGBoardORCA.h"
#include "EGCombatMath.h"
#include "EGGameplayTags.h"
#include "EGViewportProjection.h"
#include "EGLivePatchProvider.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameplayTagsManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Presentation/EGBoardFraming.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGModuleContractTest, "ElyGambit.Architecture.PublicContracts",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGModuleContractTest::RunTest(const FString&)
{
	TestEqual(TEXT("Armor is applied once"), FEGCombatMath::DefenseFactor(100.f, 100.f, 1.f), .5f);
	TestTrue(TEXT("A stun belongs to the control family"), EGTags::ControlStun.GetTag().MatchesTag(EGTags::Control));
	for (const FName Name :
		 {FName(TEXT("Ability.BasicAttack")), FName(TEXT("Event.Anim.Hit")), FName(TEXT("State.Combat.Active")),
		  FName(TEXT("GameplayCue.Board.Merge")), FName(TEXT("UI.Layer.Modal"))})
	{
		TestTrue(*Name.ToString(), UGameplayTagsManager::Get().RequestGameplayTag(Name, false).IsValid());
	}

	TArray<FEGORCAAgent> Agents;
	FEGORCAAgent& Runner = Agents.AddDefaulted_GetRef();
	Runner.MaxSpeed = 150.;
	Runner.PreferredVelocity = FVector2D(300., 0.);
	TArray<FVector2D> Velocities;
	EGBoardORCA::ComputeVelocities(Agents, {}, 1. / 60., Velocities);
	if (!TestEqual(TEXT("One velocity per agent"), Velocities.Num(), 1))
	{
		return false;
	}
	TestTrue(TEXT("Speed limited"), Velocities[0].Equals(FVector2D(150., 0.), 1.e-4));
	Agents[0].bMovable = false;
	EGBoardORCA::ComputeVelocities(Agents, {}, 1. / 60., Velocities);
	TestTrue(TEXT("No stale velocity on immobilization"), Velocities.Num() == 1 && Velocities[0].IsZero());
	FVector2D Screen(33., 44.);
	TestFalse(TEXT("No projection during viewport teardown"),
			  EGViewportProjection::TryProject(nullptr, FVector::ZeroVector, Screen));
	TestEqual(TEXT("Failed projection does not create a corner hit"), Screen, FVector2D(33., 44.));
	FVector Camera = FVector::ZeroVector;
	TestFalse(
		TEXT("Empty board cannot be framed"),
		FEGBoardFraming::Solve({}, FVector::ZeroVector, FRotator::ZeroRotator, 70.f, FVector2D(1920., 1080.), Camera));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGPatchProviderTest, "ElyGambit.Architecture.BaseVersion",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGPatchProviderTest::RunTest(const FString&)
{
	TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GEngine));
	Instance->InitializeStandalone();
	UWorld* World = Instance->GetWorld();
	ON_SCOPE_EXIT
	{
		Instance->Shutdown();
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
	};
	int32 Providers = 0;
	Instance->ForEachSubsystem<UGameInstanceSubsystem>(
		[&](UGameInstanceSubsystem* Subsystem)
		{
			if (auto* Provider = Cast<IEGLivePatchProvider>(Subsystem))
			{
				++Providers;
				const auto Snapshot = Provider->CaptureRunConfig();
				const auto Status = Provider->ReadPatchStatus();
				TestTrue(TEXT("Verified 1.0 configuration or authored baseline"),
						 Snapshot.IsValid() && Snapshot.Revision == Status.Active.Revision &&
							 Snapshot.StartingGold == Status.Active.StartingGold &&
							 Status.State != EEGManifestState::Unavailable);
				auto Copy = Snapshot;
				Copy.Revision = 0;
				Copy.StartingGold = 9;
				TestFalse(TEXT("Unversioned overrides rejected"), Copy.IsValid());
				TestTrue(TEXT("No write-through"), Provider->CaptureRunConfig().StartingGold == Snapshot.StartingGold &&
													   Provider->CaptureRunConfig().Revision == Snapshot.Revision);
				TestTrue(TEXT("The packaged issuer has verified the signed baseline"), Status.bBaselineVerified);
				TestFalse(TEXT("No confirmation without a live title scene"),
						  Status.bCanConfirm ||
							  Provider->ConfirmManifest(Status.Pending.IsSet() ? Status.Pending->Revision : 0));
			}
		});
	TestEqual(TEXT("Exactly one provider for this game instance"), Providers, 1);
	return true;
}
#endif
