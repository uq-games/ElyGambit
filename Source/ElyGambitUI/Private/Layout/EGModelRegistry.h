#pragma once

#include "CoreMinimal.h"

class UEGViewModel;
class UEGViewModelSubsystem;
class UMVVMViewModelCollectionObject;

namespace EGModels
{
	using FInstances = TArray<TObjectPtr<UEGViewModel>>;

	// One game-instance collection can outlive several board worlds.
	// Only a complete set may be connected or used for manual MVVM binding.
	FInstances Install(UEGViewModelSubsystem& Owner, UMVVMViewModelCollectionObject& Registry);
	void Release(UMVVMViewModelCollectionObject& Registry, const FInstances& Models);
} // namespace EGModels
