#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ProfilingDebugging/TraceAuxiliary.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

#include "Animation/SkeletalMeshActor.h"
#include "Board/EGChessUnit.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "EngineUtils.h"
#include "Presentation/EGCombatAnimInstance.h"
#include "Presentation/EGSettlementDirector.h"
#include "Camera/CameraActor.h"
#include "Combat/EGBattleSubsystem.h"
#include "EGGameConfigDataAsset.h"
#include "Editor.h"
#include "Editor/UnrealEdEngine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "GameFramework/WorldSettings.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/EGChessPlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "PlayInEditorDataTypes.h"
#include "Presentation/EGAudioSubsystem.h"
#include "Presentation/EGAvatarComponent.h"
#include "Presentation/EGCombatCue.h"
#include "Presentation/EGPresentationWorldSubsystem.h"
#include "Presentation/EGTransitionSubsystem.h"
#include "Run/EGEconomySubsystem.h"
#include "Run/EGRunDirectorSubsystem.h"
#include "Run/EGStigmataSubsystem.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Tests/AutomationEditorCommon.h"
#include "UnrealClient.h"
#include "UnrealEdGlobals.h"
#include "Widgets/SWindow.h"
#include "EGUIPlay.h"
#include "EGCampaignShots.h"
#include "Components/DynamicEntryBox.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "EGGameplayTags.h"
#include "Layout/EGRootLayoutWidget.h"
#include "Layout/EGViewModelSubsystem.h"
#include "Screens/EGBoardScreens.h"
#include "Screens/EGMenuScreens.h"
#include "Screens/EGInfoScreens.h"
#include "Screens/EGRewardScreens.h"
#include "Screens/EGWorldIndicators.h"

namespace
{
	int32 CardRank(const UEGCardDataAsset* Card)
	{
		if (!Card || !Card->HeroAsset)
		{
			return 100;
		}
		static const TArray<FName> Priority{TEXT("Human"),	TEXT("Eden"),	TEXT("Elysia"), TEXT("VillV"),
											TEXT("Aponia"), TEXT("Mobius"), TEXT("Griseo"), TEXT("Pardo"),
											TEXT("Hua"),	TEXT("Sakura")};
		const int32 Found = Priority.IndexOfByKey(Card->HeroAsset->StatRowHandle.RowName);
		return Found == INDEX_NONE ? 15 : Found;
	}

	// A legal player policy. It observes the public shop, pays every cost and never touches combat state or the RNG.
	TOptional<FEGOrder> NextPurchase(const UEGEconomySubsystem& Economy, int32 SaveForStory)
	{
		const auto& Party = Economy.Party();
		// Keep two paid cards for the retry case. Nine Story gifts alone fit the ten-card hand.
		// Still click a real offer and pay. Never insert test inventory or bypass the card limit.
		const bool bReserve = SaveForStory > 0;
		if (bReserve && Party.HandCount() >= SaveForStory)
		{
			return {};
		}
		for (const auto& Card : Party.Records)
		{
			if (bReserve || Card.Location != EEGLocation::Hand)
			{
				continue;
			}
			const auto* Same = Party.Records.FindByPredicate(
				[&](const auto& Existing) { return Existing.IsDeployed() && Existing.BaseCard == Card.BaseCard; });
			if (!Same)
			{
				continue;
			}
			auto Order = Economy.NewOrder(EEGOrder::Merge, Card.Id);
			Order.Target = Same->Id;
			if (Economy.Preview(Order) == EEGOrderResult::Success)
			{
				return Order;
			}
		}
		const bool bRoom = !bReserve && Party.Count(EEGLocation::Board) < Economy.Wallet().Population;
		if (bRoom)
		{
			const FEGUnitRecord* Best = nullptr;
			for (const auto& Card : Party.Records)
			{
				if (!Card.IsDeployed() && (!Best || CardRank(Card.Card) < CardRank(Best->Card)))
				{
					Best = &Card;
				}
			}
			if (Best)
			{
				const bool bClose = Best->Hero()->FindStats()->AttackRange < 850.f;
				for (int32 Row = 0; Row < 3; ++Row)
				{
					for (int32 X : {3, 2, 4, 1, 5, 0, 6})
					{
						auto Order = Economy.NewOrder(EEGOrder::Deploy, Best->Id);
						Order.Cell = {X, bClose ? 2 - Row : Row};
						if (Economy.Preview(Order) == EEGOrderResult::Success)
						{
							return Order;
						}
					}
				}
			}
		}
		int32 Score = MAX_int32;
		TOptional<FEGOrder> Buy;
		for (int32 I = 0; I < Economy.Wallet().Shop.Num(); ++I)
		{
			auto* Card = Economy.ShopCard(I);
			if (!Card)
			{
				continue;
			}
			const bool bDuplicate = Party.Records.ContainsByPredicate(
				[Card](const auto& Hero) { return Hero.IsDeployed() && Hero.Card == Card; });
			if (!bRoom && !bDuplicate && !bReserve)
			{
				continue;
			}
			auto Order = Economy.NewOrder(EEGOrder::Buy);
			Order.Slot = I;
			const int32 Rank = CardRank(Card) + ((bRoom && bDuplicate) || (bReserve && !bDuplicate) ? 20 : 0);
			if (Rank < Score && Economy.Preview(Order) == EEGOrderResult::Success)
			{
				Score = Rank;
				Buy = Order;
			}
		}
		if (Buy)
		{
			return Buy;
		}
		if (Economy.Wallet().Gold >= Economy.RefreshCost() + 3)
		{
			auto Refresh = Economy.NewOrder(EEGOrder::Refresh);
			if (Economy.Preview(Refresh) == EEGOrderResult::Success)
			{
				return Refresh;
			}
		}
		return {};
	}

	struct FEGOutputs
	{
		int32 CueCount = 0;
		int32 AudioCount = 0;
		int32 ActiveSounds = 0;
		int32 Releases = 0;
		int32 Ultimates = 0;
		int32 Damage = 0;
	};

	class FEGObserveCampaign final : public IAutomationLatentCommand
	{
	public:
		explicit FEGObserveCampaign(FAutomationTestBase* InTest, bool bRetry = false)
			: Test(InTest), bVerifyRetry(bRetry)
		{
			FParse::Value(FCommandLine::Get(), TEXT("EGBalanceSeed="), Seed);
			FString Choice = TEXT("Unity");
			FParse::Value(FCommandLine::Get(), TEXT("EGBalanceRoute="), Choice);
			Route = FName(*Choice);
			FParse::Value(FCommandLine::Get(), TEXT("EGContractOutput="), Folder);
			if (!Folder.IsEmpty())
			{
				Samples.Reserve(1024 * 1024);
				Samples = TEXT("frame,seconds,ms,stage,phase,actions,ultimates,damage,capture\n");
			}
			LastChange = FPlatformTime::Seconds();
		}
		virtual bool Update() override;
		~FEGObserveCampaign() override
		{
			if (bTraceOwned) FTraceAuxiliary::Stop();
			if (Shots) Shots->WriteLabels(Folder);
			if (!Samples.IsEmpty())
			{
				FFileHelper::SaveStringToFile(Samples, *(Folder / TEXT("CampaignFrames.csv")),
					FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
			}
			if (FX.IsValid())
			{
				FX->OnSpawn.Remove(CueHandle);
			}
			if (Audio.IsValid())
			{
				Audio->OnRequested.Remove(SoundHandle);
				Audio->OnStarted.Remove(StartHandle);
			}
			if (Battle.IsValid())
			{
				Battle->OnAction.Remove(ReleaseHandle);
				Battle->OnCombatResolved.Remove(DamageHandle);
			}
		}

	private:
		void Log(const FString& Text)
		{
			Test->AddInfo(Text);
			UE_LOG(LogTemp, Display, TEXT("EG PIE %s"), *Text);
			LastChange = FPlatformTime::Seconds();
		}
		bool Fail(const FString& Message)
		{
			Gesture.Cancel();
			Capture(TEXT("Failure"));
			Test->AddError(Message);
			return true;
		}
		bool TextureSeries(const FString& Id)
		{
			if (!bTextureReview) return false;
			int32& Frame = TextureFrames.FindOrAdd(Id);
			if (Frame >= 6) return false;
			if (GFrameCounter > NextPhoto)
			{
				Capture(FString::Printf(TEXT("Textures_%s_%02d"), *Id, ++Frame));
				NextPhoto = GFrameCounter + 3;
			}
			return true;
		}
		const bool bTextureReview = FParse::Param(FCommandLine::Get(), TEXT("EGTextureReview"));
		const bool bNoScreenshots = FParse::Param(FCommandLine::Get(), TEXT("EGTimingOnly"));
		EGPlay::FImageBatch Captures;
		EGPlay::FWindowCaptures HoldFrames;
		TMap<FString,int32> TextureFrames;
		uint64 NextPhoto = 0;
		void Capture(const FString& Name)
		{
			if (bNoScreenshots && Name != TEXT("Failure")) return;
			if (Folder.IsEmpty() || Pictures.Contains(Name) || FScreenshotRequest::IsScreenshotRequested())
			{
				return;
			}
			Pictures.Add(Name);
			bCaptured = true;
			if (Name == TEXT("RouteHold") || Name.StartsWith(TEXT("RewardHold")))
			{
				// A synchronous redraw can stretch a short press past the seal
				// threshold. Observe the actual partially filled ring in flight.
				HoldFrames.CaptureNext(Name);
				return;
			}
			EGPlay::Picture(Name, &Captures);
		}
		TSharedPtr<FEGCampaignShots> Shots;
		void Listen(UWorld& World)
		{
			Battle = World.GetSubsystem<UEGBattleSubsystem>();
			FX = World.GetSubsystem<UEGCueWorldSubsystem>();
			Audio = World.GetGameInstance()->GetSubsystem<UEGAudioSubsystem>();
			if (FParse::Param(FCommandLine::Get(), TEXT("EGActionReview")) && !bNoScreenshots)
			{
				Shots = MakeShared<FEGCampaignShots>();
			}
			CueHandle = FX->OnSpawn.AddLambda(
				[Stats = Outputs, Photo = Shots](FGameplayTag Tag, UNiagaraComponent* System,
												 const USceneComponent* Mesh, FName Socket)
				{
					if (Tag.IsValid() && System)
					{
						++Stats->CueCount;
						if (Photo) Photo->Launch(Tag, *System, Mesh, Socket);
					}
				});
			SoundHandle = Audio->OnRequested.AddLambda([Stats = Outputs](FName, USoundBase*, EEGAudioBus)
													   { ++Stats->AudioCount; });
			StartHandle = Audio->OnStarted.AddLambda(
				[Stats = Outputs](FName Bank, USoundBase*, EEGAudioBus)
				{
					++Stats->ActiveSounds;
					if (Bank == TEXT("StigmaHover") || Bank == TEXT("StigmaHold") || Bank == TEXT("StigmaConfirm"))
					{
						UE_LOG(LogTemp, Display, TEXT("EG PIE UI_AUDIO=started %s"), *Bank.ToString());
					}
				});
			ReleaseHandle = Battle->OnAction.AddLambda([Stats = Outputs](AEGChessUnit&, FGameplayTag Tag)
			{
				++Stats->Releases;
				Stats->Ultimates += Tag == EGTags::Ultimate;
			});
			DamageHandle = Battle->OnCombatResolved.AddLambda(
				[Stats = Outputs](AEGChessUnit&, AEGChessUnit&, const FEGCombatResolution& R)
				{
					if (R.HealthLoss > 0.f)
					{
						++Stats->Damage;
					}
				});
		}
		FAutomationTestBase* Test;
		TSharedRef<FEGOutputs> Outputs = MakeShared<FEGOutputs>();
		TWeakObjectPtr<UEGCueWorldSubsystem> FX;
		TWeakObjectPtr<UEGAudioSubsystem> Audio;
		TWeakObjectPtr<UEGBattleSubsystem> Battle;
		FDelegateHandle CueHandle, SoundHandle, StartHandle, ReleaseHandle, DamageHandle;
		FName Route;
		bool bVerifyRetry = false;
		bool bRetried = false, bCapturedFailure = false, bSawGifts = false;
		bool bOverflowChecked = false;
		TArray<FGuid> ExpectedHand;
		int32 ExpectedWallet = INDEX_NONE;
		FEGRunCheckpoint Checkpoint;
		int64 RouteRevision = 0;
		FGuid Selling;
		int32 Seed = 110500;
		FString Folder;
		FString Samples;
		double LastSample = 0.;
		bool bCaptured = false;
		TSet<FString> Pictures;
		double LastChange = 0.;
		double Observed = 0.;
		EEGSceneState Scene = EEGSceneState::Dormant;
		EEGRunPhase Phase = EEGRunPhase::Inactive;
		int32 Stage = 0;
		int32 Started = 0;
		int32 Recorded = 0;
		enum class EInputStep
		{
			Idle,
			Move,
			Drop,
			Observe
		};
		EInputStep Action = EInputStep::Idle;
		EGPlay::FGesture Gesture;
		FEGOrder Issued;
		FIntPoint Address = FIntPoint::ZeroValue;
		double NextAction = 0.;
		uint64 NextInputFrame = 0;
		double PublicationDeadline = 0.;
		int32 Previewed = 0;
		int32 ChoicePicture = 0;
		int32 GalleryPicture = 0;
		FName HeldChoice;
		double HoldStarted = 0.;
		double SealObserved = 0.;
		bool bSampledHold = false;
		int32 Orders = 0;
		int32 Merges = 0;
		FName ExpectedReward;
		bool bClickStarted = false, bPauseRequested = false, bGauges = false, bFloating = false,
			 bCapturedVictory = false;
		FGuid FirstRun;
		bool bTraceOwned = false;
		bool bMenu = false, bOrbit = false, bDirectResult = false, bRestart = false, bReturning = false;
		struct FInterlude
		{
			int32 Resumed = 0;
			int32 Completed = 0;
			TOptional<float> PausedClock;
			double StartedAt = 0.;
			bool bSampled = false;
			bool bSkipRequested = false;
			bool bCheckSkip = FParse::Param(FCommandLine::Get(), TEXT("EGCheckMovieSkip"));
		};
		FInterlude Movie;
		bool ObserveInterlude(UEGPresentationWorldSubsystem& View, UEGRootLayoutWidget& Layout,
							  float Remaining, double Now);
	};

	bool FEGObserveCampaign::ObserveInterlude(UEGPresentationWorldSubsystem& View, UEGRootLayoutWidget& Layout,
											  float Remaining, double Now)
	{
		if (!Battle.IsValid())
		{
			return Fail(TEXT("Interlude lost its battle"));
		}
		const int32 Play = Movie.Resumed + 1;
		if (Scene != EEGSceneState::Transformation)
		{
			const int32 Expected = Movie.Completed + (Movie.bSkipRequested ? 0 : 1);
			if (View.GetWorld()->IsPaused() || Battle->Suspended() || View.MovieFrame() ||
				View.MoviesStarted() != Play || View.MoviesCompleted() != Expected)
			{
				return Fail(TEXT("The battle never recovered its media pause"));
			}
			Log(Movie.bSkipRequested ? TEXT("TRANSFORMATION=skipped_paused_resumed")
									 : TEXT("TRANSFORMATION=decoded_paused_resumed"));
			Movie.PausedClock.Reset();
			Movie.Completed = Expected;
			Movie.Resumed = Play;
			return false;
		}

		if (!View.GetWorld()->IsPaused() || !Battle->Suspended() || !View.MovieFrame())
		{
			return Fail(TEXT("Interlude lost pause or media"));
		}
		if (!Movie.PausedClock.IsSet())
		{
			Movie.PausedClock = Remaining;
			Movie.StartedAt = 0.;
			Movie.bSampled = false;
			Movie.bSkipRequested = false;
		}
		if (!FMath::IsNearlyEqual(Movie.PausedClock.GetValue(), Remaining, .001f))
		{
			return Fail(TEXT("A cinematic advanced the suspended round clock"));
		}
		if (View.MoviesStarted() != Play)
		{
			return false;
		}
		// Time each shot from actual playback, including seeks on an open player.
		if (Movie.StartedAt == 0.)
		{
			Movie.StartedAt = Now;
		}
		const double Elapsed = Now - Movie.StartedAt;
		if (!bNoScreenshots && !Movie.bSampled && Elapsed >= 1.)
		{
			const FString Name =
				Play == 1 ? FString(TEXT("Transformation")) : FString::Printf(TEXT("Transformation%d"), Play);
			Capture(Name);
			Movie.bSampled = Pictures.Contains(Name);
		}
		if (Movie.bCheckSkip && Play == 2 && !Movie.bSkipRequested && Elapsed >= 1.25)
		{
			if (View.MoviesOpened() != 1 || View.MoviesCompleted() != 1)
			{
				return Fail(TEXT("The second interlude did not reuse the first completed player"));
			}
			FString Reason;
			auto* Overlay = Cast<UEGCinematicOverlay>(Layout.Active(EGTags::UILayerOverlay));
			if (!Overlay || !EGPlay::Click(Overlay, TEXT("SkipScene"), Reason))
			{
				return Fail(TEXT("Skip replay: ") + Reason);
			}
			Movie.bSkipRequested = true;
		}
		return false;
	}

	bool FEGObserveCampaign::Update()
	{
		const auto Now = FPlatformTime::Seconds();
		if (Now - LastChange > 210.)
		{
			return Fail(
				FString::Printf(TEXT("No progression: scene=%d stage=%d phase=%d"), int32(Scene), Stage, int32(Phase)));
		}
		auto* World = GEditor ? GEditor->PlayWorld.Get() : nullptr;
		if (!World || !World->HasBegunPlay() || World->bIsTearingDown)
		{
			return false;
		}
		auto* View = World->GetSubsystem<UEGPresentationWorldSubsystem>();
		auto* PC = Cast<AEGChessPlayerController>(World->GetFirstPlayerController());
		auto* Director = World->GetSubsystem<UEGRunDirectorSubsystem>();
		auto* UI = World->GetSubsystem<UEGViewModelSubsystem>();
		auto* Layout = UI ? UI->Layout() : nullptr;
		if (!View || !Director || !PC || !Layout)
		{
			return false;
		}
		auto* Drawer = Layout->Active(EGTags::UILayerGameMenu);
		auto* Window = Layout->Active(EGTags::UILayerModal);
		auto* Game = Cast<UEGBoardHUD>(Layout->Active(EGTags::UILayerGame));
		FString Why;
		auto Ready = [&]()
		{
			// A synchronous asset load can consume the time budget before the next world tick.
			// Allow the queued inventory refresh and a Slate layout pass to run after each input.
			if (Now < NextAction || GFrameCounter < NextInputFrame)
			{
				return false;
			}
			NextAction = Now + .16;
			NextInputFrame = GFrameCounter + 3;
			return true;
		};
		if (Scene != View->State() || Phase != Director->Phase() || Stage != Director->Stage())
		{
			Scene = View->State();
			Phase = Director->Phase();
			Stage = Director->Stage();
			Observed = Now;
			Log(FString::Printf(TEXT("scene=%s stage=%d phase=%s level=%s"), *UEnum::GetValueAsString(Scene), Stage,
								*UEnum::GetValueAsString(Phase), *World->GetMapName()));
		}
		const double Age = Now - Observed;
		if (!Samples.IsEmpty())
		{
			if (LastSample > 0.)
			{
				Samples.Appendf(TEXT("%llu,%.6f,%.3f,%d,%s,%d,%d,%d,%d\n"), GFrameCounter, Now,
					(Now - LastSample) * 1000., Stage, *UEnum::GetValueAsString(Phase), Outputs->Releases,
					Outputs->Ultimates, Outputs->Damage, int32(bCaptured));
			}
			LastSample = Now;
			bCaptured = false;
		}
		HoldFrames.Pump(Gesture.Active());
		if (Shots && Shots->Update(*World, Stage))
		{
			bCaptured = true;
		}
		if (Scene == EEGSceneState::Failed)
		{
			return Fail(TEXT("Presentation reported a failed transition"));
		}
		if (Scene == EEGSceneState::Menu)
		{
			if (Age < 1.)
			{
				return false;
			}
			if (Director->Phase() != EEGRunPhase::Inactive || Director->RunId().IsValid() || View->Streamed())
			{
				return Fail(TEXT("Campaign resources or economy started before the menu command"));
			}
			if (!PC->GetViewTarget() || !PC->GetViewTarget()->ActorHasTag(TEXT("EG.MenuCamera")))
			{
				return Fail(TEXT("Formal menu camera not bound"));
			}
			const auto* Camera = Cast<ACameraActor>(PC->GetViewTarget());
			const auto& Title = EGGameData::Config()->Title;
			if (!Camera || !FMath::IsNearlyEqual(Camera->GetCameraComponent()->FieldOfView, Title.FieldOfView, .01f))
			{
				return Fail(TEXT("Title camera lost its lens"));
			}
			int32 Staged = 0;
			for (TActorIterator<ASkeletalMeshActor> It(World); It; ++It)
			{
				if (!It->ActorHasTag(TEXT("EG.TitleDouble")))
				{
					continue;
				}
				const auto* Body = It->GetSkeletalMeshComponent();
				const auto* Graph = Cast<UEGCombatAnimInstance>(Body->GetAnimInstance());
				if (It->IsHidden() || !Graph || !Graph->PassiveClip || Graph->PassiveTime <= 0.f ||
					!FMath::IsNearlyEqual(Body->GlobalAnimRateScale, Title.IdleRate) ||
					!FMath::IsNearlyEqual(Body->GetComponentScale().Z, 1., .01))
				{
					return Fail(TEXT("Expected two animated human-scale title doubles"));
				}
				++Staged;
			}
			if (Staged != 2 || !Cast<UEGMainMenu>(Drawer) || Window || Game)
			{
				return Fail(TEXT("Missing a title double or original menu"));
			}
			if (bReturning)
			{
				if (Battle.IsValid())
				{
					return Fail(TEXT("Previous battle world still retained after map return"));
				}
				Log(TEXT("MENU_RETURN=checked"));
				return true;
			}
			if (!bMenu)
			{
				Capture(TEXT("Menu"));
				bMenu = true;
				return false;
			}
			if (Age >= 1.5 && !bClickStarted)
			{
				bClickStarted = true;
				if (!EGPlay::Click(Drawer, TEXT("OpeningStart"), Why))
				{
					return Fail(Why);
				}
			}
			return false;
		}
		if (Scene == EEGSceneState::Loading || Scene == EEGSceneState::Dormant)
		{
			return false;
		}
		if (Scene == EEGSceneState::Opening)
		{
			if (!bMenu)
			{
				return Fail(TEXT("Opening bypassed the configured menu"));
			}
			if (!Battle.IsValid())
			{
				Listen(*World);
			}
			if (Age > 4.5)
			{
				Capture(TEXT("OrbitWalk"));
			}
			if (Age > 9.)
			{
				Capture(TEXT("OrbitSettle"));
			}
			if (Age > .6)
			{
				Capture(TEXT("Orbit"));
				bOrbit = true;
			}
			return false;
		}
		if (!bOrbit || !View->Streamed() || !Battle.IsValid())
		{
			return Fail(TEXT("Preparation without completed presentation preload"));
		}
		if (World->GetWorldSettings()->bHighPriorityLoadingLocal)
		{
			return Fail(TEXT("Loading screen priority remained active after the opening"));
		}
		auto& Economy = *World->GetSubsystem<UEGEconomySubsystem>();
		auto& Rewards = *World->GetSubsystem<UEGStigmataSubsystem>();
		if (Phase == EEGRunPhase::Preparation && HoldStarted > 0.)
		{
			Gesture.Cancel();
			const double Finished = FPlatformTime::Seconds();
			if (SealObserved <= 0. || Finished - SealObserved < .15 || Finished - SealObserved > .35 ||
				Finished - HoldStarted < 1.065)
			{
				return Fail(FString::Printf(TEXT("Missing or mistimed 220 ms seal before the grant, held=%.5f observed=%.5f"),
					Finished - HoldStarted, SealObserved > 0. ? Finished - SealObserved : 0.));
			}
			if (!bSampledHold || !Rewards.Owns(HeldChoice))
			{
				return Fail(TEXT("Hold did not grant the displayed choice"));
			}
			Log(FString::Printf(TEXT("SEAL=checked reward=%s held=%.5f observed=%.5f"), *HeldChoice.ToString(),
				Finished - HoldStarted, Finished - SealObserved));
			SealObserved = 0.;
			ExpectedReward = HeldChoice;
			Log(FString::Printf(TEXT("HOLD=checked reward=%s stage=%d"), *HeldChoice.ToString(), Stage - 1));
			HoldStarted = 0.;
			bSampledHold = false;
		}
		if (Scene == EEGSceneState::Transformation || Movie.PausedClock.IsSet())
		{
			return ObserveInterlude(*View, *Layout, Director->Time().Remaining, Now);
		}
		if (Scene == EEGSceneState::Finale)
		{
			return Fail(TEXT("Retired finale intercepted the result"));
		}
		if (Phase == EEGRunPhase::Finished && Director->Won() && !bDirectResult)
		{
			if (Scene != EEGSceneState::Board || View->IsBlocking() || View->MovieFrame() ||
				!View->Subtitle().IsEmpty() || !View->Speaker().IsEmpty() || World->IsPaused() ||
				Director->Results().Num() != UEGRunDataAsset::StageCount)
			{
				return Fail(TEXT("Last receipt did not go straight to the result"));
			}
			// Snapshot only resident objects after combat. Never load or rebuild content for the audit.
			if (!Folder.IsEmpty())
			{
				FString Textures(TEXT("path,width,height,group,format,mips,resident_mips,resident_bytes,never_stream\n"));
				const FName ProjectMount = FPackageName::GetPackageMountPoint(EGGameData::BoardMapName().ToString());
				for (TObjectIterator<UTexture2D> It; It; ++It)
				{
					if (!It->GetResource() || FPackageName::GetPackageMountPoint(It->GetPackage()->GetName()) != ProjectMount)
					{
						continue;
					}
					Textures.Appendf(TEXT("%s,%d,%d,%s,%s,%d,%d,%u,%d\n"), *It->GetPathName(), It->GetSizeX(),
						It->GetSizeY(), *UEnum::GetValueAsString(It->LODGroup.GetValue()), GPixelFormats[It->GetPixelFormat()].Name,
						It->GetNumMips(), It->GetNumResidentMips(), It->CalcTextureMemorySizeEnum(TMC_ResidentMips),
						int32(It->NeverStream));
				}
				FFileHelper::SaveStringToFile(Textures, *(Folder / TEXT("Textures.csv")),
					FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
			}
			bDirectResult = true;
			Log(TEXT("RESULT=direct stage=7 receipt=7"));
		}
		if (Phase == EEGRunPhase::Settlement)
		{
			if (Scene != EEGSceneState::Showdown)
			{
				return Fail(TEXT("Settlement without chess master sequence"));
			}
			if (Age > EGGameData::Balance().CombatResolveHoldSeconds + 1.55)
			{
				Capture(TEXT("MasterStrike"));
			}
			return false;
		}
		if (bRestart)
		{
			if (Phase != EEGRunPhase::Preparation || Age < .4 || !Game || !Ready())
			{
				return false;
			}
			if (FirstRun == Director->RunId() || !Director->Results().IsEmpty() || Director->Stage() != 1 ||
				Rewards.Read().Acquired.Num() != 0 || !Rewards.Read().Route.IsNone() || View->ImpactCount() != 0 ||
				!UI->Model<UEGStigmataViewModel>()->Owned.IsEmpty())
			{
				return Fail(TEXT("New campaign retained a previous receipt, stage, route or director"));
			}
			if (bReturning)
			{
				return false;
			}
			if (!bPauseRequested)
			{
				TRACE_CPUPROFILER_EVENT_SCOPE(EG_Pause_Click);
				Log(TEXT("ROUND_TRIP=checked stage=1"));
				if (!EGPlay::Click(Game, TEXT("PauseGame"), Why))
				{
					return Fail(Why);
				}
				bPauseRequested = true;
				return false;
			}
			TRACE_CPUPROFILER_EVENT_SCOPE(EG_Pause_ToTitle);
			if (!Cast<UEGPauseMenu>(Window) || !World->IsPaused() || !EGPlay::Click(Window, TEXT("ToTitle"), Why))
			{
				return Fail(TEXT("Return to menu rejected ") + Why);
			}
			bReturning = true;
			return false;
		}
		while (Recorded < Director->Results().Num())
		{
			const auto& Result = Director->Results()[Recorded++];
			if (Result.Stage != Recorded || !Result.RoundId.IsValid())
			{
				return Fail(TEXT("Duplicate or missing round receipt"));
			}
			Log(FString::Printf(TEXT("receipt=%d won=%d elapsed=%.1f gold=%d corruption=%d impacts=%d"), Result.Stage,
								Result.bWon, Result.Time, Result.Gold, Director->Corruption(), View->ImpactCount()));
			if (View->ImpactCount() != Recorded + int32(bRetried))
			{
				return Fail(TEXT("Incorrect master impact count"));
			}
		}
		if (Phase == EEGRunPhase::Reward)
		{
			// Ready() paces input at 160 ms. After sampling the held pointer we issue no
			// further input. Observe every frame of the 220 ms seal instead of aliasing it.
			const bool bObserveHold = Stage == 2 && HoldStarted > 0. && bSampledHold;
			if (Age < .5 || (!bObserveHold && !Ready()) || FScreenshotRequest::IsScreenshotRequested())
			{
				return false;
			}
			const auto Offer = Rewards.Offer();
			auto* ChoicePage = Cast<UEGRewardChoice>(Window);
			const FName PageId = Offer.bRoutes ? TEXT("EndgameRouteModal") : TEXT("StigmataChoiceModal");
			if (!ChoicePage || ChoicePage->Id() != PageId || Game || Offer.Ids.Num() != 3)
			{
				return Fail(FString::Printf(TEXT("Expected %s with three options, got %s count=%d"), *PageId.ToString(),
											*GetNameSafe(Window), Offer.Ids.Num()));
			}
			const auto* Signets = UI->Model<UEGStigmataViewModel>();
			const auto* List = Cast<UDynamicEntryBox>(ChoicePage->GetWidgetFromName(TEXT("Options")));
			if (!List || List->GetAllEntries().Num() != Offer.Ids.Num() || Signets->Revision() != Offer.Revision)
			{
				return Fail(TEXT("Offer not projected to designer entries"));
			}
			const FName NextRoute = bVerifyRetry && !bRetried ? FName(TEXT("Story")) : Route;
			FName Choice = Offer.bRoutes ? NextRoute : Offer.Ids[0];
			if (!Offer.bRoutes)
			{
				for (FName Name :
					 {FName(TEXT("Gold")), FName(TEXT("Discipline")), FName(TEXT("Daybreak")), FName(TEXT("Infinity"))})
				{
					if (Offer.Ids.Contains(Name))
					{
						Choice = Name;
						break;
					}
				}
			}
			if (!Offer.Ids.Contains(Choice))
			{
				return Fail(TEXT("Missing reward in offer"));
			}
			// A completed hold owns a short, non-interactive flash. It has a selection but
			// no grant or manual confirmation. Validate this separately from initial selection.
			if (Stage == 2 && HoldStarted > 0. && bSampledHold && !Signets->Selected.IsNone())
			{
				const double At = FPlatformTime::Seconds();
				if (!Gesture.Active() || Choice != HeldChoice || Signets->Selected != Choice || Signets->bCanConfirm ||
					!ExpectedReward.IsNone() || Rewards.Owns(Choice) || At - HoldStarted < .845 || At - HoldStarted > 1.3)
				{
					return Fail(TEXT("Early, conflicting or unlocked seal"));
				}
				for (auto* Option : List->GetAllEntries())
				{
					auto* Card = Cast<UEGSignetCard>(Option);
					if (!Card || Card->Key() != Choice)
					{
						continue;
					}
					const auto* Ring = Cast<UImage>(Card->GetWidgetFromName(TEXT("HoldProgress")));
					const auto* Mark = Card->GetWidgetFromName(TEXT("SelectedMark"));
					auto* Fill = Ring ? Cast<UMaterialInstanceDynamic>(Ring->GetBrush().GetResourceObject()) : nullptr;
					if (!Fill || Fill->K2_GetScalarParameterValue(TEXT("Progress")) != 1.f ||
						!Mark || Mark->GetRenderOpacity() < .9f || !EGPlay::ClearEngraving(*Card, true, Why))
					{
						return Fail(TEXT("Seal flash missing the full ring and marker ") + Why);
					}
					if (SealObserved <= 0.)
					{
						SealObserved = At;
					}
					return false;
				}
				return Fail(TEXT("Missing held choice during the seal"));
			}
			if (ExpectedReward.IsNone())
			{
				if (Signets->bCanConfirm || !Signets->Selected.IsNone())
				{
					return Fail(TEXT("Unselected reward already confirmable"));
				}
				if (TextureSeries(Offer.bRoutes ? TEXT("Routes") : FString::Printf(TEXT("Reward%d"), Stage)))
					return false;
				if (GalleryPicture != Stage)
				{
					GalleryPicture = Stage;
					Capture(Offer.bRoutes ? FString(TEXT("RouteGallery")) : FString::Printf(TEXT("Gallery%d"), Stage));
					return false;
				}
				for (auto* Option : List->GetAllEntries())
				{
					auto* Card = Cast<UEGSignetCard>(Option);
					if (!Card || Card->Key() != Choice)
					{
						continue;
					}
					if (HoldStarted == 0.)
					{
						if (!Gesture.Begin(Card, Why))
						{
							return Fail(Why);
						}
						HeldChoice = Choice;
						HoldStarted = FPlatformTime::Seconds();
						return false;
					}
					if (!bSampledHold)
					{
						if (FPlatformTime::Seconds() - HoldStarted < .38)
						{
							return false;
						}
						if (!Card->GetWidgetFromName(TEXT("HoldProgress"))->IsVisible())
						{
							return Fail(TEXT("No hold progress"));
						}
						if (!EGPlay::ClearEngraving(*Card, true, Why))
						{
							return Fail(Why);
						}
						Capture(Offer.bRoutes ? TEXT("RouteHold") : FString::Printf(TEXT("RewardHold%d"), Stage));
						bSampledHold = true;
						return false;
					}
					if (Stage == 2)
					{
						// Let one real pointer hold complete. Other offers exercise release + explicit confirmation.
						if (FPlatformTime::Seconds() - HoldStarted > 3.)
						{
							return Fail(TEXT("Hold never confirmed"));
						}
						return false;
					}
					HoldStarted = 0.;
					bSampledHold = false;
					if (!Gesture.Release(Why))
					{
						return Fail(Why);
					}
					ExpectedReward = Choice;
					return false;
				}
				return Fail(TEXT("Reward card not found"));
			}
			if (Signets->Selected != Choice || !Signets->bCanConfirm || ExpectedReward != Choice)
			{
				return Fail(TEXT("Selection did not enable the matching confirmation"));
			}
			if (ChoicePicture != Stage)
			{
				if (bVerifyRetry && Offer.bRoutes && !bRetried)
				{
					Checkpoint = Director->Checkpoint();
					RouteRevision = Offer.Revision;
					if (Checkpoint.History.Num() != 6 || Checkpoint.Stage != 6 ||
						!Director->ValidateCheckpoint(Checkpoint))
					{
						return Fail(TEXT("No valid sixth-stage checkpoint before route selection"));
					}
				}
				Capture(Offer.bRoutes ? FString(bRetried ? TEXT("RetryRoutes") : TEXT("Routes"))
									  : FString::Printf(TEXT("Reward%d"), Stage));
				ChoicePicture = Stage;
				return false;
			}
			if (!EGPlay::Click(ChoicePage, TEXT("ConfirmChoice"), Why) ||
				Director->Phase() != EEGRunPhase::Preparation || !Rewards.Owns(Choice))
			{
				return Fail(TEXT("Reward confirmation failed ") + Why);
			}
			Log(FString::Printf(TEXT("reward=%s stage=%d"), *Choice.ToString(), Stage));
			return false;
		}
		if (Phase == EEGRunPhase::Preparation)
		{
			if (Director->IsCombatQueued())
			{
				return Director->CanEditBoard() || Started != Stage ? Fail(TEXT("Unstable queued order")) : false;
			}
			if (!FirstRun.IsValid())
			{
				for (TActorIterator<ASkeletalMeshActor> It(World); It; ++It)
				{
					if (It->ActorHasTag(TEXT("EG.TitleDouble")))
					{
						return Fail(TEXT("A menu double survived preparation"));
					}
				}
				int32 MasterPairs = 0;
				for (TActorIterator<AEGSettlementDirector> It(World); It; ++It)
				{
					if (It->IsHidden() || It->StationBody(true)->bHiddenInGame || It->StationBody(false)->bHiddenInGame)
					{
						return Fail(TEXT("Opening did not hand both visible masters to settlement"));
					}
					++MasterPairs;
				}
				if (MasterPairs != 1)
				{
					return Fail(TEXT("Expected exactly one active settlement pair"));
				}
				FirstRun = Director->RunId();
			}
			if (Age < .4 || !Ready() || FScreenshotRequest::IsScreenshotRequested() ||
				Cast<UEGOpeningLoadingOverlay>(Layout->Active(EGTags::UILayerOverlay)))
			{
				return false;
			}
			if (Director->Seed() != Seed || Stage != Started + 1 || !Director->CanEditBoard() || !Game || Window)
			{
				return Fail(TEXT("Unexpected seed, stage or board interactivity"));
			}
			const auto* Shop = UI->Model<UEGEconomyViewModel>();
			const auto* Signets = UI->Model<UEGStigmataViewModel>();
			if (Shop->Revision() != Economy.Revision() ||
				Signets->Owned.Num() != Rewards.Read().Acquired.Num() + int32(!Rewards.Read().Route.IsNone()))
			{
				// Slate may dispatch release between the world and viewport ticks on a slow frame.
				// Do not send another input until both revisions match. A stuck view is still a failure.
				if (PublicationDeadline == 0.)
				{
					PublicationDeadline = Now + 2.;
				}
				if (Now < PublicationDeadline)
				{
					return false;
				}
				return Fail(FString::Printf(
					TEXT("HUD publication mismatch stage=%d input=%d order=%d revisions=%lld/%lld rewards=%d/%d"),
					Stage, int32(Action), int32(Issued.Action), Shop->Revision(), Economy.Revision(),
					Signets->Owned.Num(), Rewards.Read().Acquired.Num() + int32(!Rewards.Read().Route.IsNone())));
			}
			PublicationDeadline = 0.;
			if (!ExpectedReward.IsNone())
			{
				auto* Icons = Cast<UDynamicEntryBox>(Game->GetWidgetFromName(TEXT("SignetIcons")));
				if (!Rewards.Owns(ExpectedReward) || !Icons || Icons->GetAllEntries().Num() != Signets->Owned.Num())
				{
					return Fail(TEXT("Selected reward missing after confirmation"));
				}
				ExpectedReward = NAME_None;
			}
			if (Action == EInputStep::Move)
			{
				if (!Gesture.Move(EGPlay::Cell(*World, Address), Why))
				{
					return Fail(Why);
				}
				Action = EInputStep::Drop;
				return false;
			}
			if (Action == EInputStep::Drop)
			{
				if (!PC->IsDragging() || !Gesture.Release(Why))
				{
					return Fail(TEXT("Drag or release failed ") + Why);
				}
				Action = EInputStep::Observe;
				return false;
			}
			if (Action == EInputStep::Observe)
			{
				if (Economy.Revision() != Issued.Revision + 1 || PC->IsDragging())
				{
					return Fail(
						FString::Printf(TEXT("Expected one UI transaction: stage=%d op=%d before=%lld after=%lld"),
										Stage, int32(Issued.Action), Issued.Revision, Economy.Revision()));
				}
				if (Issued.Action == EEGOrder::Buy && Economy.ShopCard(Issued.Slot))
				{
					return Fail(TEXT("Purchase did not empty the selected slot"));
				}
				if (Issued.Action == EEGOrder::Merge)
				{
					if (Economy.Party().Find(Issued.Unit) || !Economy.Party().Find(Issued.Target))
					{
						return Fail(TEXT("Merge did not consume the source or retain the target"));
					}
					++Merges;
				}
				Action = EInputStep::Idle;
				++Orders;
			}
			const bool bStressRestore = bVerifyRetry && Stage == UEGRunDataAsset::StageCount && !bRetried;
			if (bStressRestore)
			{
				if (Rewards.Read().Route != TEXT("Story") ||
					Economy.Wallet().Population != Director->Run()->CardPool.Num())
				{
					return Fail(TEXT("Story did not grant full capacity"));
				}
				if (!bSawGifts)
				{
					bSawGifts = true;
					const auto* Hand = UI->Model<UEGHandViewModel>();
					const int32 Count = Economy.Party().HandCount();
					const int32 Gifts = Director->Run()->CardPool.Num();
					const int32 Limit = Director->Run()->HandLimit;
					const int32 Saved = Checkpoint.Inventory.Party.HandCount();
					if (Count < Gifts || Count != Saved + Gifts || Count != Limit + 1 || !Hand ||
						Hand->Warning.IsEmpty() || !Hand->Cards.Num() || Hand->Cards.Num() != Count ||
						Hand->WarningVisible == ESlateVisibility::Collapsed || Hand->WarningVisible == ESlateVisibility::Hidden)
					{
						return Fail(FString::Printf(TEXT("Missing Story gifts or overflow warning, hand=%d limit=%d saved=%d gifts=%d"),
							Count, Limit, Saved, Gifts));
					}
					// Inspect the actual bound text after Slate layout. The bright deployment edge
					// used to pass directly through this line, even though the VM was correct.
					auto* Notice = Game ? Cast<UTextBlock>(Game->GetWidgetFromName(TEXT("Overflow"))) : nullptr;
					auto* Capacity = Game ? Cast<UTextBlock>(Game->GetWidgetFromName(TEXT("HandCount"))) : nullptr;
					auto* Entries = Game ? Game->GetWidgetFromName(TEXT("HandCards")) : nullptr;
					if (!Notice || !Notice->IsVisible() || !Notice->GetText().EqualTo(Hand->Warning) ||
						!Capacity || !Capacity->IsVisible() || !Capacity->GetText().EqualTo(Hand->Count) || !Entries ||
						Notice->GetFont().OutlineSettings.OutlineSize < 2 || Notice->GetRenderOpacity() < .95f)
					{
						return Fail(TEXT("Overflow notice or hand count lost its live text, outline or visibility"));
					}
					const auto Box = Notice->GetCachedGeometry().GetRenderBoundingRect();
					const auto Label = Capacity->GetCachedGeometry().GetRenderBoundingRect();
					const auto Root = Game->GetCachedGeometry().GetRenderBoundingRect();
					const double Gap = Box.Left - (Label.Left + Label.Right + Capacity->GetDesiredSize().X) * .5;
					const double CardsTop = Entries->GetCachedGeometry().GetRenderBoundingRect().Top;
					if (Gap < 12. || Box.Top < Root.Top + Root.GetSize().Y * .80 ||
						Box.Right > Root.Right || Box.GetSize().X < Notice->GetDesiredSize().X ||
						Box.Bottom > CardsTop || FMath::Abs(Box.Top + Box.Bottom - Label.Top - Label.Bottom) > 8.)
					{
						return Fail(FString::Printf(TEXT("Obstructed overflow: gap=%.1f y=%.1f..%.1f count=%.1f..%.1f cards=%.1f"),
							Gap, Box.Top, Box.Bottom, Label.Top, Label.Bottom, CardsTop));
					}
					Log(FString::Printf(TEXT("OVERFLOW_UI=checked gap=%.1f y=%.1f..%.1f cards=%.1f"),
						Gap, Box.Top - Root.Top, Box.Bottom - Root.Top, CardsTop - Root.Top));
					Log(FString::Printf(TEXT("STORY=checked saved=%d gifts=%d hand=%d limit=%d warning=1"),
						Saved, Gifts, Count, Limit));
					Capture(TEXT("Story"));
					return false;
				}
				// Deliberately sell the deployed non-starters by inspecting each piece. Challenge
				// the boss with just the protected opening card. No stat or combat overrides.
				if (Selling.IsValid())
				{
					if (Gesture.Active())
					{
						if (!Gesture.Release(Why))
						{
							return Fail(Why);
						}
						return false;
					}
					const auto* Info = UI->Model<UEGUnitInspectionViewModel>();
					if (!Cast<UEGUnitInspector>(Drawer) || Info->InspectedId() != Selling || !Info->bCanSell)
					{
						return Fail(TEXT("Cannot inspect the selected deployed card for sale"));
					}
					const auto Before = Economy.Revision();
					const auto AfterSale = Economy.Wallet().Gold + Economy.SaleValue(Selling);
					if (!EGPlay::Click(Drawer, TEXT("Sell"), Why) || Economy.Revision() != Before + 1 ||
						Economy.Party().Find(Selling) || Economy.Wallet().Gold != AfterSale)
					{
						return Fail(TEXT("Sale in inspector failed ") + Why);
					}
					++Orders;
					Selling.Invalidate();
					return false;
				}
				for (const auto& Entry : Economy.Party().Records)
				{
					if (!Entry.IsDeployed() || Economy.Protected(Entry.Id))
					{
						continue;
					}
					Selling = Entry.Id;
					if (!Gesture.Press(EGPlay::Cell(*World, Entry.Cell), Why))
					{
						return Fail(Why);
					}
					return false;
				}
				if (Economy.Party().Count(EEGLocation::Board) != 1)
				{
					return Fail(TEXT("Failure scenario must leave exactly one starter"));
				}
			}
			const int32 SaveForStory = bVerifyRetry && !bRetried && Stage == UEGRunDataAsset::StageCount - 1
				? Director->Run()->HandLimit + 1 - Director->Run()->CardPool.Num() : 0;
			auto Order = bStressRestore ? TOptional<FEGOrder>() : NextPurchase(Economy, SaveForStory);
			const bool bShop = Order && (Order->Action == EEGOrder::Buy || Order->Action == EEGOrder::Refresh);
			if (Drawer && !Cast<UEGShopDrawer>(Drawer))
			{
				return Fail(TEXT("Unexpected game menu on the board"));
			}
			if (bShop && !Drawer)
			{
				if (!EGPlay::Click(Game, TEXT("OpenShop"), Why))
				{
					return Fail(Why);
				}
				return false;
			}
			if (!bShop && Drawer)
			{
				if (!EGPlay::Click(Drawer, TEXT("CloseShop"), Why))
				{
					return Fail(Why);
				}
				return false;
			}
			if (Order)
			{
				if (Orders >= 110)
				{
					return Fail(TEXT("Shop policy made no progress"));
				}
				Issued = *Order;
				if (bShop)
				{
					const bool bAccepted = Order->Action == EEGOrder::Buy
											   ? EGPlay::Click(EGPlay::Offer(Drawer, Order->Slot), Why)
											   : EGPlay::Click(Drawer, TEXT("Reroll"), Why);
					if (!bAccepted)
					{
						return Fail(Why);
					}
					Action = EInputStep::Observe;
				}
				else
				{
					auto* Card = EGPlay::HandCard(Game, Order->Unit);
					if (!Gesture.Begin(Card, Why))
					{
						return Fail(Why);
					}
					Address = Order->Cell;
					if (Order->Action == EEGOrder::Merge)
					{
						const auto* Partner = Economy.Party().Find(Order->Target);
						if (!Partner)
						{
							return Fail(TEXT("Missing merge target"));
						}
						Address = Partner->Cell;
					}
					Action = EInputStep::Move;
				}
				return false;
			}
			for (const auto* Unit : Economy.BoardUnits())
			{
				auto* Rig = Unit->FindComponentByClass<UEGAvatarComponent>();
				if (!Rig || !Rig->Ready())
				{
					return Fail(TEXT("Deployed piece has no live presentation"));
				}
			}
			if (Previewed != Stage)
			{
				Capture(FString::Printf(TEXT("%sPreparation%d"), bRetried ? TEXT("Retry") : TEXT(""), Stage));
				Previewed = Stage;
				return false;
			}
			if (SaveForStory > 0 && Economy.Party().HandCount() != SaveForStory)
			{
				return Fail(TEXT("Insufficient paid cards for the Story overflow check"));
			}
			if (bStressRestore)
			{
				const auto* Hand = UI->Model<UEGHandViewModel>();
				auto Plan = Economy.Snapshot();
				if (!Hand || Hand->Warning.IsEmpty() || !UEGEconomySubsystem::PlanOverflow(*Director->Run(), Plan) ||
					Plan.Party.HandCount() != Director->Run()->HandLimit ||
					Hand->Refund() != Plan.Wallet.Gold - Economy.Wallet().Gold)
				{
					return Fail(TEXT("Displayed overflow refund does not match the sale plan"));
				}
				ExpectedWallet = Plan.Wallet.Gold;
				for (const auto& R : Plan.Party.Records)
				{
					if (!R.IsDeployed()) ExpectedHand.Add(R.Id);
				}
			}
			FString Roster;
			for (const auto& R : Economy.Party().Records)
			{
				if (R.IsDeployed())
				{
					Roster += FString::Printf(TEXT(" %s-%d@%d,%d"), *R.Hero()->StatRowHandle.RowName.ToString(),
											  R.Level, R.Cell.X, R.Cell.Y);
				}
			}
			Log(FString::Printf(TEXT("stage=%d gold=%d legal_orders=%d board=%s"), Stage, Economy.Wallet().Gold, Orders,
								*Roster));
			UE_LOG(LogTemp, Display, TEXT("EG requested combat stage=%d"), Stage);
			if (!EGPlay::Click(Game, TEXT("BeginCombat"), Why) ||
				(Director->Phase() != EEGRunPhase::Combat && !Director->IsCombatQueued()))
			{
				return Fail(TEXT("BeginCombat button rejected ") + Why);
			}
			++Started;
			return false;
		}
		if (Phase == EEGRunPhase::Combat)
		{
			if (bVerifyRetry && !bRetried && Stage == UEGRunDataAsset::StageCount && !bOverflowChecked)
			{
				const auto& Party = Economy.Party();
				if (ExpectedHand.Num() != Director->Run()->HandLimit || Party.HandCount() != ExpectedHand.Num() ||
					Economy.Wallet().Gold != ExpectedWallet || ExpectedHand.ContainsByPredicate([&Party](FGuid Id)
					{
						const auto* Unit = Party.Find(Id);
						return !Unit || Unit->IsDeployed();
					}))
				{
					return Fail(TEXT("Combat start changed the expected overflow sale, hand identities or refund"));
				}
				Log(FString::Printf(TEXT("OVERFLOW=checked hand=%d gold=%d"), Party.HandCount(), ExpectedWallet));
				bOverflowChecked = true;
			}
			if (View->HasPendingEffects() || !View->WarmSystemCount() || (Stage >= 2 && View->WarmSignetCount() != 20))
			{
				return Fail(TEXT("Combat entered with Niagara work pending or incomplete signet list"));
			}
			if (Game && Age > .3)
			{
				const auto* Meters = Cast<UDynamicEntryBox>(Game->GetWidgetFromName(TEXT("Vitals")));
				const auto* Hits = Cast<UDynamicEntryBox>(Game->GetWidgetFromName(TEXT("FloatingNumbers")));
				if (!Meters || !Hits)
				{
					return Fail(TEXT("Combat HUD missing meter layers"));
				}
				if (Shots && Stage == 7)
				{
					const auto* Model = UI->Model<UEGCombatFeedbackViewModel>();
					if (!Model) return Fail(TEXT("Number layout requires the combat view model"));
					const auto* BossPanel = Game->GetWidgetFromName(TEXT("Boss"));
					if (!BossPanel) return Fail(TEXT("No live boss readout"));
					Shots->MeasureLabels(*Hits, *Model, *BossPanel);
				}
				const auto Visible = [](UUserWidget* Item)
				{ return Item && Item->IsVisible() && Item->GetCachedGeometry().GetLocalSize().X > 0.; };
				bGauges |= Meters->GetAllEntries().ContainsByPredicate(Visible);
				bFloating |= Hits->GetAllEntries().ContainsByPredicate(Visible);
				if ((Stage == 1 || Stage == 7) && Age > 1.2)
					TextureSeries(Stage == 1 ? TEXT("Combat") : TEXT("Boss"));
				if (Shots && Stage == 7 && Age > 3.25)
					TextureSeries(TEXT("DuelFront"));
				if (Age > 2. && !Hits->GetAllEntries().IsEmpty())
				{
					Capture(Stage == 7 ? FString(TEXT("Boss")) : FString::Printf(TEXT("Battle%d"), Stage));
				}
			}
			if (Age > .2)
			{
				for (AEGChessUnit* Unit : Battle->Units())
				{
					auto* Rig = Unit->FindComponentByClass<UEGAvatarComponent>();
					if (!Rig || !Rig->Ready())
					{
						return Fail(FString::Printf(TEXT("Combatant without AnimGraph: %s"),
													*GetNameSafe(Unit->Spec().Definition)));
					}
				}
			}
			return false;
		}
		if (Phase == EEGRunPhase::Finished)
		{
			if (Age < .8)
			{
				return false;
			}
			if (!Cast<UEGRunResult>(Window) || Game || !bGauges || !bFloating)
			{
				return Fail(FString::Printf(TEXT("Missing result or combat widgets: end=%s bars=%d values=%d"),
											*GetNameSafe(Window), bGauges, bFloating));
			}
			if (bVerifyRetry && !bRetried)
			{
				if (Stage != UEGRunDataAsset::StageCount || Director->Won() || !Director->CanRetryFinal() ||
					Window->Id() != TEXT("FailureModal") || !bSawGifts || !bOverflowChecked)
				{
					return Fail(TEXT("Expected the final failure screen with an eligible checkpoint"));
				}
				if (!bCapturedFailure)
				{
					Capture(TEXT("FinalDefeat"));
					bCapturedFailure = true;
					return false;
				}
				if (!Ready() || FScreenshotRequest::IsScreenshotRequested())
				{
					return false;
				}
				if (!EGPlay::Click(Window, TEXT("Retry"), Why) || Director->Phase() != EEGRunPhase::Reward)
				{
					return Fail(TEXT("Retry did not reopen the route selection ") + Why);
				}
				const auto Restored = Economy.Snapshot();
				if (Director->RunId() != FirstRun || Director->Stage() != Checkpoint.Stage ||
					Director->Corruption() != Checkpoint.Corruption ||
					Director->Results().Num() != Checkpoint.History.Num() ||
					!FEGInventory::StaticStruct()->CompareScriptStruct(&Checkpoint.Inventory, &Restored, 0) ||
					!FEGStigmataSnapshot::StaticStruct()->CompareScriptStruct(&Checkpoint.Stigmata, &Rewards.Read(),
																			  0) ||
					!Rewards.Offer().bRoutes || Rewards.Offer().Revision <= RouteRevision)
				{
					return Fail(TEXT("Retry leaked the previous attempt's party, economy, route, receipts or offer"));
				}
				for (int32 I = 0; I < Checkpoint.History.Num(); ++I)
				{
					if (Director->Results()[I].RoundId != Checkpoint.History[I].RoundId)
					{
						return Fail(TEXT("Changed pre-checkpoint round identity"));
					}
				}
				Log(TEXT("RETRY=checked stage=6 restored_inventory_rewards_receipts"));
				Recorded = Started = Checkpoint.Stage;
				ChoicePicture = Previewed = 0;
				bRetried = true;
				return false;
			}
			if (!bCapturedVictory)
			{
				Capture(Director->Won() ? TEXT("Victory") : TEXT("Defeat"));
				bCapturedVictory = true;
				return false;
			}
			if (FScreenshotRequest::IsScreenshotRequested())
			{
				return false;
			}
			Log(FString::Printf(TEXT("cues=%d requests=%d playing=%d commits=%d hits=%d"), Outputs->CueCount,
								Outputs->AudioCount, Outputs->ActiveSounds, Outputs->Releases, Outputs->Damage));
			if (bVerifyRetry && !bRetried)
			{
				return Fail(TEXT("The retry contract did not execute"));
			}
			if (!Director->Won())
			{
				return Fail(FString::Printf(TEXT("Natural defeat at stage %d"), Stage));
			}
			if (View->MoviesOpened() > Movie.Resumed || (Movie.Resumed && !View->MoviesOpened()) ||
				View->MoviesStarted() != Movie.Resumed || View->MoviesCompleted() != Movie.Completed)
			{
				return Fail(TEXT("Unexpected decoder or incomplete transformation before direct result"));
			}
			if (Movie.bCheckSkip && (Movie.Resumed < 3 || Movie.Completed != Movie.Resumed - 1 || View->MoviesOpened() != 2))
			{
				return Fail(TEXT("Skipped replay did not close and reopen for the next transformation"));
			}
			if (Route == TEXT("OriginFlower") && !Movie.Completed)
			{
				return Fail(TEXT("The solo route did not perform its transformation"));
			}
			if (Recorded != 7 || Started != 7 || !bDirectResult ||
				Rewards.Read().Route != Route || Outputs->CueCount == 0 || Outputs->Releases == 0 ||
				Outputs->Damage == 0 || Outputs->AudioCount == 0 ||
				(World->AllowAudioPlayback() && Outputs->ActiveSounds == 0))
			{
				return Fail(TEXT("Incomplete seven-stage, direct result, cue or audio evidence"));
			}
			Log(FString::Printf(TEXT("OUTCOME=natural_victory stage=7 route=%s"), *Route.ToString()));
			if (FParse::Param(FCommandLine::Get(), TEXT("EGTraceReturn")))
			{
				FTraceAuxiliary::FOptions TraceOptions;
				TraceOptions.bExcludeTail = true;
				if (Folder.IsEmpty() || FTraceAuxiliary::IsConnected() ||
					!FTraceAuxiliary::Start(FTraceAuxiliary::EConnectionType::File, *(Folder / TEXT("Pause.utrace")),
										   TEXT("cpu,frame,bookmark,gpu,loadtime"), &TraceOptions))
					return Fail(TEXT("Could not capture restart trace"));
				bTraceOwned = true;
			}
			bRestart = true;
			Log(FString::Printf(TEXT("INPUT=checked orders=%d merges=%d meters=%d hits=%d"), Orders, Merges, bGauges,
								bFloating));
			if (!EGPlay::Click(Window, TEXT("NewRun"), Why))
			{
				return Fail(TEXT("Restart rejected ") + Why);
			}
		}
		return false;
	}
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGCheckpointPIE, "ElyGambit.Integration.FullFlow.Retry",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FEGCheckpointPIE::RunTest(const FString&)
{
	if (!GEditor || !GUnrealEd || GEditor->PlayWorld || !FApp::CanEverRender())
	{
		AddError(TEXT("A graphical editor and idle PIE are required"));
		return false;
	}
	ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(EGGameData::BoardMapName().ToString()));
	ADD_LATENT_AUTOMATION_COMMAND(FEGStartInWindow());
	ADD_LATENT_AUTOMATION_COMMAND(FEGObserveCampaign(this, true));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGFullCampaignPIE, "ElyGambit.Integration.FullFlow.Natural",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGFullCampaignPIE::RunTest(const FString&)
{
	if (!GEditor || !GUnrealEd || GEditor->PlayWorld || !FApp::CanEverRender())
	{
		AddError(TEXT("This integration contract requires an idle graphical editor"));
		return false;
	}
	FString Entry;
	if (!GConfig->GetString(TEXT("/Script/EngineSettings.GameMapsSettings"), TEXT("GameDefaultMap"), Entry,
							GEngineIni) ||
		!TestEqual(TEXT("Configured menu matches the primary catalog"), Entry, EGGameData::BoardMapName().ToString()))
	{
		return false;
	}
	ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(Entry));
	ADD_LATENT_AUTOMATION_COMMAND(FEGStartInWindow());
	ADD_LATENT_AUTOMATION_COMMAND(FEGObserveCampaign(this));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}
#endif
