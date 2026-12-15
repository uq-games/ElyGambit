#pragma once

#include "CoreMinimal.h"
#include "MVVMViewModelBase.h"
#include "EGViewModel.generated.h"

class UEGViewModelSubsystem;

/** Shared sources are installed from the game-instance collection before the widget binds. */
UCLASS(Abstract, BlueprintType, meta = (MVVMAllowedContextCreationType = "Manual"))
class ELYGAMBITUI_API UEGViewModel : public UMVVMViewModelBase
{
	GENERATED_BODY()
public:
	virtual void Connect() {}
	virtual void Disconnect() {}
	UEGViewModelSubsystem& Session() const;
};
