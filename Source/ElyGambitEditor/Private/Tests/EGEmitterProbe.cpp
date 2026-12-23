#if WITH_DEV_AUTOMATION_TESTS

#include "EGEffectReview.h"
#include "AbilitySystemGlobals.h"
#include "GameplayCueManager.h"
#include "GameplayCueSet.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSimCache.h"
#include "NiagaraSimCacheCapture.h"
#include "NiagaraSystem.h"
#include "Presentation/EGCombatCue.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
	// Dedicated solo components, synchronously sampled and retired before the live
	// series. Do not step a real gameplay effect or count these records as cue hits.
	void ReadEmitterLayers(UWorld& World, FAutomationTestBase& Test, UNiagaraSystem& System, EEGEffectOrigin Origin)
	{
		auto* Probe = UNiagaraFunctionLibrary::SpawnSystemAtLocation(&World, &System, FVector::ZeroVector,
			FRotator::ZeroRotator, FVector::OneVector, false, false, ENCPoolMethod::None, false);
		if (!Test.TestNotNull(*System.GetName(), Probe)) return;
		Probe->SetForceSolo(true);
		const FVector Heading(.6, -.8, 0.);
		if (Origin == EEGEffectOrigin::Flight) Probe->SetVariableVec3(TEXT("User.Flight"), Heading);
		if (Origin == EEGEffectOrigin::Beam) Probe->SetVariableVec3(TEXT("User.BeamOffset"), FVector(403., 270., 61.));
		Probe->Activate(true);
		TSet<FName> Seen;
		int32 Previous = 0;
		for (const int32 Frame : {4, 12, 21, 32, 52, 80, 121, 160})
		{
			Probe->AdvanceSimulation(Frame - Previous, 1.f / 60.f);
			Previous = Frame;
			if (!Probe->IsActive()) break;
			TStrongObjectPtr<UNiagaraSimCache> Cache(NewObject<UNiagaraSimCache>(GetTransientPackage(), NAME_None, RF_Transient));
			FNiagaraSimCacheCapture Capture;
			UNiagaraSimCache* Sample = nullptr;
			if (!Capture.CaptureCurrentFrameImmediate(Cache.Get(), FNiagaraSimCacheCreateParameters{}, Probe, Sample, false))
				continue;
			const auto Names = Sample->GetEmitterNames();
			for (int32 I = 0; I < Names.Num(); ++I)
			{
				const FName Name = Names[I];
				const int32 Count = Sample->GetEmitterNumInstances(I, 0);
				if (Count < 1 || Seen.Contains(Name)) continue;
				TArray<FVector2D> Sizes;
				TArray<FVector> Axes, Facing;
				TArray<float> Ages, Ribbons;
				Sample->ReadVector2Attribute(Sizes, TEXT("SpriteSize"), Name);
				Sample->ReadVectorAttribute(Axes, TEXT("SpriteAlignment"), Name);
				Sample->ReadVectorAttribute(Facing, TEXT("SpriteFacing"), Name);
				Sample->ReadFloatAttribute(Ages, TEXT("NormalizedAge"), Name);
				Sample->ReadFloatAttribute(Ribbons, TEXT("RibbonWidth"), Name);
				if (Ages.Num() && Ages[0] <= .001f) continue;
				const double Width = Sizes.Num() ? Sizes[0].X : Ribbons.Num() ? Ribbons[0] : -1.;
				const double Height = Sizes.Num() ? Sizes[0].Y : -1.;
				const double Dot = Axes.Num() ? FVector::DotProduct(Axes[0],
					Origin == EEGEffectOrigin::Flight ? Heading : FVector::RightVector) : -2.;
				Test.AddInfo(FString::Printf(TEXT("FX probe=%s layer=%s frame=%d n=%d width=%.3f height=%.3f age=%.5f axis=%.4f facing=%.4f"),
					*System.GetName(), *Name.ToString(), Frame, Count, Width, Height, Ages.Num() ? Ages[0] : -1.f,
					Dot, Facing.Num() ? Facing[0].Z : -2.));
				Seen.Add(Name);
			}
			if (Seen.Num() == System.GetEmitterHandles().Num()) break;
		}
		Test.TestEqual(*(System.GetName() + TEXT(" active layers")), Seen.Num(), System.GetEmitterHandles().Num());
		Probe->DeactivateImmediate();
		Probe->DestroyComponent();
	}
}

void FEGEffectReview::ProbeCatalog(UWorld& World)
{
	auto* Manager = UAbilitySystemGlobals::Get().GetGameplayCueManager();
	auto* Cues = Manager ? Manager->GetRuntimeCueSet() : nullptr;
	if (!Test.TestNotNull(TEXT("Probe cue set"), Cues)) return;
	TSet<UNiagaraSystem*> ProbedSystems;
	for (const auto& Entry : Cues->GameplayCueData)
	{
		const FString Tag = Entry.GameplayCueTag.ToString();
		if (!Tag.StartsWith(TEXT("GameplayCue.Hero.")) && !Tag.StartsWith(TEXT("GameplayCue.Boss.")) &&
			!Tag.StartsWith(TEXT("GameplayCue.Combat.")) && !Tag.StartsWith(TEXT("GameplayCue.Board.")) &&
			!Tag.StartsWith(TEXT("GameplayCue.Monster."))) continue;
		const auto* Class = Cast<UClass>(Entry.GameplayCueNotifyObj.TryLoad());
		if (!Test.TestNotNull(*Tag, Class)) continue;
		const auto* Burst = Cast<UEGCombatBurst>(Class->GetDefaultObject());
		const auto* Zone = Cast<AEGCombatZone>(Class->GetDefaultObject());
		if (!Test.TestTrue(*Tag, Burst || Zone)) continue;
		const auto& Look = Burst ? Burst->Appearance : Zone->Appearance;
		auto* System = Tag == TEXT("GameplayCue.Combat.Death") ? Look.AlliedSystem.Get() : Look.System.Get();
		if (!Test.TestNotNull(*Tag, System) || ProbedSystems.Contains(System)) continue;
		ProbedSystems.Add(System);
		ReadEmitterLayers(World, Test, *System, Look.Origin);
		if (auto* Mark = Look.ContactSystem.Get())
		{
			Test.TestFalse(*(Tag + TEXT(" unique surface response")), ProbedSystems.Contains(Mark));
			ProbedSystems.Add(Mark);
			ReadEmitterLayers(World, Test, *Mark, EEGEffectOrigin::Floor);
		}
	}
	Test.AddInfo(FString::Printf(TEXT("FX probe systems=%d"), ProbedSystems.Num()));
}

#endif

