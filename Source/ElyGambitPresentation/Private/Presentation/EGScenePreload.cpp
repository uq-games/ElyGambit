#include "Presentation/EGScenePreload.h"

#include "AbilitySystemGlobals.h"
#include "EGAssetReferences.h"
#include "EGGameConfigDataAsset.h"
#include "EGHeroDataAsset.h"
#include "EGCardDataAsset.h"
#include "EGStigmataDataAsset.h"
#include "Engine/AssetManager.h"
#include "Engine/World.h"
#include "GameplayCueSet.h"
#include "GameFramework/WorldSettings.h"
#include "Game/EGChessPlayerController.h"
#include "Misc/ScopeExit.h"
#include "Run/EGEconomySubsystem.h"
#include "Run/EGRunDirectorSubsystem.h"
#include "Run/EGRunResourceSubsystem.h"

namespace
{
	using FPathsSet = TSet<FSoftObjectPath>;

	// An immediate buy, shop refresh or drag can expose any base form. Only the visible
	// layers are needed here. Attacks, walk cycles, combat audio and FX belong to a round.
	void AddPreview(const UEGHeroDataAsset& Hero, FPathsSet& Paths)
	{
		const auto& P = Hero.PresentationProfile;
		EGAssetReferences::CollectStruct(Hero.Info, Paths);
		Paths.Add(P.Mesh.ToSoftObjectPath());
		Paths.Add(P.AnimationClass.ToSoftObjectPath());
		Paths.Add(P.IdleAnimation.ToSoftObjectPath());
		Paths.Add(P.Entrance.ToSoftObjectPath());
		Paths.Add(P.PreparationEntranceVoice.ToSoftObjectPath());
		Paths.Add(P.Portrait.ToSoftObjectPath());
		for (const auto& Motion : P.Motions)
		{
			if (Motion.Pose == EEGAvatarPose::Idle || Motion.Pose == EEGAvatarPose::Planning ||
				Motion.Pose == EEGAvatarPose::Arrival)
			{
				EGAssetReferences::CollectStruct(Motion, Paths);
			}
		}
	}

	void AddShowdown(const UEGGameConfigDataAsset& Config, FPathsSet& Paths)
	{
		for (FName Key : {FName(TEXT("NS_KillSkywardV3")), FName(TEXT("NS_CrystalFlash_R2")), FName(TEXT("NS_CrystalProjectile_R2")),
						  FName(TEXT("NS_CrystalHit_R2")), FName(TEXT("NS_CorruptionFlash_R2")),
						  FName(TEXT("NS_CorruptionProjectile_R2")), FName(TEXT("NS_CorruptionHit_R2")),
						  FName(TEXT("SM_Flight_RoseLyre")), FName(TEXT("SM_Flight_VoidMandible")),
						  FName(TEXT("NS_Showdown_RoseDraw")), FName(TEXT("NS_Showdown_ThornDraw")),
						  FName(TEXT("NS_Showdown_RoseWake")), FName(TEXT("NS_Showdown_ThornWake")),
						  FName(TEXT("NS_Showdown_RoseHit")), FName(TEXT("NS_Showdown_ThornHit"))})
		{
			Paths.Add(Config.Resolve(Key));
		}
	}

	void AddBoard(const UEGGameConfigDataAsset& Config, FPathsSet& Paths)
	{
		for (const auto& Pair : Config.Audio)
		{
			if (Pair.Key != TEXT("Boss"))
			{
				EGAssetReferences::CollectStruct(Pair.Value, Paths);
			}
		}
		AddShowdown(Config, Paths);
		Paths.Add(Config.SettlementSequence.ToSoftObjectPath());
		for (FName Key : {FName(TEXT("SW_impact_star")), FName(TEXT("SW_Whoosh")), FName(TEXT("A_Corruption_Hit")),
						  FName(TEXT("A_Elysia_Hit")), FName(TEXT("T_Card_Corruption_Phase2")),
						  FName(TEXT("T_Card_Corruption_Chibi")), FName(TEXT("card_back_02")),
						  FName(TEXT("MI_ChessPlacementRing")), FName(TEXT("Plane"))})
		{
			Paths.Add(Config.Resolve(Key));
		}
		for (auto* Master : {Config.PlayerMaster.Get(), Config.EnemyMaster.Get()})
		{
			if (Master)
			{
				const auto& P = Master->PresentationProfile;
				Paths.Add(P.AttackAnimation.ToSoftObjectPath());
				Paths.Add(P.AttackMontage.ToSoftObjectPath());
				for (const auto& Motion : P.Motions)
				{
					if (Motion.Pose == EEGAvatarPose::Action && Motion.Action == P.AttackMontage)
					{
						EGAssetReferences::CollectStruct(Motion, Paths);
					}
				}
				for (const auto& Clip : P.SettlementVariations)
				{
					Paths.Add(Clip.ToSoftObjectPath());
				}
			}
		}
		auto& Assets = UAssetManager::Get();
		for (FName Type : {FName(TEXT("Hero")), FName(TEXT("Card")), FName(TEXT("Stigmata"))})
		{
			TArray<FPrimaryAssetId> Entries;
			Assets.GetPrimaryAssetIdList(Type, Entries);
			for (const auto& Id : Entries)
			{
				const auto* Item = Assets.GetPrimaryAssetPath(Id).ResolveObject();
				if (const auto* Form = Cast<UEGHeroDataAsset>(Item))
				{
					AddPreview(*Form, Paths);
				}
				else if (const auto* Card = Cast<UEGCardDataAsset>(Item))
				{
					Paths.Add(Card->CardArtwork.ToSoftObjectPath());
				}
				else if (const auto* Reward = Cast<UEGStigmataDataAsset>(Item))
				{
					Paths.Add(Reward->Icon.ToSoftObjectPath());
					Paths.Add(Reward->Artwork.ToSoftObjectPath());
				}
			}
		}
	}

	#if WITH_EDITOR
	// A new mesh section or material instance can force an uncooked material update
	// to flush the render thread. Resolve those render dependencies once behind the
	// transition. Do not preload unrelated skill clips, movie textures or audio.
	void AddEditorParts(FPathsSet& Paths)
	{
		auto& Assets = UAssetManager::Get();
		TArray<FPrimaryAssetId> Forms;
		Assets.GetPrimaryAssetIdList(FName(TEXT("Hero")), Forms);
		for (const auto& Id : Forms)
		{
			const auto* Form = Cast<UEGHeroDataAsset>(Assets.GetPrimaryAssetPath(Id).ResolveObject());
			if (!Form) continue;
			const auto& P = Form->PresentationProfile;
			// The motion trail is a direct Niagara reference, outside the notify library.
			// Compile it under the editor cover too. Other gallery entries are unused.
			if (const auto* Trail = P.Effects.Find(TEXT("Glide")))
			{
				Paths.Add(Trail->ToSoftObjectPath());
			}
			Paths.Add(P.HitVeil.ToSoftObjectPath());
			Paths.Add(P.AttackMaterial.ToSoftObjectPath());
			Paths.Add(P.SkillMaterial.ToSoftObjectPath());
			for (const auto& Motion : P.Motions)
			{
				for (const auto& Part : Motion.Tracks)
				{
					Paths.Add(Part.Mesh.ToSoftObjectPath());
					for (const auto& Slot : Part.Materials)
						Paths.Add(Slot.Material.ToSoftObjectPath());
				}
			}
		}
	}
#endif

	struct FEncounterAssets
	{
		FPathsSet Paths;
		FPathsSet Notifies;
		TSet<FGameplayTag> Cues;
		TSet<const UEGHeroDataAsset*> Forms;

		void Add(const UEGAbilitySet* Set)
		{
			if (Set)
			{
				for (const auto& Pair : Set->Cues)
				{
					Cues.Add(Pair.Value);
				}
			}
		}

		void Add(const UEGHeroDataAsset* Form, bool bOffer = false)
		{
			if (!Form || Forms.Contains(Form))
			{
				return;
			}
			Forms.Add(Form);
			// Cue notify CDOs own the actual Niagara systems. The profile also has a
			// reference gallery which includes unused alternatives, not runtime dispatch.
			auto P = Form->PresentationProfile;
			if (const auto* Trail = P.Effects.Find(TEXT("Glide")))
			{
				Paths.Add(Trail->ToSoftObjectPath());
			}
			P.Effects.Reset();
			P.FormArtwork.Reset(); // The HUD uses CardArtwork and Portrait.
			EGAssetReferences::CollectStruct(P, Paths);
			if (!bOffer)
			{
				Cues.Add(P.AccentCue);
				Cues.Add(P.ImpactCue);
				Add(Form->AbilitySet.Get());
			}
			for (const auto& Child : Form->SummonUnits)
			{
				Add(Child.Get(), bOffer);
			}
		}

		void IncludeNotifies(bool bRewards, bool bPrepareScripts = false)
		{
			auto* Manager = UAbilitySystemGlobals::Get().GetGameplayCueManager();
			const auto* Library = Manager ? Manager->GetRuntimeCueSet() : nullptr;
			if (!Library)
			{
				return;
			}
			for (const auto& Entry : Library->GameplayCueData)
			{
				const auto Tag = Entry.GameplayCueTag;
				const auto Name = Tag.ToString();
				if ((bPrepareScripts && (Name.StartsWith(TEXT("GameplayCue.Hero.")) ||
										 Name.StartsWith(TEXT("GameplayCue.Boss.")))) ||
					Name.StartsWith(TEXT("GameplayCue.Board.")) || Cues.Contains(Tag) ||
					Name.StartsWith(TEXT("GameplayCue.Combat.")) || Name.StartsWith(TEXT("GameplayCue.Monster.")) ||
					(bRewards && Name.StartsWith(TEXT("GameplayCue.Reward."))))
				{
					Notifies.Add(Entry.GameplayCueNotifyObj);
				}
			}
		}
	};
}

void UEGScenePreload::PrimeMenu(UEGRunDirectorSubsystem& InDirector, UEGRunResourceSubsystem& InStream)
{
	// The title only holds speculative pins. No opening roll, trade or other run side effects.
	Director = &InDirector;
	Stream = &InStream;
	bMenu = true;
}

void UEGScenePreload::AdvanceTitle()
{
	auto& Assets = UAssetManager::Get();
	if (!bTitleScheduled)
	{
		bTitleScheduled = true;
		MenuRun = Assets.GetPrimaryAssetPath(GetDefault<UEGCatalogSettings>()->MainCampaign);
		TArray<FSoftObjectPath> Catalog;
		if (MenuRun.IsValid()) Catalog.Add(MenuRun);
		for (FName Type : {FName(TEXT("Hero")), FName(TEXT("Card")), FName(TEXT("Stigmata"))})
		{
			TArray<FPrimaryAssetId> Ids;
			Assets.GetPrimaryAssetIdList(Type, Ids);
			for (const auto& Id : Ids) Catalog.Add(Assets.GetPrimaryAssetPath(Id));
		}
		++Stats.Requests;
		Stats.Paths += Catalog.Num();
		Stream->Pin(Catalog, FSimpleDelegate::CreateWeakLambda(this, [this]() { bCatalogLoaded = true; }), true);
		return;
	}
	const auto* Config = EGGameData::Config();
	if (!Config) return;
	if (TitleQueue.IsEmpty())
	{
		FEncounterAssets First;
		if (!TitleBatch)
		{
			AddShowdown(*Config, First.Paths);
			First.IncludeNotifies(false);
		}
		else if (!bCatalogLoaded || TitleBatch > 2)
		{
			return;
		}
		else if (TitleBatch == 1)
		{
			if (const auto* Campaign = Cast<UEGRunDataAsset>(MenuRun.ResolveObject()))
			{
				for (const auto& Card : Campaign->StartingCards)
					if (Card) First.Add(Card->HeroAsset.Get());
				if (const auto* Formation = Campaign->Formation(1))
				{
					for (const auto& Enemy : Formation->Enemies) First.Add(Campaign->Enemies.FindRef(Enemy.Pawn).Get());
					First.Add(Campaign->Enemies.FindRef(Formation->Extra.Pawn).Get());
				}
				First.IncludeNotifies(false);
			}
		}
		else
		{
			AddBoard(*Config, First.Paths);
		}
		++TitleBatch;
		First.Paths.Append(First.Notifies);
		First.Paths.Remove(FSoftObjectPath());
		First.Paths = First.Paths.Difference(Requested);
		Requested.Append(First.Paths);
		TitleQueue = First.Paths.Array();
		UE_LOG(LogTemp, Display, TEXT("EG title prefetch batch=%d paths=%d"), TitleBatch, TitleQueue.Num());
		return;
	}
	TArray<FSoftObjectPath> Part;
	while (!TitleQueue.IsEmpty() && Part.Num() < 8) Part.Add(TitleQueue.Pop(EAllowShrinking::No));
	++Stats.Requests;
	Stats.Paths += Part.Num();
	Stream->Pin(Part, FSimpleDelegate(), true);
}

void UEGScenePreload::Start(UEGRunDirectorSubsystem& InDirector, UEGRunResourceSubsystem& InStream)
{
	Director = &InDirector;
	Stream = &InStream;
	Run = Director->RunId();
}

void UEGScenePreload::Refresh(bool bAllowOffers)
{
	const auto Phase = Director->Phase();
	const bool bLookAhead = Phase == EEGRunPhase::Reward;
	if (!bLookAhead && Phase != EEGRunPhase::Opening && Phase != EEGRunPhase::Preparation)
	{
		return;
	}
	const auto* Campaign = Director->Run();
	const int32 Number = Director->Stage() + int32(bLookAhead);
	const auto* Trade = Director->GetWorld()->GetSubsystem<UEGEconomySubsystem>();
	const bool bOffers = bAllowOffers && Phase == EEGRunPhase::Preparation && !Director->IsCombatQueued();
	if (Number > UEGRunDataAsset::StageCount ||
		(Stage == Number && Revision == Trade->Revision() && (!bOffers || bCheckedOffers)))
	{
		return;
	}
	Stage = Number;
	Revision = Trade->Revision();
	bCheckedOffers = bOffers;
	const auto& Rules = *Campaign->Stage(Stage);
	const auto& Config = *EGGameData::Config();
	FEncounterAssets Next;
	if (!bBoardReady)
	{
		// Start the first encounter with the camera, so immediate start is not a second loading screen.
		AddBoard(Config, Next.Paths);
	}
	for (const auto& Record : Trade->Party().Records)
	{
		Next.Add(Record.Hero());
	}
	// Include possible reinforcement cells. Mirrored units reuse the party's profiles.
	const auto& Formation = *Campaign->Formation(Stage);
	for (const auto& Point : Formation.Enemies)
	{
		Next.Add(Campaign->Enemies.FindRef(Point.Pawn).Get());
	}
	Next.Add(Campaign->Enemies.FindRef(Formation.Extra.Pawn).Get());
	Next.Add(Campaign->CopyAbilitySet.Get());
	for (const auto& Trap : Rules.Traps)
	{
		Next.Add(Trap.AbilitySet.Get());
	}
	// Prefetch clips and audio for visible offers during planning. Do not compile
	// unbought skills, speculate on a future roll or extend an already queued start.
	if (bOffers)
	{
		for (int32 Slot = 0; Slot < Trade->Wallet().Shop.Num(); ++Slot)
		{
			if (const auto* Card = Trade->ShopCard(Slot))
			{
				Next.Add(Card->HeroAsset.Get(), true);
			}
		}
	}
	const auto* Rewards = Director->GetWorld()->GetSubsystem<UEGStigmataSubsystem>();
	const auto& Owned = Rewards->Read();
	if (bLookAhead)
	{
		// These are the displayed choices. A grant can replace a deployed form
		// or fill the hand before the preparation screen gets its first tick.
		// Inspect only soft references. No plan, RNG advance or claim here.
		for (const FName Id : Rewards->Offer().Ids)
		{
			const auto* Choice = Campaign->Reward(Id);
			if (!Choice) continue;
			const auto* Card = Choice->GrantCard.Get();
			if (Choice->Grant == EEGRunGrant::Promote && Card)
			{
				const auto* Upgrade = Card->UpgradedCardAsset.Get();
				if (Upgrade) Next.Add(Upgrade->HeroAsset.Get());
			}
			else if (Choice->Grant == EEGRunGrant::FuseDeployed && Card)
			{
				Next.Add(Card->HeroAsset.Get());
			}
			else if (Choice->Grant == EEGRunGrant::AllCards)
			{
				for (const auto& Base : Campaign->CardPool)
				{
					const auto* Gift = Base ? Trade->Party().Resolve(Base.Get()) : nullptr;
					if (Gift) Next.Add(Gift->HeroAsset.Get());
				}
			}
		}
	}
	// Claim effects can fire immediately when an offer is accepted.
	// Editor scripts can still need an indivisible recompilation after a version change.
	// Compile the production notify classes behind the first loading cover. Cooked builds
	// use precompiled scripts and keep the smaller per-encounter set.
	const bool bRewards = !bBoardReady || Rules.bOfferSignet || Rules.bOfferRoute ||
						  !Owned.Acquired.IsEmpty() || !Owned.Route.IsNone();
	Next.IncludeNotifies(bRewards, WITH_EDITOR && !bBoardReady);
	Next.Paths.Add(Config.TransformationMovie.ToSoftObjectPath());
	if (Stage == UEGRunDataAsset::StageCount)
	{
		if (const auto* Music = Config.Audio.Find(TEXT("Boss")))
		{
			EGAssetReferences::CollectStruct(*Music, Next.Paths);
		}
	}
	// Independent handles let effect preparation overlap the larger rig and audio request.
	// Both must finish before the board becomes interactive. Later small batches share a handle.
	if (!bBoardReady)
	{
#if WITH_EDITOR
		// Loading an uncooked notify can start a non-preemptible Niagara PostLoad.
		// The title already requested encounter one. Let the moving camera share IO
		// with the board itself and submit the editor's full script set under cover.
		EditorNotifies = MoveTemp(Next.Notifies);
		AddEditorParts(EditorNotifies);
#else
		Request(MoveTemp(Next.Notifies));
#endif
	}
	else
	{
		Next.Paths.Append(Next.Notifies);
	}
	Request(MoveTemp(Next.Paths));
}

void UEGScenePreload::Request(TSet<FSoftObjectPath> Paths)
{
	Paths.Remove(FSoftObjectPath());
	Paths = Paths.Difference(Requested);
	if (Paths.IsEmpty())
	{
		return;
	}
	Requested.Append(Paths);
	if (!bPreparing)
	{
		Started = FPlatformTime::Seconds();
		bPreparing = true;
	}
	if (bBoardReady)
	{
		Queued.Append(Paths.Array());
	}
	else
	{
		Issue(Paths.Array());
	}
}

void UEGScenePreload::Issue(TArray<FSoftObjectPath> Batch)
{
	++Stats.Requests;
	Stats.Paths += Batch.Num();
	++InFlight;
	UE_LOG(LogTemp, Display, TEXT("EG load request stage=%d paths=%d phase=%s"),
		Stage, Batch.Num(), *UEnum::GetValueAsString(Director->Phase()));
	if (!Stream->Pin(Batch, FSimpleDelegate::CreateUObject(this, &ThisClass::Loaded, Batch)))
	{
		bFailed = true;
	}
}

void UEGScenePreload::SetLoadingScreen(bool bVisible)
{
	// Use UE's extra streaming budget solely behind the post-orbit cover. Never change
	// global CVars or clear a priority flag already set by travel or another owner.
	if (bVisible && InFlight > 0 && !bFailed && !bBoardReady && !BoostedWorld.IsValid())
	{
		auto* World = Director ? Director->GetWorld() : nullptr;
		auto* Settings = World ? World->GetWorldSettings() : nullptr;
		if (Settings && !Settings->bHighPriorityLoadingLocal)
		{
			Settings->bHighPriorityLoadingLocal = true;
			BoostedWorld = Settings;
		}
	}
	else if (!bVisible && BoostedWorld.IsValid())
	{
		BoostedWorld->bHighPriorityLoadingLocal = false;
		BoostedWorld.Reset();
	}
}

double UEGScenePreload::BudgetMs(EEGRunPhase Phase, bool bDragging)
{
	if (bDragging) return 0.;
	switch (Phase)
	{
	case EEGRunPhase::Inactive: return 4.;
	case EEGRunPhase::Opening: return 5.;
	case EEGRunPhase::Reward:
	case EEGRunPhase::Preparation: return 2.5;
	default: return 0.;
	}
}

bool UEGScenePreload::IsDragging() const
{
	const auto* PC = Cast<AEGChessPlayerController>(Director->GetWorld()->GetFirstPlayerController());
	return PC && PC->IsDragging();
}

void UEGScenePreload::Tick(bool bLoadingCover)
{
	if (bFailed || !Director || (!bMenu && Director->RunId() != Run))
	{
		SetLoadingScreen(false);
		return;
	}
	const auto Phase = Director->Phase();
	if (bMenu != (Phase == EEGRunPhase::Inactive)) return;
	const double Budget = BudgetMs(Phase, IsDragging());
	if (Budget <= 0.) return;
	if (Stats.Frame != GFrameCounter) Stats = FEGLoadFrame{GFrameCounter};
	const double Remaining = Budget - Stats.Milliseconds;
	if (Remaining < .25) return;
	const double Begin = FPlatformTime::Seconds();
	const double Deadline = Begin + Remaining * (bBoardReady ? .00053 : .00076);
	ON_SCOPE_EXIT { Stats.Milliseconds += (FPlatformTime::Seconds() - Begin) * 1000.; };
	if (bMenu)
	{
		AdvanceTitle();
		return;
	}
	if (!bPreparing)
	{
		Refresh(bBoardReady);
	}
	if (bLoadingCover && Phase == EEGRunPhase::Opening)
	{
#if WITH_EDITOR
		if (!EditorNotifies.IsEmpty())
		{
			Request(MoveTemp(EditorNotifies));
			EditorNotifies.Reset();
		}
#endif
		SetLoadingScreen(true);
	}
	if (bFailed || !bPreparing || FPlatformTime::Seconds() >= Deadline) return;
	if (!Queued.IsEmpty())
	{
		TArray<FSoftObjectPath> Batch;
		while (!Queued.IsEmpty() && Batch.Num() < 8) Batch.Add(Queued.Pop(EAllowShrinking::No));
		Issue(MoveTemp(Batch));
	}
	ResolveBatch(Deadline);
#if WITH_EDITOR
	// The title-to-board camera sequence can advance concurrently with IO. A pending
	// RequestCompile cannot be preempted by our time slice once it enters the engine.
	if (Phase == EEGRunPhase::Opening && !bLoadingCover) return;
#endif
	if (!bFailed && FPlatformTime::Seconds() < Deadline &&
		((!InFlight && Queued.IsEmpty()) || SystemIndex < Systems.Num() || MaterialIndex < Materials.Num()))
	{
		Prepare(Deadline);
	}
}

bool UEGScenePreload::ReadyForCombat()
{
	if (!bBoardReady || bFailed || Director->RunId() != Run || bPreparing ||
		Director->Phase() != EEGRunPhase::Preparation || IsDragging()) return false;
	// The director keeps a stale-revision start queued. Dispatch never occurs from input,
	// and a pending order will not consume inventory, spawn actors or advance encounter RNG.
	return !Pending() && !bFailed;
}
