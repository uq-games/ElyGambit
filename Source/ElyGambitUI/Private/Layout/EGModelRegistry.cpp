#include "Layout/EGModelRegistry.h"

#include "Layout/EGViewModelSubsystem.h"
#include "Types/MVVMViewModelCollection.h"
#include "UObject/StrongObjectPtr.h"
#include "ViewModels/EGMenuViewModels.h"
#include "ViewModels/EGBoardViewModels.h"
#include "ViewModels/EGCombatViewModels.h"
#include "ViewModels/EGStigmataViewModel.h"
#include "ViewModels/EGCombatFeedbackViewModel.h"

namespace
{
	FMVVMViewModelContext ContextFor(UClass* Class)
	{
		FMVVMViewModelContext Key;
		Key.ContextClass = Class;
		Key.ContextName = Class->GetFName();
		return Key;
	}
} // namespace

void EGModels::Release(UMVVMViewModelCollectionObject& Registry, const FInstances& Models)
{
	for (const auto& Model : Models)
	{
		const auto Key = ContextFor(Model->GetClass());
		if (Registry.FindViewModelInstance(Key) == Model)
		{
			Registry.RemoveViewModel(Key);
		}
	}
}

EGModels::FInstances EGModels::Install(UEGViewModelSubsystem& Owner, UMVVMViewModelCollectionObject& Registry)
{
	if (Owner.IsClosing())
	{
		return {};
	}
	UClass* const Classes[] = {UEGSceneViewModel::StaticClass(),		  UEGSettingsViewModel::StaticClass(),
							   UEGLivePatchViewModel::StaticClass(),	  UEGMatchViewModel::StaticClass(),
							   UEGEconomyViewModel::StaticClass(),		  UEGHandViewModel::StaticClass(),
							   UEGUnitInspectionViewModel::StaticClass(), UEGBattleStatsViewModel::StaticClass(),
							   UEGBossStatusViewModel::StaticClass(),	  UEGStigmataViewModel::StaticClass(),
							   UEGResultsViewModel::StaticClass(),		  UEGCombatFeedbackViewModel::StaticClass()};

	for (UClass* Class : Classes)
	{
		if (Registry.FindViewModelInstance(ContextFor(Class)))
		{
			return {};
		}
	}

	// Until the subsystem accepts the complete array, a collection listener
	// can remove any of our entries and trigger GC inside the same call.
	TArray<TStrongObjectPtr<UEGViewModel>, TInlineAllocator<UE_ARRAY_COUNT(Classes)>> Pins;
	FInstances Pending;
	Pending.Reserve(UE_ARRAY_COUNT(Classes));
	for (UClass* Class : Classes)
	{
		const auto Key = ContextFor(Class);
		auto* Model = NewObject<UEGViewModel>(&Owner, Class);
		Pins.Emplace(Model);
		Pending.Add(Model);
		if (!Registry.AddViewModelInstance(Key, Model) || Owner.IsClosing() ||
			Registry.FindViewModelInstance(Key) != Model)
		{
			Release(Registry, Pending);
			return {};
		}
	}

	// A later notification may also have replaced an earlier key.
	for (const auto& Model : Pending)
	{
		if (Registry.FindViewModelInstance(ContextFor(Model->GetClass())) != Model)
		{
			Release(Registry, Pending);
			return {};
		}
	}
	return Pending;
}
