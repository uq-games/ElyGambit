#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "EGLivePatchProvider.generated.h"

// A value copy belongs to one run. Absence of an override preserves the authored rule.
struct ELYGAMBITCORE_API FEGRunConfigSnapshot
{
	int32 Revision = 0;
	TOptional<int32> StartingGold;

	bool IsValid() const
	{
		return Revision == 0 ? !StartingGold.IsSet()
			: Revision > 0 && StartingGold.IsSet() && StartingGold.GetValue() >= 0 && StartingGold.GetValue() <= 99;
	}
};

UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UEGLivePatchProvider : public UInterface
{
	GENERATED_BODY()
};

class ELYGAMBITCORE_API IEGLivePatchProvider
{
	GENERATED_BODY()

public:
	virtual FEGRunConfigSnapshot CaptureRunConfig() const = 0;
};
