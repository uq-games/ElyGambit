#pragma once
#if WITH_DEV_AUTOMATION_TESTS

#include "NiagaraComponent.h"
#include "NiagaraSimCache.h"
#include "NiagaraSystem.h"

namespace EGSignetSamples
{
	inline FLinearColor ReadPin(const UNiagaraComponent& Instance)
	{
		const FNiagaraVariable Key(FNiagaraTypeDefinition::GetColorDef(), TEXT("User.Signet"));
		return Instance.GetOverrideParameters().GetParameterValueOrDefault<FLinearColor>(Key, FLinearColor::Transparent);
	}

	// A correct override does not imply that the compiled update actually wrote
	// Particles.Color. Capture one simulated frame, including the mesh emitter.
	inline bool Inspect(UNiagaraComponent& Component, const FString& Label, TConstArrayView<FLinearColor> Recent)
	{
		auto* Frame = NewObject<UNiagaraSimCache>(GetTransientPackage());
		if (Recent.IsEmpty() || !Component.GetAsset() ||
			!Frame->BeginWrite(FNiagaraSimCacheCreateParameters::CreateForDebugging(), &Component)) return false;
		const bool bSaved = Frame->WriteFrame(&Component);
		if (!Frame->EndWrite() || !bSaved || Frame->GetNumFrames() != 1) return false;
		const auto Names = Frame->GetEmitterNames();
		bool bValid = !Names.IsEmpty() && Names.Num() == Component.GetAsset()->GetEmitterHandles().Num() &&
					  Names.Num() == Frame->GetNumEmitters();
		for (const auto Name : Names)
		{
			TArray<FLinearColor> Particles;
			Frame->ReadColorAttribute(Particles, TEXT("Color"), Name);
			const auto Actual = Particles.IsEmpty() ? FLinearColor::Transparent : Particles[0];
			const auto* Match = Recent.FindByPredicate([&](FLinearColor Value) { return Actual.Equals(Value, .0006f); });
			const auto Expected = Match ? *Match : Recent.Last();
			const bool bAll = Match && !Particles.IsEmpty() && !Particles.ContainsByPredicate(
				[&](FLinearColor Color) { return !Color.Equals(Expected, .0006f); });
			UE_LOG(LogTemp, Display, TEXT("EG pigment id=%s layer=%s count=%d actual=(%.4f,%.4f,%.4f,%.4f) expected=(%.4f,%.4f,%.4f,%.4f) all=%d"),
				*Label, *Name.ToString(), Particles.Num(), Actual.R, Actual.G, Actual.B, Actual.A,
				Expected.R, Expected.G, Expected.B, Expected.A, bAll);
			bValid &= bAll;
		}
		return bValid;
	}
}

#endif
