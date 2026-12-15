#pragma once

#include "Curves/CurveFloat.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Presentation/EGSourceEffect.h"

namespace EGMaterialCurves
{
	// Each track samples its own local clock. Never mutate a shared material asset.
	inline void Apply(const FEGSourceEffectTrack& Track, UMaterialInstanceDynamic& Material, float LocalAge)
	{
		for (const auto& Curve : Track.MaterialCurves)
		{
			if (IsValid(Curve.Value.Get()))
			{
				Material.SetScalarParameterValue(Curve.Key, Curve.Value->GetFloatValue(LocalAge));
			}
		}
	}
}
