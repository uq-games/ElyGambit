#pragma once

#include "EGLivePatchProvider.h"

class UGameInstance;

namespace EGRunConfig
{
	ELYGAMBITGAMEPLAY_API FEGRunConfigSnapshot Capture(UGameInstance* Instance);
}
