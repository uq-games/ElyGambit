#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystemGlobals.h"
#include "GameplayCueManager.h"
#include "GameplayCueSet.h"
#include "Misc/AutomationTest.h"
#include "NiagaraEmitter.h"
#include "NiagaraEmitterHandle.h"
#include "NiagaraSpriteRendererProperties.h"
#include "NiagaraSystem.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Presentation/EGCombatCue.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGRenderedAxes, "ElyGambit.Contract.Presentation.NiagaraSpriteAxes",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// The authored graph and the renderer enum can both look valid while the compiled
// particle data set is missing a binding. The renderer silently falls back to
// camera-up in this case. Verify the loaded assets, including both loop and burst CDOs.
bool FEGRenderedAxes::RunTest(const FString&)
{
	auto* Manager = UAbilitySystemGlobals::Get().GetGameplayCueManager();
	auto* Set = Manager ? Manager->GetRuntimeCueSet() : nullptr;
	if (!TestNotNull(TEXT("Registered gameplay cues"), Set)) return false;
	TSet<const UNiagaraSystem*> Checked;
	int32 Flights = 0, Ground = 0, Oriented = 0;
	TSet<EEGShotPath> Paths;
	auto Inspect = [&](UNiagaraSystem* System, bool bFlight)
	{
		if (!System || Checked.Contains(System)) return;
		Checked.Add(System);
		const FString Label = System->GetName();
		System->WaitForCompilationComplete(false, false);
		const auto& Handles = System->GetEmitterHandles();
		const auto& Compiled = System->GetEmitterCompiledData();
		if (!TestEqual(*Label, Compiled.Num(), Handles.Num())) return;
		int32 Shafts = 0;
		for (int32 Index = 0; Index < Handles.Num(); ++Index)
		{
			const auto* Emitter = Handles[Index].GetEmitterData();
			if (!Emitter) continue;
			const auto& Data = Compiled[Index]->DataSetCompiledData;
			for (const auto* Renderer : Emitter->GetRenderers())
			{
				const auto* Sprite = Cast<UNiagaraSpriteRendererProperties>(Renderer);
				if (!Sprite) continue;
				const FString Layer = Label + TEXT(".") + Handles[Index].GetName().ToString();
				auto RequireVec = [&](const FNiagaraVariableAttributeBinding& Binding, const TCHAR* Key)
				{
					const auto Var = Binding.GetDataSetBindableVariable();
					const FString What = FString::Printf(TEXT("%s requires %s bound as %s"), *Layer, Key, *Var.GetName().ToString());
					TestTrue(*What, Var.GetName() == FName(Key) && Var.GetType() == FNiagaraTypeDefinition::GetVec3Def() &&
										Data.FindVariableLayoutInfo(Var) != nullptr);
				};
				if (Sprite->Alignment == ENiagaraSpriteAlignment::CustomAlignment)
				{
					RequireVec(Sprite->SpriteAlignmentBinding, TEXT("SpriteAlignment"));
					++Oriented;
					if (bFlight) ++Shafts;
				}
				if (Sprite->FacingMode == ENiagaraSpriteFacingMode::CustomFacingVector)
				{
					RequireVec(Sprite->SpriteFacingBinding, TEXT("SpriteFacing"));
					++Ground;
				}
			}
		}
		if (bFlight)
		{
			++Flights;
			TestTrue(*(Label + TEXT(" has a flight-aligned layer")), Shafts > 0);
		}
	};
	TSet<const UStaticMesh*> Bodies;
	for (const auto& Entry : Set->GameplayCueData)
	{
		if (!Entry.GameplayCueNotifyObj.GetAssetFName().ToString().StartsWith(TEXT("GCN_"))) continue;
		auto* Class = Cast<UClass>(Entry.GameplayCueNotifyObj.TryLoad());
		if (!TestNotNull(*Entry.GameplayCueTag.ToString(), Class)) continue;
		const auto* Burst = Cast<UEGCombatBurst>(Class->GetDefaultObject());
		const auto* Zone = Cast<AEGCombatZone>(Class->GetDefaultObject());
		if (!TestTrue(*Entry.GameplayCueTag.ToString(), Burst || Zone)) continue;
		const auto& Look = Burst ? Burst->Appearance : Zone->Appearance;
		const bool bInFlight = Look.Origin == EEGEffectOrigin::Flight;
		Paths.Add(Look.ShotPath);
		const bool bStroke = Look.ShotPath != EEGShotPath::Ballistic;
		TestTrue(*(Entry.GameplayCueTag.ToString() + TEXT(" stroke geometry")),
				 bStroke ? (bInFlight && Look.SpanLimit > 0.f && Look.SpanLimit <= 1250.f &&
							Look.ContactHold > 0.f && Look.ContactHold <= .25f && !Look.bSpinInPlane &&
							Look.ArcLift == 0.f && !Look.WhileActive.IsValid() &&
							(Look.ShotPath == EEGShotPath::Chord) == !Look.Sockets.IsEmpty() &&
							(Look.ShotPath != EEGShotPath::Paint || Look.BankLimitDegrees == 0.f))
						 : (Look.SpanLimit == 0.f && Look.ContactHold == 0.f));
		TestTrue(*(Entry.GameplayCueTag.ToString() + TEXT(" valid wing bank")),
				 Look.BankLimitDegrees == 0.f ||
				 (bInFlight && !Look.bSpinInPlane && Look.BankLimitDegrees > 0.f && Look.BankLimitDegrees <= 45.f));
		TestTrue(*Entry.GameplayCueTag.ToString(), bInFlight == (Look.FlightMesh != nullptr));
		if (bInFlight && Look.FlightMesh)
		{
			const auto* Body = Look.FlightMesh.Get();
			const auto Size = Body->GetBounds().BoxExtent;
			TestTrue(*(Body->GetName() + TEXT(" separate volumetric axial mesh")),
					 !Bodies.Contains(Body) && Size.X > 80. && Size.GetMin() > 5. && Size.GetMax() < 300. &&
					 (Look.bSpinInPlane || Size.X > Size.Y * 1.55));
			Bodies.Add(Body);
			TestTrue(*(Body->GetName() + TEXT(" valid inlay and longitudinal accent")),
					 FMath::IsFinite(Look.Inlay.R) && FMath::IsFinite(Look.Inlay.G) && FMath::IsFinite(Look.Inlay.B) &&
					 FMath::IsFinite(Look.Inlay.A) && Look.Inlay.GetLuminance() > 0.f &&
					 (Look.bSpinInPlane ? Look.Inlay.A == 0.f : Look.Inlay.A >= 2.f && Look.Inlay.A < Size.Y));
			TestTrue(*(Body->GetName() + TEXT(" single untextured finish")),
					  Body->GetStaticMaterials().Num() == 1 && Body->GetMaterial(0) &&
					  Body->GetMaterial(0)->GetFName() == FName(TEXT("M_EG_FlightInlay")));
			TestTrue(*(Body->GetName() + TEXT(" burst flight uses the authoritative anchor")),
					  Burst && Look.bFollow && Look.Height == 0.f && FMath::Abs(Look.SpinDegreesPerSecond) > 0.f);
		}
		Inspect(Look.System, Look.Origin == EEGEffectOrigin::Flight);
		Inspect(Look.AlliedSystem, Look.Origin == EEGEffectOrigin::Flight);
		TestTrue(*(Entry.GameplayCueTag.ToString() + TEXT(" dedicated stroke response")),
				 bStroke == (Look.ContactSystem != nullptr));
		Inspect(Look.ContactSystem, false);
	}
	TestTrue(TEXT("All four shot paths are represented"), Paths.Contains(EEGShotPath::Ballistic) &&
			 Paths.Contains(EEGShotPath::Paint) && Paths.Contains(EEGShotPath::Skyfall) && Paths.Contains(EEGShotPath::Chord));
	TestEqual(TEXT("One unique solid per directional shot"), Bodies.Num(), Flights);
	AddInfo(FString::Printf(TEXT("FX compiled systems=%d flight=%d aligned=%d floor=%d"),
							Checked.Num(), Flights, Oriented, Ground));
	TestTrue(TEXT("All directional and floor systems are being checked"), Flights >= 16 && Ground > 0 && Oriented >= Flights + Ground);
	return true;
}

#endif

