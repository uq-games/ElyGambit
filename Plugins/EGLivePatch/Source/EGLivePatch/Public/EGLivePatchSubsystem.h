#pragma once

#include "EGLivePatchProvider.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "EGLivePatchSubsystem.generated.h"

// Per-game-instance storage. No world, widget or HTTP object escapes into the snapshot.
UCLASS()
class EGLIVEPATCH_API UEGLivePatchSubsystem final : public UGameInstanceSubsystem, public IEGLivePatchProvider
{
	GENERATED_BODY()

public:
	virtual FEGRunConfigSnapshot CaptureRunConfig() const override { return Confirmed; }
	virtual void Deinitialize() override;

private:
	FEGRunConfigSnapshot Confirmed;
};
