#pragma once

#include "Run/EGRunDirectorSubsystem.h"

// A phase change can spawn actors, grant GAS sets and call game/UI listeners.
// Closing one of those listeners must not release actors under another one.
// This is a game-thread reentrancy guard, never a cross-thread lock.
class UEGRunDirectorSubsystem::FPublication final : private FNoncopyable
{
public:
	explicit FPublication(UEGRunDirectorSubsystem& InOwner) : Owner(InOwner), bNested(InOwner.bChanging)
	{
		Owner.bChanging = true;
	}

	~FPublication()
	{
		Owner.bChanging = bNested;
		if (!bNested && Cancelled())
		{
			Owner.RetireRun();
		}
	}

	bool Cancelled() const { return Owner.bStopRequested; }

private:
	UEGRunDirectorSubsystem& Owner;
	const bool bNested;
};
