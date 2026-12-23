#if WITH_DEV_AUTOMATION_TESTS
#include "EGUIPlay.h"
#include "Board/EGBoardNavigationSubsystem.h"
#include "Components/DynamicEntryBox.h"
#include "Engine/GameInstance.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "EGSignetSamples.h"
#include "Presentation/EGAudioSubsystem.h"
#include "Presentation/EGCombatCue.h"
#include "EGStigmataDataAsset.h"
#include "EGAbilitySet.h"
#include "Board/EGChessBoard.h"
#include "Components/Image.h"
#include "EGGameConfigDataAsset.h"
#include "EGViewportProjection.h"
#include "EGGameplayTags.h"
#include "Combat/EGBattleSubsystem.h"
#include "Game/EGChessPlayerController.h"
#include "Layout/EGRootLayoutWidget.h"
#include "Layout/EGViewModelSubsystem.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Presentation/EGPresentationWorldSubsystem.h"
#include "Run/EGRunDirectorSubsystem.h"
#include "Run/EGStigmataSubsystem.h"
#include "Screens/EGBoardScreens.h"
#include "Screens/EGRewardScreens.h"

namespace
{
	class FEtchingSequence final : public IAutomationLatentCommand
	{
	public:
		explicit FEtchingSequence(FAutomationTestBase* Owner) : Test(Owner) {}
		virtual ~FEtchingSequence() override
		{
			Gesture.Cancel();
			if (Audio.IsValid()) Audio->OnStarted.Remove(SoundHandle);
			if (FX.IsValid()) FX->OnSpawn.Remove(PrintHandle);
			if (bCursor && FSlateApplication::IsInitialized()) FSlateApplication::Get().SetCursorPos(OldCursor);
		}

		virtual bool Update() override
		{
			const bool bSaved = Captures.Pump(State != Open);
			const double Now = FPlatformTime::Seconds();
			if (Now - Start > 390. || Now - Since > 135.) return Fail(TEXT("Timeout"));
			auto* W = GEditor ? GEditor->PlayWorld.Get() : nullptr;
			if (!W || !W->HasBegunPlay() || W->bIsTearingDown || GFrameCounter < Ready || Now < Since ||
				FScreenshotRequest::IsScreenshotRequested()) return false;
			auto* UI = W->GetSubsystem<UEGViewModelSubsystem>();
			auto* Root = UI->Layout();
			auto* View = W->GetSubsystem<UEGPresentationWorldSubsystem>();
			if (!Root || !View || !UI->Player() || !W->GetSubsystem<UEGBoardNavigationSubsystem>()->Board()) return false;
			auto& Flow = UI->Director();
			const auto& Service = UI->Stigmata();
			const auto& Offer = Service.Offer();
			auto* Model = UI->Model<UEGStigmataViewModel>();
			auto* HUD = Cast<UEGBoardHUD>(Root->Active(EGTags::UILayerGame));
			auto* Window = Root->Active(EGTags::UILayerModal);
			auto* Menu = Root->Active(EGTags::UILayerGameMenu);
			auto* Page = Cast<UEGRewardChoice>(Window);
			auto* Card = Find<UEGSignetCard>(Page, TEXT("Options"));
			const bool bExtra = Choice == TEXT("LastBanquet") || Choice == TEXT("Unity") ||
								Choice == TEXT("Kindred") || Choice == TEXT("OriginFlower");
			const bool bClick = Choice == TEXT("Reverie") || Choice == TEXT("Story");
			const bool bBoard = HUD && HUD->GetCachedGeometry().GetLocalSize().X && Flow.CanEditBoard() && !Window &&
				!Root->Active(EGTags::UILayerOverlay);
			FString Why;
			const double T = Now - Since;
			auto Next = [&](EStage To, double Delay = 0.)
			{
				State = To;
				if (State != Shimmer) Progress = 0.;
				Since = Now + Delay;
				Index = 0;
				Ready = GFrameCounter + 1;
				return false;
			};
			if (State >= Hover && State <= Shimmer && (!Card || Offer.Revision != Revision || Model->Revision() != Revision ||
				Service.Owns(Choice) || Flow.Phase()!=EEGRunPhase::Reward)) return Fail(TEXT("Choice expired early"));
			switch (State)
			{
				case Title:
					if (!UI->IsAtTitle() || !Menu || !Menu->GetCachedGeometry().GetLocalSize().X) return false;
					if (!EGPlay::Click(Menu, TEXT("OpeningStart"), Why)) return Fail(Why);
					return Next(Open);
				case Open:
				{
					if (!bSaved || !bBoard || View->HasPendingEffects()) return false;
					if (!bCursor)
					{
						OldCursor = FSlateApplication::Get().GetCursorPos();
						bCursor = true;
						if (!Observe(*W)) return Fail(TEXT("Missing sound or cue observer"));
						Targets = Flow.Run()->RewardIds(false);
						Targets.Append(Flow.Run()->RewardIds(true));
						if (Targets.Num()!=20) return Fail(TEXT("Expected 20 unique rewards"));
					}
					if (!Targets.IsValidIndex(Ordinal))
					{
						if (!bSaved) return false;
						if (Samples != 20 || !bPigments) return Fail(TEXT("Simulated color did not match all twenty imprints"));
						Test->AddInfo(FString::Printf(TEXT("ETCHINGS=checked count=%d held=%d buttons=%d released=%d captures=%d"),
							Ordinal, Held, Confirmed, Released, Count));
						return true;
					}
					Choice = Targets[Ordinal];
					Park(116.);
					if (!Flow.OfferForReviewPIE(Choice)) return Fail(TEXT("Offer fixture"));
					const auto* Data = Flow.Run()->Reward(Choice);
					const auto* Set = Data ? Data->GrantedAbilitySet.Get() : nullptr;
					Expected = Set ? Set->Cues.FindRef(TEXT("Trigger")) : FGameplayTag();
					if (!Expected.IsValid()) return Fail(TEXT("No production trigger"));
					if (Offer.Revision <= Revision || Service.Owns(Choice) || Offer.Ids.Num() != 3 || !Offer.Ids.Contains(Choice))
						return Fail(TEXT("Invalid weighted draw"));
					Revision = Offer.Revision;
					return Next(Idle,.22);
				}
				case Idle:
					if (!Card || !Card->GetCachedGeometry().GetLocalSize().X || View->HasPendingEffects()) return false;
					if (Model->bCanConfirm || !Model->Selected.IsNone() || Card->IsHovered())
						return Fail(TEXT("Unexpected focus or confirmation before selection"));
					if (bExtra && !Series(TEXT("Idle"), T, .04, .16, .31, .45, .57)) return false;
					if (!Ordinal)
					{
						if (!Gesture.Begin(Card, Why)) return Fail(Why);
						return Next(Abort,.31);
					}
					Point(EGViewportProjection::WidgetScreenPosition(Card, {.45,.5}));
					return Next(Hover);
				case Abort:
					if (!Gesture.Move(EGViewportProjection::WidgetScreenPosition(Card, {.5,-.08}), Why)) return Fail(Why);
					return Next(Outside,.75);
				case Outside:
					if (Card->IsHovered() || !Fill(*Card,0.,0.)) return Fail(TEXT("Holding outside did not cancel"));
					if (!Gesture.Release(Why)) return Fail(Why);
					return Next(Cancelled,.72);
				case Cancelled:
					if (!Card || Offer.Revision != Revision || !Model->Selected.IsNone() || Model->bCanConfirm ||
						!Fill(*Card, 0.f, 0.f) || Service.Owns(Choice)) return Fail(TEXT("Hold cancellation"));
					Point(EGViewportProjection::WidgetScreenPosition(Card, {.5,.5}));
					return Next(Hover);
				case Hover:
					if (!Model->Selected.IsNone()) return Fail(TEXT("Hover committed choice"));
					// A native cursor restoration on mouse-up can arrive a Slate tick later.
					// Keep the test pointer aimed at the moving button, and require a real hit.
					if (!Card->IsHovered() && Index == 0 && T < .30)
					{
						Point(EGViewportProjection::WidgetScreenPosition(Card, {.44 + T*.05,.5}));
						return false;
					}
					if (!Card->IsHovered()) return Fail(TEXT("Cursor did not hover the card"));
					if (bExtra && !Series(TEXT("Hover"),T,.035,.088,.15,.26,.44)) return false;
					if (!bExtra && T < .09) return false;
					if (!EGPlay::Click(Card, Why)) return Fail(Why);
					Park(132.);
					return Next(Selected);
				case Selected:
					if (Model->Selected != Choice || !Model->bCanConfirm || Service.Owns(Choice)) return Fail(TEXT("Click selecting"));
					if (T < .045) return false;
					if (!EGPlay::ClearEngraving(*Card,false,Why)) return Fail(Why);
					if (!Series(TEXT("Selected"),T,.045,.115,.22,.34,.49)) return false;
					if (bClick)
					{
						if (!EGPlay::Click(Page,TEXT("ConfirmChoice"),Why)) return Fail(Why);
						++Confirmed;
						return Next(Board);
					}
					if (!Gesture.Begin(Card,Why)) return Fail(Why);
					Prior = -.01;
					return Next(Charging);
				case Charging:
					if (T >= .85 && Index < 5) return Fail(TEXT("Too few hold samples"));
					if (T > .082 && !EGPlay::ClearEngraving(*Card,true,Why)) return Fail(Why);
					if (Index < 5)
					{
						if (!Fill(*Card,0.,1.)) return Fail(TEXT("Missing sweep"));
						const int32 Before = Index;
						Series(TEXT("Hold"),T,.092,.231,.384,.56,.726);
						if (Before != Index)
						{
							if (!Fill(*Card,FMath::Max(Prior + .006, T/.85 - .12), FMath::Min(1.,T/.85 + .055)))
								return Fail(TEXT("Nonmonotone/incorrect hold sweep"));
							Prior = Progress;
						}
						return false;
					}
					HeldAt = Since;
					return Next(Shimmer);
				case Shimmer:
				{
					const double Age = Now - HeldAt;
					if (Age < .862 || !Fill(*Card,1.f,1.f)) return false;
					if (!EGPlay::ClearEngraving(*Card, true, Why)) return Fail(Why);
					if (Model->Selected != Choice || Service.Owns(Choice) || Model->bCanConfirm)
						return Fail(TEXT("Confirm not gated during the gold flash"));
					if (Gesture.Active() && Age > .905)
					{
						if (!Gesture.Release(Why)) return Fail(Why);
						++Released;
					}
					if (bExtra)
					{
						// The reward may commit before the tick following the last capture request.
						Series(TEXT("Flash"),Age,.87,.905,.944,.987,1.032);
						if (Index != 5) return false;
					}
					if (Gesture.Active()) return false;
					++Held;
					return Next(Board);
				}
				case Board:
					if (!bBoard) return false;
					if (!Service.Owns(Choice) || !Offer.Ids.IsEmpty()) return Fail(TEXT("Claim not committed"));
					if (!bClick && (Now-HeldAt < 1.06 || Now-HeldAt > 1.32))
						return Fail(FString::Printf(TEXT("Incorrect hold duration %.4f s at frame %llu"), Now - HeldAt, GFrameCounter));
					if (Flow.Choose(Choice,Revision)) return Fail(TEXT("Duplicate claim succeeded"));
					UE_LOG(LogTemp, Display, TEXT("EG claim id=%s revision=%lld held=%.4f stage=%d"),
						   *Choice.ToString(), Revision, bClick ? 0. : Now - HeldAt, Flow.Stage());
					bChecked = false;
					return Next(Imprint);
				case Imprint:
				{
					auto* Shortcut = Find<UEGSignetShortcut>(HUD,TEXT("SignetIcons"));
					auto* Glow = Shortcut ? Shortcut->GetWidgetFromName(TEXT("Imprint")) : nullptr;
					if (!bBoard || !Glow || !Service.Owns(Choice) || !Glow->IsVisible()) return Fail(TEXT("Missing new shortcut"));
					if (T > .16 && T < .42 && (Landings != Ordinal+1 || Prints != Ordinal+1 ||
						LastEffect != Expected || !Impression.IsValid() || !Impression->IsActive() ||
						Impression->GetAttachParent() || !CorrectPrint(*W)))
						return Fail(FString::Printf(TEXT("Expected one world seal %s and one impact. Got %s count=%d sounds=%d"),
							*Expected.ToString(), *LastEffect.ToString(), Prints, Landings));
					if (!bChecked && T >= .21)
					{
						if (!Impression.IsValid() || Impression->GetAsset()->GetEmitterHandles().Num() != 3)
							return Fail(TEXT("Missing impression layer"));
						bPigments &= EGSignetSamples::Inspect(*Impression.Get(), Choice.ToString(), MakeArrayView(&LastInk, 1));
						bChecked = true;
						++Samples;
					}
					if (T > .16 && T < .42 && Glow->GetRenderOpacity() < .21f) return Fail(TEXT("Missing imprint pulse"));
					if (!Series(TEXT("Imprint"),T,.045,.16,.315,.525,.757)) return false;
					if (T < .91) return false;
					if ((Impression.IsValid() && Impression->IsActive()) || Landings != Ordinal+1 ||
						Prints != Ordinal+1 || Confirmations != Ordinal+1)
						return Fail(FString::Printf(TEXT("Playback did not finish or audio repeated. Seals=%d confirm=%d landed=%d"),
							Prints, Confirmations, Landings));
					UE_LOG(LogTemp, Display, TEXT("EG impression id=%s n=%d cue=%s stamp=%.4f audio=%d confirm=%d"),
						*Choice.ToString(), Prints, *LastEffect.ToString(), LastInk.A, Landings, Confirmations);
					if (Glow->GetRenderOpacity() > .001f) return Fail(TEXT("Icon glow persisted"));
					++Ordinal;
					return Next(Open);
				}
			}
			return false;
		}
	private:
		bool Observe(UWorld& World)
		{
			FX = World.GetSubsystem<UEGCueWorldSubsystem>();
			Audio = World.GetGameInstance()->GetSubsystem<UEGAudioSubsystem>();
			if (!FX.IsValid() || !Audio.IsValid()) return false;
			PrintHandle = FX->OnSpawn.AddLambda([this](FGameplayTag Tag, UNiagaraComponent* Instance, const USceneComponent*, FName)
			{
				if (Instance && Instance->GetAsset() && Instance->GetAsset()->GetFName()==TEXT("NS_Engraving_Gild"))
				{
					++Prints;
					Impression = Instance;
					LastEffect = Tag;
					LastInk = EGSignetSamples::ReadPin(*Instance);
				}
			});
			SoundHandle = Audio->OnStarted.AddLambda([this](FName Bank, USoundBase* Clip, EEGAudioBus)
			{
				if (Clip && Bank==TEXT("StigmaLand")) ++Landings;
				if (Clip && Bank==TEXT("StigmaConfirm")) ++Confirmations;
			});
			return true;
		}
		bool CorrectPrint(UWorld& World) const
		{
			const auto* Grid = World.GetSubsystem<UEGBoardNavigationSubsystem>()->Board();
			return Grid && LastInk.A > 0.f && LastInk.A <= 1.f &&
				Impression->GetComponentLocation().Equals(FMath::Lerp(Grid->CellToWorld({3,3}), Grid->CellToWorld({3,4}), .72) + FVector(0.,0.,14.), 1.);
		}
		TWeakObjectPtr<UEGAudioSubsystem> Audio;
		TWeakObjectPtr<UEGCueWorldSubsystem> FX;
		TWeakObjectPtr<UNiagaraComponent> Impression;
		FGameplayTag Expected, LastEffect;
		FLinearColor LastInk = FLinearColor::Transparent;
		FDelegateHandle SoundHandle, PrintHandle;
		int32 Prints=0, Landings=0, Confirmations=0;

		template<class T> T* Find(UUserWidget* Owner, FName List) const
		{
			const auto* Box = Owner ? Cast<UDynamicEntryBox>(Owner->GetWidgetFromName(List)) : nullptr;
			if (Box) for (auto* Option : Box->GetAllEntries())
				if (auto* Card = Cast<T>(Option); Card && Card->Key()==Choice) return Card;
			return nullptr;
		}
		void Point(FVector2D P)
		{
			auto& App = FSlateApplication::Get();
			const auto Prev = App.GetCursorPos();
			App.SetCursorPos(P);
			App.ProcessMouseMoveEvent(FPointerEvent(0,P,Prev,TSet<FKey>{},EKeys::Invalid,0,FModifierKeysState()),false);
		}
		void Park(double X)
		{
			Point(EGViewportProjection::WidgetScreenPosition(GEditor->PlayWorld->GetSubsystem<UEGViewModelSubsystem>()->Layout(), {X/1920.,.04}));
		}
		bool Fill(UEGSignetCard& Card, double Min, double Max)
		{
			const auto* Ring = Cast<UImage>(Card.GetWidgetFromName(TEXT("HoldProgress")));
			auto* M = Ring ? Cast<UMaterialInstanceDynamic>(Ring->GetBrush().GetResourceObject()) : nullptr;
			if (!M) return false;
			Progress = M->K2_GetScalarParameterValue(TEXT("Progress"));
			return Progress >= Min && Progress <= Max;
		}
		bool Series(const TCHAR* Label, double Age, double A, double B, double C, double D, double E)
		{
			const double Times[] = {A,B,C,D,E};
			if (Index == UE_ARRAY_COUNT(Times)) return true;
			if (Age < Times[Index]) return false;
			const FString Id = FString::Printf(TEXT("%s_%s_%02d"), Label, *Choice.ToString(), ++Index);
			UE_LOG(LogTemp, Display, TEXT("EG inscription shot=%s t=%.5f stage=%d progress=%.4f"),*Id,Age,int32(State),Progress);
			Captures.CaptureNext(Id);
			++Count;
			return false;
		}
		bool Fail(const FString& Why)
		{
			Gesture.Cancel();
			EGPlay::Picture(TEXT("Failure"));
			Test->AddError(FString::Printf(TEXT("Inscription step %d %s frame %d: %s"), State,*Choice.ToString(),Index,*Why));
			return true;
		}

		enum EStage {Title,Open,Idle,Abort,Outside,Cancelled,Hover,Selected,Charging,Shimmer,Board,Imprint} State=Title;
		FAutomationTestBase* Test;
		double Start=FPlatformTime::Seconds(), Since=Start, HeldAt=0., Progress=0., Prior=0.;
		int64 Revision=0;
		uint64 Ready=0;
		int32 Index=0, Ordinal=0, Count=0, Held=0, Released=0, Confirmed=0;
		bool bCursor=false;
		bool bChecked=false, bPigments=true;
		int32 Samples=0;
		FVector2D OldCursor=FVector2D::ZeroVector;
		EGPlay::FGesture Gesture;
		EGPlay::FWindowCaptures Captures;
		TArray<FName> Targets;
		FName Choice;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGEtchingsPIE, "ElyGambit.Integration.FullFlow.Etchings",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FEGEtchingsPIE::RunTest(const FString&)
{
	if (!GEditor || !GUnrealEd || GEditor->PlayWorld || !FApp::CanEverRender()) return false;
	ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(EGGameData::BoardMapName().ToString()));
	ADD_LATENT_AUTOMATION_COMMAND(FEGStartInWindow());
	ADD_LATENT_AUTOMATION_COMMAND(FEtchingSequence(this));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}
#endif
