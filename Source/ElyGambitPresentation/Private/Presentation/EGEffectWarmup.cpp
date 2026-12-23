#include "Presentation/EGScenePreload.h"

#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "MaterialShared.h"
#include "NiagaraEmitter.h"
#include "NiagaraEmitterHandle.h"
#include "NiagaraMeshRendererProperties.h"
#include "NiagaraRibbonRendererProperties.h"
#include "NiagaraSpriteRendererProperties.h"
#include "NiagaraSystem.h"
#include "Presentation/EGCombatCue.h"
#include "Run/EGRunDirectorSubsystem.h"
#include "Run/EGEconomySubsystem.h"
#include "Engine/World.h"
#include "Run/EGRunResourceSubsystem.h"

void UEGScenePreload::Loaded(TArray<FSoftObjectPath> Paths)
{
	if (!Director || Director->RunId() != Run)
	{
		return;
	}
	if (--InFlight == 0)
	{
		SetLoadingScreen(false);
	}
	// Async handles own the objects. Do not resolve classes or touch shader state from a callback
	// that could arrive while a drag is in progress; the budgeted tick consumes this list.
	Resident.Append(MoveTemp(Paths));
	UE_LOG(LogTemp, Display, TEXT("EG load resident stage=%d seconds=%.3f systems=%d"),
		Stage, FPlatformTime::Seconds() - Started, Systems.Num());
}

void UEGScenePreload::ResolveBatch(double Deadline)
{
	while (!Resident.IsEmpty() && FPlatformTime::Seconds() < Deadline)
	{
		const auto Path = Resident.Pop(EAllowShrinking::No);
		UObject* Object = Path.ResolveObject();
		if (!Object)
		{
			UE_LOG(LogTemp, Error, TEXT("EG load unresolved %s"), *Path.ToString());
			bFailed = true;
			continue;
		}
		if (auto* System = Cast<UNiagaraSystem>(Object))
		{
			AddSystem(System);
		}
#if WITH_EDITOR
		// Summons can first become visible in the middle of an ability. Bring their mesh
		// sections and the clip-specific material overrides through the same budgeted path.
		else if (auto* Mesh = Cast<USkeletalMesh>(Object))
		{
			for (const FSkeletalMaterial& Slot : Mesh->GetMaterials())
			{
				if (Slot.MaterialInterface)
				{
					Materials.AddUnique(Slot.MaterialInterface.Get());
				}
			}
		}
		else if (auto* Surface = Cast<UMaterialInterface>(Object))
		{
			Materials.AddUnique(Surface);
		}
#endif
		else if (auto* Class = Cast<UClass>(Object))
		{
			const FEGCueAppearance* Cue = nullptr;
			if (Class->IsChildOf(UEGCombatBurst::StaticClass()))
			{
				Cue = &Class->GetDefaultObject<UEGCombatBurst>()->Appearance;
			}
			else if (Class->IsChildOf(AEGCombatZone::StaticClass()))
			{
				Cue = &Class->GetDefaultObject<AEGCombatZone>()->Appearance;
			}
			if (Cue && Cue->System)
			{
				AddSystem(Cue->System);
				if (Cue->Discharge) AddSystem(Cue->Discharge);
				if (Cue->Impression) AddSystem(Cue->Impression);
#if WITH_EDITOR
				if (const auto* Flight = Cue->FlightMesh.Get())
				{
					for (const FStaticMaterial& Slot : Flight->GetStaticMaterials())
					{
						if (Slot.MaterialInterface) Materials.AddUnique(Slot.MaterialInterface.Get());
					}
				}
#endif
				if (Cue->ContactSystem)
				{
					AddSystem(Cue->ContactSystem);
				}
				if (Cue->AlliedSystem)
				{
					AddSystem(Cue->AlliedSystem);
				}
				Signets += Class->GetName().StartsWith(TEXT("GCN_Reward_Signet_"));
			}
		}
	}
}

void UEGScenePreload::AddSystem(UNiagaraSystem* System)
{
	Systems.AddUnique(System);
}

bool UEGScenePreload::Pending() const
{
	if (bFailed || bPreparing)
	{
		return true;
	}
	if (Director && Director->Phase() == EEGRunPhase::Preparation)
	{
		const auto* Economy = Director->GetWorld()->GetSubsystem<UEGEconomySubsystem>();
		if (!Economy || Stage != Director->Stage() || Revision != Economy->Revision()) return true;
	}
#if WITH_EDITOR
	for (const auto& System : Systems)
	{
		if (System->HasOutstandingCompilationRequests(true))
		{
			return true;
		}
	}
	for (const auto& Material : Materials)
	{
		if (Material->IsCompiling())
		{
			return true;
		}
	}
#endif
	return false;
}

void UEGScenePreload::Prepare(double Deadline)
{
	// Reuse valid compiled data. Never synchronously wait for a compiler or drain unrelated world jobs.
#if WITH_EDITOR
	// Submit outstanding scripts before checking the first result. Serial polling otherwise
	// forces every emitter to pay a separate round trip to the compiler.
	while (Submitted < Systems.Num())
	{
		auto* System = Systems[Submitted++].Get();
		if (System->HasOutstandingCompilationRequests())
		{
			System->PollForCompilationComplete();
		}
		if (FPlatformTime::Seconds() >= Deadline)
		{
			return;
		}
	}
#endif
	while (SystemIndex < Systems.Num())
	{
		auto* System = Systems[SystemIndex].Get();
#if WITH_EDITOR
		if (System->HasOutstandingCompilationRequests(true))
		{
			System->PollForCompilationComplete();
			if (System->HasOutstandingCompilationRequests(true))
			{
				return;
			}
		}
		for (const auto& Handle : System->GetEmitterHandles())
		{
			if (!Handle.GetIsEnabled() || !Handle.GetEmitterData())
			{
				continue;
			}
			Handle.GetEmitterData()->ForEachEnabledRenderer([this](UNiagaraRendererProperties* Renderer)
			{
				TArray<UMaterialInterface*> Used;
				Renderer->GetUsedMaterials(nullptr, Used);
				for (auto* Material : Used)
				{
					if (!Material)
					{
						continue;
					}
					if (Renderer->IsA<UNiagaraMeshRendererProperties>())
					{
						Material->CheckMaterialUsage(MATUSAGE_NiagaraMeshParticles);
					}
					else if (Renderer->IsA<UNiagaraRibbonRendererProperties>())
					{
						Material->CheckMaterialUsage(MATUSAGE_NiagaraRibbons);
					}
					else if (Renderer->IsA<UNiagaraSpriteRendererProperties>())
					{
						Material->CheckMaterialUsage(MATUSAGE_NiagaraSprites);
					}
					Materials.AddUnique(Material);
				}
			});
		}
#endif
		System->PrecacheAssetPSOs();
		++Stats.Prepared;
		++SystemIndex;
		if (FPlatformTime::Seconds() >= Deadline)
		{
			return;
		}
	}
#if WITH_EDITOR
	TOptional<FMaterialUpdateContext> Update;
	while (MaterialIndex < Materials.Num())
	{
		auto* Material = Materials[MaterialIndex++].Get();
		Material->GetRenderProxy();
		if (!Material->IsComplete() && !Material->IsCompiling())
		{
			if (bBoardReady)
			{
				UE_LOG(LogTemp, Display, TEXT("EG late material request stage=%d asset=%s"), Stage, *Material->GetName());
			}
			if (!Update.IsSet())
			{
				Update.Emplace(FMaterialUpdateContext::EOptions::SyncWithRenderingThread);
			}
			Update->AddMaterialInterface(Material);
			Material->CacheShaders();
		}
		if (FPlatformTime::Seconds() >= Deadline)
		{
			return;
		}
	}
	Update.Reset();
#endif
	if (InFlight == 0 && Queued.IsEmpty() && Resident.IsEmpty())
	{
		CompleteBatch();
	}
}

void UEGScenePreload::CompleteBatch()
{
	bPreparing = false;
	UE_LOG(LogTemp, Display, TEXT("EG load submitted stage=%d seconds=%.3f systems=%d materials=%d signets=%d"),
		Stage, FPlatformTime::Seconds() - Started, Systems.Num(), Materials.Num(), Signets);
	bBoardReady = true;
}
