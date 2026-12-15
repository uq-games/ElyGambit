#pragma once

#include "LevelSequence.h"
#include "LevelSequencePlayer.h"
#include "MovieScene.h"

namespace EGSceneTiming
{
	inline double Marker(ULevelSequence* Sequence, const TCHAR* Name)
	{
		auto* Scene = Sequence ? Sequence->GetMovieScene() : nullptr;
		if (!Scene)
		{
			return -1.;
		}
		const int32 Index = Scene->FindMarkedFrameByLabel(Name);
		const auto& Markers = Scene->GetMarkedFrames();
		return Markers.IsValidIndex(Index) ? Scene->GetTickResolution().AsSeconds(Markers[Index].GetStartFrame()) : -1.;
	}

	inline double Blend(double Position, double Start, double End)
	{
		const double T = FMath::Clamp((Position - Start) / FMath::Max(.001, End - Start), 0., 1.);
		return T * T * (3. - 2. * T);
	}
} // namespace EGSceneTiming
