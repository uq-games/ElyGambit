#if WITH_DEV_AUTOMATION_TESTS
#include "Layout/EGModelRegistry.h"

#include "Engine/World.h"
#include "Layout/EGViewModelSubsystem.h"
#include "Misc/AutomationTest.h"
#include "Types/MVVMViewModelCollection.h"
#include "ViewModels/EGCombatFeedbackViewModel.h"
#include "ViewModels/EGMenuViewModels.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGModelRegistryContract, "ElyGambit.Contract.UI.ModelRegistry",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGModelRegistryContract::RunTest(const FString&)
{
	auto* First = NewObject<UEGViewModelSubsystem>(NewObject<UWorld>());
	auto* Second = NewObject<UEGViewModelSubsystem>(NewObject<UWorld>());
	auto* Shared = NewObject<UMVVMViewModelCollectionObject>();
	auto Context = [](UClass* Class)
	{
		FMVVMViewModelContext Key;
		Key.ContextClass = Class;
		Key.ContextName = Class->GetFName();
		return Key;
	};
	const auto Scene = Context(UEGSceneViewModel::StaticClass());
	const auto Feedback = Context(UEGCombatFeedbackViewModel::StaticClass());
	const auto Prior = EGModels::Install(*First, *Shared);
	if (!TestEqual(TEXT("All required models registered"), Prior.Num(), 12))
	{
		return false;
	}

	int32 Notifications = 0;
	auto Handle = Shared->OnCollectionChanged().AddLambda([&]() { ++Notifications; });
	TestTrue(TEXT("Second world waits for the first"), EGModels::Install(*Second, *Shared).IsEmpty());
	TestEqual(TEXT("No partial replacement"), Notifications, 0);
	Shared->OnCollectionChanged().Remove(Handle);
	EGModels::Release(*Shared, Prior);
	TestNull(TEXT("Old world released"), Shared->FindViewModelInstance(Scene));

	// A synchronous collection observer can take a later key after the
	// preflight. Only our successful registrations may be rolled back.
	auto* Foreign = NewObject<UEGCombatFeedbackViewModel>(First);
	bool bInjected = false;
	Handle = Shared->OnCollectionChanged().AddLambda(
		[&]()
		{
			if (!bInjected && Shared->FindViewModelInstance(Scene))
			{
				bInjected = true;
				Shared->AddViewModelInstance(Feedback, Foreign);
			}
		});
	const auto Cancelled = EGModels::Install(*Second, *Shared);
	Shared->OnCollectionChanged().Remove(Handle);
	TestTrue(TEXT("Reentrant collision fails the whole install"), bInjected && Cancelled.IsEmpty());
	TestNull(TEXT("Early registration rolled back"), Shared->FindViewModelInstance(Scene));
	TestTrue(TEXT("Foreign registration retained"), Shared->FindViewModelInstance(Feedback) == Foreign);
	Shared->RemoveViewModel(Feedback);

	// An observer can withdraw a key during AddInstance itself. The rest of
	// this world must never be exposed once the first registration is lost.
	bool bWithdrawn = false, bPublishedAfterWithdrawal = false;
	Handle = Shared->OnCollectionChanged().AddLambda(
		[&]()
		{
			if (!bWithdrawn && Shared->FindViewModelInstance(Scene))
			{
				bWithdrawn = true;
				Shared->RemoveViewModel(Scene);
			}
			bPublishedAfterWithdrawal |= Shared->FindViewModelInstance(Feedback) != nullptr;
		});
	const auto Withdrawn = EGModels::Install(*Second, *Shared);
	Shared->OnCollectionChanged().Remove(Handle);
	TestTrue(TEXT("Lost registration aborts immediately"),
			 bWithdrawn && Withdrawn.IsEmpty() && !bPublishedAfterWithdrawal);
	TestNull(TEXT("No stranded key after rollback"), Shared->FindViewModelInstance(Scene));

	const auto Next = EGModels::Install(*Second, *Shared);
	TestEqual(TEXT("Can retry when previous keys are gone"), Next.Num(), Prior.Num());
	EGModels::Release(*Shared, Prior);
	auto* Current = Shared->FindViewModelInstance(Scene);
	TestTrue(TEXT("Late old-world teardown cannot erase the new model"), Current && Current->GetOuter() == Second);
	EGModels::Release(*Shared, Next);
	TestNull(TEXT("No remaining player feedback"), Shared->FindViewModelInstance(Feedback));
	// The world may end while the first context is being published.
	int32 Changes = 0;
	Handle = Shared->OnCollectionChanged().AddLambda(
		[&]()
		{
			++Changes;
			if (!First->IsClosing() && Shared->FindViewModelInstance(Scene))
			{
				First->OnWorldEndPlay(*First->GetWorld());
			}
		});
	const auto DuringTravel = EGModels::Install(*First, *Shared);
	Shared->OnCollectionChanged().Remove(Handle);
	TestTrue(TEXT("World teardown stops publication"), First->IsClosing() && DuringTravel.IsEmpty());
	TestEqual(TEXT("Only the first add and its rollback are visible"), Changes, 2);
	TestNull(TEXT("Retired world left no scene context"), Shared->FindViewModelInstance(Scene));
	return true;
}
#endif
