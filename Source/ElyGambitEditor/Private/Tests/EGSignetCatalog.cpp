#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystemGlobals.h"
#include "EGGameplayTags.h"
#include "GameplayCueManager.h"
#include "GameplayCueSet.h"
#include "Materials/Material.h"
#include "Misc/AutomationTest.h"
#include "NiagaraEmitter.h"
#include "NiagaraEmitterHandle.h"
#include "NiagaraMeshRendererProperties.h"
#include "NiagaraSpriteRendererProperties.h"
#include "NiagaraSystem.h"
#include "Presentation/EGCombatCue.h"
#include "Presentation/EGBoardFraming.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGSignetCatalog, "ElyGambit.Contract.Presentation.SignetImpressions",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// Inspect the saved CDO and the compiled data set. A graph can compile and still
// silently pass white to its material when Particles.Color did not get written.
bool FEGSignetCatalog::RunTest(const FString&)
{
	TSet<FIntPoint> Taken;
	auto Place = [&]() { return FEGBoardFraming::ImprintCell(7,7,3,[&](FIntPoint C){ return Taken.Contains(C); }); };
	TestEqual(TEXT("Open front"), Place(), FIntPoint(3,3));
	Taken.Add(FIntPoint(3,4));
	TestEqual(TEXT("Avoid the next enemy row"), Place(), FIntPoint(2,3));
	Taken.Reset();
	Taken.Add(FIntPoint(3,2));
	TestEqual(TEXT("Avoid projected health bar"), Place(), FIntPoint(2,3));
	Taken.Add(FIntPoint(2,2));
	Taken.Add(FIntPoint(4,2));
	TestEqual(TEXT("Avoid a whole turret formation"), Place(), FIntPoint(1,3));
	Taken.Add(FIntPoint(1,2));
	Taken.Add(FIntPoint(5,2));
	TestEqual(TEXT("Full frontage remains centred"), Place(), FIntPoint(3,3));
	using EMotion = EEGSignetMotion;
	auto* Manager = UAbilitySystemGlobals::Get().GetGameplayCueManager();
	auto* Set = Manager ? Manager->GetRuntimeCueSet() : nullptr;
	if (!TestNotNull(TEXT("Registered gameplay cues"), Set)) return false;
	const TMap<FString, EMotion> Held = {
		{TEXT("DuskStreet"),EMotion::Shield}, {TEXT("Infinity"),EMotion::Growth},
		{TEXT("Setsuna"),EMotion::Haste}, {TEXT("Helix"),EMotion::Cartridge},
		{TEXT("Discipline"),EMotion::Brand}, {TEXT("Decimation"),EMotion::Frenzy}
	};
	const TMap<EMotion,FGameplayTag> States = {
		{EMotion::Shield,EGTags::StateRewardShield}, {EMotion::Haste,EGTags::StateRewardEvasion},
		{EMotion::Growth,EGTags::StateRewardInfinityStack}, {EMotion::Cartridge,EGTags::StateRewardCharge}
	};
	const TMap<EMotion,FString> Responses = {
		{EMotion::Shield,TEXT("NS_Engraving_Shell")}, {EMotion::Cartridge,TEXT("NS_Engraving_Salvo")},
		{EMotion::Frenzy,TEXT("NS_Engraving_Siphon")}
	};
	const TSet<FName> Palette = {TEXT("M_EG_Engrave"), TEXT("M_EG_Inclusion"), TEXT("M_EG_Silk"), TEXT("M_EG_Jewel")};
	TSet<const UNiagaraSystem*> Systems;
	TSet<const UMaterialInterface*> Finishes;
	TSet<FName> Parents;
	TSet<int32> Stamps;
	int32 Layers = 0, Signets = 0;
	const FNiagaraVariable Input(FNiagaraTypeDefinition::GetColorDef(), TEXT("User.Signet"));
	auto Inspect = [&](UNiagaraSystem* System, const FString& Name)
	{
		if (!TestNotNull(*Name,System)) return;
		TestEqual(*Name, System->GetName(), Name);
		if (Systems.Contains(System)) return;
		Systems.Add(System);
		System->WaitForCompilationComplete(false,false);
		TestTrue(*(Name + TEXT(" exposes User.Signet as a color")), System->GetExposedParameters().IndexOf(Input) != INDEX_NONE);
		const auto& Handles = System->GetEmitterHandles();
		const auto& Compiled = System->GetEmitterCompiledData();
		if (!TestEqual(*Name, Compiled.Num(), Handles.Num())) return;
		TestTrue(*(Name + TEXT(" includes the ground or impact and its accent")), Handles.Num() >= 2);
		for (int32 I = 0; I < Handles.Num(); ++I)
		{
			const FString Layer = Name + TEXT(".") + Handles[I].GetName().ToString();
			const auto* Data = Handles[I].GetEmitterData();
			if (!TestTrue(*Layer, Handles[I].GetIsEnabled() && Data)) continue;
			const auto& Renderers = Data->GetRenderers();
			if (!TestEqual(*Layer,Renderers.Num(),1)) continue;
			const auto* Sprite = Cast<UNiagaraSpriteRendererProperties>(Renderers[0]);
			const auto* Mesh = Cast<UNiagaraMeshRendererProperties>(Renderers[0]);
			const bool bFilm = Layer == TEXT("NS_Signet_DuskStreet.Amethyst");
			if (!TestTrue(*Layer,bFilm ? Mesh && Mesh->Meshes.Num()==1 && Mesh->Meshes[0].Mesh &&
					Mesh->bOverrideMaterials && Mesh->OverrideMaterials.Num()==1 : Sprite!=nullptr)) continue;
			const auto* Material = bFilm ? Mesh->OverrideMaterials[0].ExplicitMat.Get() : Sprite->Material.Get();
			if (!TestTrue(*Layer,Material && Material->GetMaterial())) continue;
			const FName Mother = Material->GetMaterial()->GetFName();
			TestTrue(*(Layer + TEXT(" uses mesh for crystal film only")), bFilm == (Mother==TEXT("M_EG_Jewel")));
			TestTrue(*(Layer + TEXT(" shared signet family")),Palette.Contains(Mother));
			Parents.Add(Mother);
			const auto Var = (bFilm ? Mesh->ColorBinding : Sprite->ColorBinding).GetDataSetBindableVariable();
			TestTrue(*(Layer + TEXT(" compiled Color binding")), Var.GetName()==TEXT("Color") &&
					Var.GetType()==FNiagaraTypeDefinition::GetColorDef() &&
					Compiled[I]->DataSetCompiledData.FindVariableLayoutInfo(Var)!=nullptr);
			Finishes.Add(Material);
			++Layers;
		}
	};
	for (const auto& Entry : Set->GameplayCueData)
	{
		FString Id = Entry.GameplayCueTag.ToString();
		if (!Id.RemoveFromStart(TEXT("GameplayCue.Reward.Signet."))) continue;
		auto* Class = Cast<UClass>(Entry.GameplayCueNotifyObj.TryLoad());
		const auto* Burst = Class ? Cast<UEGCombatBurst>(Class->GetDefaultObject()) : nullptr;
		if (!TestNotNull(*Id, Burst)) continue;
		++Signets;
		const auto& Look = Burst->Appearance;
		const EMotion Mode = Held.Contains(Id) ? Held.FindRef(Id) : EMotion::Spark;
		TestTrue(*(Id + TEXT(" typed response")), Look.SignetMotion == Mode && Look.WhileActive == States.FindRef(Mode) &&
				 (Mode == EMotion::Spark || Look.bFollow) && Look.Lifetime > .25f && Look.Lifetime < 1.20f &&
				 !Look.FlightMesh && !Look.ContactSystem && !Look.AlliedSystem && Look.ReferenceRadius == 0.f);
		const int32 Cut = FMath::RoundToInt(Look.Enamel.A * 20);
		TestTrue(*(Id + TEXT(" unique engraved seal")), Cut >= 1 && Cut <= 20 && !Stamps.Contains(Cut) &&
				 Look.Enamel.A == float(Cut) / 20.f && Look.Enamel.GetLuminance() > .01f);
		Stamps.Add(Cut);
		Inspect(Look.System, TEXT("NS_Signet_") + Id);
		Inspect(Look.Impression, TEXT("NS_Engraving_Gild"));
		if (const auto* Other = Responses.Find(Mode)) Inspect(Look.Discharge,*Other);
		else TestTrue(*(Id + TEXT(" no extra discharge")),!Look.Discharge);
	}
	TestEqual(TEXT("One gameplay cue per reward"),Signets,20);
	TestEqual(TEXT("One cut per reward"),Stamps.Num(),20);
	TestEqual(TEXT("All effects, including non-default paths"),Systems.Num(),24);
	TestEqual(TEXT("All four shared materials"),Parents.Num(),Palette.Num());
	TestTrue(TEXT("One individual material instance per authored layer"), Finishes.Num()==Layers && Layers >= 68);
	AddInfo(FString::Printf(TEXT("Engraving rewards=%d systems=%d layers=%d materials=%d stamps=%d"),
							Signets,Systems.Num(),Layers,Parents.Num(),Stamps.Num()));
	return true;
}

#endif
