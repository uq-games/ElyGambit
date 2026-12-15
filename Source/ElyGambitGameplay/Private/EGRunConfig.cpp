#include "EGRunConfig.h"
#include "Engine/GameInstance.h"

FEGRunConfigSnapshot EGRunConfig::Capture(UGameInstance* Instance)
{
	FEGRunConfigSnapshot Result;
	if (!IsValid(Instance))
	{
		return Result;
	}

	int32 Count = 0;
	Instance->ForEachSubsystem<UGameInstanceSubsystem>(
		[&](UGameInstanceSubsystem* Subsystem)
		{
			if (const auto* Provider = Cast<IEGLivePatchProvider>(Subsystem))
			{
				++Count;
				Result = Provider->CaptureRunConfig();
			}
		});
	// An optional plugin may be absent. Never choose by registration order.
	return Count == 1 && Result.IsValid() ? Result : FEGRunConfigSnapshot{};
}
