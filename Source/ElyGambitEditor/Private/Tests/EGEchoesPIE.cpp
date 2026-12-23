#if WITH_DEV_AUTOMATION_TESTS
#include "EGUIPlay.h"
#include "EGSignetSamples.h"
#include "Tests/EGAbilityFixture.h"
#include "Board/EGChessBoard.h"
#include "Engine/GameInstance.h"
#include "EGAbilitySet.h"
#include "EGGameplayTags.h"
#include "EGStigmataDataAsset.h"
#include "Game/EGChessPlayerController.h"
#include "Layout/EGRootLayoutWidget.h"
#include "Layout/EGViewModelSubsystem.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Presentation/EGCombatCue.h"
#include "Presentation/EGPresentationWorldSubsystem.h"
#include "Screens/EGBoardScreens.h"

namespace
{
	// Real passive grants for the stateful signs and the sixth-hit proc.
	// The other thirteen motifs have a separate visual-only cue gallery.
	class FEchoesSequence final : public IAutomationLatentCommand
	{
	public:
		explicit FEchoesSequence(FAutomationTestBase* Owner) : Test(Owner) {}
		virtual ~FEchoesSequence() override
		{
			if (FX.IsValid()) FX->OnSpawn.Remove(Listener);
		}

		virtual bool Update() override
		{
			// No disk I/O or image compression in the timed battle. Permit encoding
			// only once the normal settlement has already returned to preparation.
			const bool bSaved = Captures.Pump(!bEncode);
			auto* W = GEditor ? GEditor->PlayWorld.Get() : nullptr;
			if (FPlatformTime::Seconds() - Start > 275.) return Fail(TEXT("Timeout"));
			if (!W || !W->HasBegunPlay() || W->bIsTearingDown || Frames > GFrameCounter ||
				FScreenshotRequest::IsScreenshotRequested()) return false;
			auto* UI = W->GetSubsystem<UEGViewModelSubsystem>();
			auto* Root = UI->Layout();
			auto* View = W->GetSubsystem<UEGPresentationWorldSubsystem>();
			auto* Nav = W->GetSubsystem<UEGBoardNavigationSubsystem>();
			if (!Root || !View || !UI->Player() || !Nav->Board()) return false;
			auto& Flow = UI->Director();
			auto& E = UI->Economy();
			auto& Fight = UI->Battle();
			auto* HUD = Cast<UEGBoardHUD>(Root->Active(EGTags::UILayerGame));
			auto* Menu = Root->Active(EGTags::UILayerGameMenu);
			const double Now = W->GetTimeSeconds();
			InspectParticles(Now);
			if (Now < Since) return false;
			auto* Lead = E.Unit(Vessel);
			auto* Caster = E.Unit(Author);
			auto* Foe = Mark.Get();
			const double T = Now - Since;
			if (Step >= Guard && Step < Harvest && (!Fight.Running() || !Lead || !Foe || !Caster || !Other.IsValid()))
				return Fail(TEXT("No live encounter"));
			if (Step >= Guard && Step < Retire && Flow.Phase()!=EEGRunPhase::Combat)
				return Fail(TEXT("Unexpected phase"));
			FString Why;
			auto Next = [&](EStage To, double Delay = 0.)
			{
				Step = To;
				Since = Now + Delay;
				Index = 0;
				Frames = GFrameCounter + 1;
				return false;
			};
			auto Hit = [](AEGChessUnit& From, AEGChessUnit& To, float Damage, bool bEvade = false)
			{
				FEGDamageRequest Request(EGTags::DamageTypeBasic, 0.f, Damage);
				Request.bIgnoreDefense = true;
				Request.bCanEvade = bEvade;
				Request.bAllowMana = false;
				return FEGCombatEffects::Damage(From, To, Request);
			};
			auto Present = [&](const TCHAR* Id, AEGChessUnit* Unit)
			{
				return Find(FString(TEXT("NS_Signet_")) + Id, Unit);
			};
			switch (Step)
			{
				case Title:
					if (!UI->IsAtTitle() || !Menu || !Menu->GetCachedGeometry().GetLocalSize().X) return false;
					if (!EGPlay::Click(Menu, TEXT("OpeningStart"), Why)) return Fail(Why);
					return Next(Prepare);
				case Prepare:
				{
					if (!HUD || !Flow.CanEditBoard() || Root->Active(EGTags::UILayerOverlay) ||
						!HUD->GetCachedGeometry().GetLocalSize().X || View->HasPendingEffects()) return false;
					if (!Flow.SeedReviewPIE({TEXT("Sakura"),TEXT("Aponia"),TEXT("Pardo")},
						{TEXT("DuskStreet"), TEXT("Setsuna"), TEXT("Wisdom"), TEXT("Helix"),
						TEXT("Infinity"), TEXT("Decimation"), TEXT("Discipline")})) return Fail(TEXT("Seed formation"));
					int32 Slot=0;
					const FIntPoint Spots[] = {{3,2},{1,2},{5,1}};
					if (E.Party().Records.Num()!=3) return Fail(TEXT("Unexpected lineup"));
					for (const auto& Cell : Spots)
					{
						const auto Id=E.Party().Records[Slot].Id;
						if (Slot==0) Vessel=Id;
						if (Slot==1) Author=Id;
						auto Order=E.NewOrder(EEGOrder::Deploy,Id);
						Order.Cell=Cell;
						if (E.Execute(Order)!=EEGOrderResult::Success) return Fail(TEXT("Deployment rejected"));
						++Slot;
					}
					FX=W->GetSubsystem<UEGCueWorldSubsystem>();
					Listener=FX->OnSpawn.AddLambda([this](FGameplayTag Tag, UNiagaraComponent* Comp, const USceneComponent*, FName)
					{
						if (!Comp || !Comp->GetAsset()) return;
						const FString Name=Comp->GetAsset()->GetName();
						if (!Name.StartsWith(TEXT("NS_Signet_")) && !Name.StartsWith(TEXT("NS_Engraving_"))) return;
						if (!Visuals.Contains(Name))
						{
							auto& Probe = Probes.Add(Name);
							Probe.Effect = Comp;
							Probe.StartTime = Comp->GetWorld()->GetTimeSeconds();
						}
						Visuals.FindOrAdd(Name).Add(Comp);
						UE_LOG(LogTemp,Display,TEXT("EG echo birth=%s tag=%s attached=%d"),
							*Name,*Tag.ToString(),Comp->GetAttachParent()!=nullptr);
					});
					return Next(StartRound,.44);
				}
				case StartRound:
				{
					if (View->HasPendingEffects()) return false;
					if (View->WarmSignetCount()!=20 || !Flow.BeginCombat() || !Fight.Running() ||
						!Flow.ExtendEffectReviewPIE()) return Fail(TEXT("Encounter or signet warmup"));
					const auto Targets=Fight.Team(EEGTeam::Enemies);
					if (Targets.Num()<2) return Fail(TEXT("Need two targets"));
					Mark=Targets[0];
					Other=Targets[1];
					for (AEGChessUnit* U : Fight.Units())
					{
						U->Brain()->Stop();
						if (U->Team()==EEGTeam::Enemies)
						{
							FEGCombatEffects::Apply(*U,*U,UGE_EGHealthBonus::StaticClass(),EGTags::StateMachineArmor,
								30000.f,UGameplayEffect::INFINITE_DURATION);
							FEGCombatEffects::Replenish(*U);
						}
					}
					return Next(Guard);
				}
				case Guard:
					if (!Present(TEXT("DuskStreet"),Lead) || !Present(TEXT("Decimation"),Lead) ||
						!Lead->GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateRewardShield))
						return Fail(TEXT("Missing opening film or frenzy"));
					if (!Series(TEXT("Proc_DuskStreet"),T,.042,.17,.32,.52,.86)) return false;
					if (!Hit(*Foe,*Lead,5.f,true).bEvaded) return Fail(TEXT("No evasion"));
					return Next(Dodge);
				case Dodge:
					if (!Present(TEXT("Setsuna"),Lead)) return Fail(TEXT("Evade visual did not follow"));
					if (!Series(TEXT("Proc_Setsuna"),T,.042,.104,.184,.285,.57)) return false;
					Shield=Lead->Attributes().GetShield();
					if (Shield<=1.f || Hit(*Foe,*Lead,Shield*.33f).Absorbed<=0.f) return Fail(TEXT("No shield impact"));
					return Next(Ripple);
				case Ripple:
					if (T>.05 && T<.21 && (!Power(Present(TEXT("DuskStreet"),Lead),.67f,.03f,.31f)))
						return Fail(TEXT("Shield parameter mismatch"));
					if (!Series(TEXT("Proc_Ripple"),T,.055,.14,.23,.315,.46)) return false;
					if (!Hit(*Foe,*Lead,Lead->Attributes().GetShield()+.33f*Lead->Attributes().GetMaxHealth()).bShieldBroken)
						return Fail(TEXT("Missing break"));
					return Next(Loss);
				case Loss:
					if (T<.055) return false;
					if (Present(TEXT("DuskStreet"),Lead) || !Power(Present(TEXT("Decimation"),Lead),.66f,.045f))
						return Fail(TEXT("Shield retained or frenzy did not brighten"));
					if (!Series(TEXT("Proc_Decimation"),T,.06,.17,.32,.49,.69)) return false;
					if (!Hit(*Lead,*Foe,23.f).Hit()) return Fail(TEXT("First chain hit"));
					return Next(One);
				case One:
					if (!Power(Present(TEXT("Discipline"),Foe),1.f/3.f,.005f)) return Fail(TEXT("First brand"));
					if (!Series(TEXT("Proc_Leech"),T,.046,.122,.198,.324,.484)) return false;
					if (!Hit(*Lead,*Foe,24.f).Hit()) return Fail(TEXT("Second chain hit"));
					return Next(Two,.22);
				case Two:
					if (!Power(Present(TEXT("Discipline"),Foe),2.f/3.f,.005f) || !Hit(*Lead,*Foe,25.f).Hit())
						return Fail(TEXT("Second brand"));
					return Next(Three);
				case Three:
					if (!Power(Present(TEXT("Discipline"),Foe),1.f,.005f)) return Fail(TEXT("Third brand"));
					if (!Series(TEXT("Proc_Discipline"),T,.06,.17,.31,.48,.62)) return false;
					if (!Hit(*Lead,*Other.Get(),25.f).Hit()) return Fail(TEXT("Switch hit"));
					return Next(Switch,.065);
				case Switch:
					if (Present(TEXT("Discipline"),Foe) || !Power(Present(TEXT("Discipline"),Other.Get()),1.f/3.f,.005f))
						return Fail(TEXT("Stale target"));
					if (!Series(TEXT("Proc_Switch"),T,.06,.19,.30,.51,.63)) return false;
					if (!Hit(*Lead,*Other.Get(),25.f).Hit() || !Hit(*Lead,*Other.Get(),25.f).Hit() ||
						Fight.RewardResults().FindRef(TEXT("Wisdom")).Triggers!=1)
						return Fail(TEXT("Sixth attack did not fire"));
					return Next(Lotus);
				case Lotus:
					if (T<.3 && !Find(TEXT("NS_Signet_Wisdom"))) return Fail(TEXT("Lotus not emitted"));
					if (!Series(TEXT("Proc_Wisdom"),T,.057,.176,.339,.51,.71)) return false;
					if (Present(TEXT("Setsuna"),Lead)) return Fail(TEXT("Evade haste did not expire"));
					return Next(Jade);
				case Jade:
					if (!Power(Present(TEXT("Infinity"),Lead),.125f,.005f)) return Fail(TEXT("First jade stack"));
					if (!Series(TEXT("Proc_Infinity"),T,.056,.26,.49,.83,1.15)) return false;
					if (!Nav->Relocate(*Lead,Nav->Board()->CellToWorld({3,1}))) return Fail(TEXT("Movement probe"));
					return Next(AfterMove,.15);
				case AfterMove:
				{
					auto* Trace=Present(TEXT("Infinity"),Lead);
					if (!Trace || FVector::Dist2D(Trace->GetComponentLocation(),Lead->GroundPosition())>1.)
						return Fail(TEXT("Floor trace detached on motion"));
					if (Fight.Elapsed()<8.12) return false;
					return Next(SecondStack);
				}
				case SecondStack:
				{
					auto* Trace=Present(TEXT("Infinity"),Lead);
					if (!Power(Trace,.25f,.005f) || !Series(TEXT("Proc_Stack"),T,.1,.296,.571,.716,.942))
					{
						if (Fight.Elapsed()>10.) return Fail(TEXT("Second stack"));
						return false;
					}
					if (!FEGAbilityFixture::Start(*Caster)) return Fail(TEXT("Ultimate activation"));
					return Next(CastSkill);
				}
				case CastSkill:
					if (T>9.) return Fail(TEXT("No satellite notification"));
					if (T<3.5 || !Present(TEXT("Helix"),Caster)) return false;
					return Next(Gears);
				case Gears:
				{
					const int32 N=Caster->GetAbilitySystemComponent()->GetTagCount(EGTags::StateRewardCharge);
					if (N!=3-Shots || !Power(Present(TEXT("Helix"),Caster),N/3.f,.005f)) return Fail(TEXT("Gear state"));
					const auto Label=FString::Printf(TEXT("Proc_Helix%d"),N);
					if (!Series(*Label,T,.069,.255,.43,.67,.91)) return false;
					if (!Hit(*Caster,*Foe,12.f).Hit()) return Fail(TEXT("Cannon discharge"));
					++Shots;
					return Next(Salvo);
				}
				case Salvo:
					if (T<.28 && !Find(TEXT("NS_Engraving_Salvo"))) return Fail(TEXT("No separate discharge"));
					if (Shots==1 && !Series(TEXT("Proc_Salvo"),T,.049,.121,.20,.28,.38)) return false;
					if (T<.51) return false;
					if (Shots<3) return Next(Gears);
					if (Present(TEXT("Helix"),Caster) || Fight.RewardResults().FindRef(TEXT("Helix")).Triggers!=3)
						return Fail(TEXT("Charge did not end"));
					return Next(Trigger);
				case Trigger:
				{
					if (!Names.IsValidIndex(Current))
					{
						// Kill the branded opponent. The brand belongs to its victim, the currency
						// burst belongs to the world, and the other combatants must remain active.
						MarkedEffect = Present(TEXT("Discipline"), Other.Get());
						const int32 Prior = Fight.PendingGold().FindRef(TEXT("DuskStreet"));
						if (!MarkedEffect.IsValid() || !Hit(*Lead,*Other.Get(),2.f*Other->Attributes().GetMaxHealth()).bLethal ||
							Fight.PendingGold().FindRef(TEXT("DuskStreet")) <= Prior ||
							!Find(TEXT("NS_Engraving_Shell"))) return Fail(TEXT("Missing first kill reward"));
						return Next(Harvest);
					}
					auto* Data=Flow.Run()->Reward(Names[Current]);
					const auto* Set=Data ? Data->GrantedAbilitySet.Get() : nullptr;
					const auto Tag=Set ? Set->Cues.FindRef(TEXT("Trigger")) : FGameplayTag();
					if (!Tag.IsValid()) return Fail(TEXT("Trigger mapping"));
					const bool bEnemy=Names[Current]==TEXT("Daybreak") || Names[Current]==TEXT("Kindred");
					auto* Subject = bEnemy ? Other.Get() : Lead;
					const bool bCoin=Names[Current]==TEXT("Reverie");
					FEGCombatEffects::Cue(*Lead,*Subject,Tag,bCoin ? -1.f : 1.f,Subject->GroundPosition());
					const FString Id=TEXT("NS_Signet_")+Names[Current].ToString();
					if (!Find(Id)) return Fail(TEXT("No production visual for ")+Id);
					return Next(TraceShot);
				}
				case TraceShot:
				{
					const FString Id=Names[Current].ToString();
					const float Span=Id==TEXT("Daybreak") ? .317f : Id==TEXT("Reverie") ? .558f : .625f;
					if (!Series(*(TEXT("Trigger_")+Id),T,.09*Span,.239*Span,.445*Span,.615*Span,.876*Span)) return false;
					if (T<1.04) return false;
					if (Find(TEXT("NS_Signet_")+Id)) return Fail(TEXT("Expired trigger survived ")+Id);
					++Current;
					return Next(Trigger);
				}
				case Harvest:
					if (T<.06) return false;
					if ((MarkedEffect.IsValid() && MarkedEffect->IsActive()) || !Fight.Running() ||
						!Present(TEXT("Infinity"),Lead)) return Fail(TEXT("Victim cleanup crossed a live actor"));
					if (!Series(TEXT("Proc_Reward"),T,.065,.149,.274,.397,.522)) return false;
					if (T<.78) return false;
					if (Find(TEXT("NS_Engraving_Shell")) || !Flow.Concede()) return Fail(TEXT("Gold or encounter did not end"));
					return Next(Retire);
				case Retire:
					if (Flow.Phase()!=EEGRunPhase::Preparation || T<5.46) return false;
					bEncode = true;
					if (!bSaved) return false;
					for (const auto& Row : Visuals)
					{
						if (Find(Row.Key)) return Fail(TEXT("Live effect after round ")+Row.Key);
					}
					if (Visuals.Num()!=23 || !Visuals.Contains(TEXT("NS_Engraving_Shell")) || !Visuals.Contains(TEXT("NS_Engraving_Siphon")) ||
						!Visuals.Contains(TEXT("NS_Engraving_Salvo"))) return Fail(TEXT("Incomplete effect evidence"));
					if (Samples != Visuals.Num() || !bPigments || Probes.Num())
						return Fail(TEXT("Incomplete or stale per-emitter particle colors"));
					Test->AddInfo(FString::Printf(TEXT("ECHOES=checked passives=7 previews=%d charges=%d captures=%d retired=%d"),
						Current,Shots,Count,Visuals.Num()));
					return true;
			}
			return false;
		}
	private:
		struct FProbe
		{
			TWeakObjectPtr<UNiagaraComponent> Effect;
			double StartTime=0.;
			TArray<FLinearColor> Recent;
		};
		void InspectParticles(double Now)
		{
			for (auto It = Probes.CreateIterator(); It; ++It)
			{
				auto& Probe = It.Value();
				auto* Part = Probe.Effect.Get();
				if (!Part || !Part->IsActive())
				{
					bPigments = false;
					It.RemoveCurrent();
					continue;
				}
				// Simulation can be one tick behind the game thread for animated
				// charges. Compare against real pins, never an arbitrary color range.
				if (Probe.Recent.Num() == 3) Probe.Recent.RemoveAt(0,1,EAllowShrinking::No);
				Probe.Recent.Add(EGSignetSamples::ReadPin(*Part));
				if (Now - Probe.StartTime < .166) continue;
				bPigments &= EGSignetSamples::Inspect(*Part, It.Key(), Probe.Recent);
				++Samples;
				It.RemoveCurrent();
			}
		}
		TMap<FString,FProbe> Probes;
		int32 Samples=0;
		bool bPigments=true;
		bool Power(UNiagaraComponent* Effect, float Level, float Error, float Pulse=0.f)
		{
			if (!Effect) return false;
			const FLinearColor Value=EGSignetSamples::ReadPin(*Effect);
			Measured=Value;
			return FMath::IsNearlyEqual(Value.R,Level,Error) && Value.G>=Pulse;
		}
		UNiagaraComponent* Find(const FString& Asset, AEGChessUnit* Unit=nullptr) const
		{
			int32 Live=0;
			UNiagaraComponent* Result=nullptr;
			if (const auto* Trace=Visuals.Find(Asset))
			{
				for (const auto& Weak : *Trace)
				{
					auto* TestComponent=Weak.Get();
					if (TestComponent && TestComponent->IsActive() &&
						(!Unit || TestComponent->GetAttachParent()==Unit->GetRootComponent()))
					{
						++Live;
						Result=TestComponent;
					}
				}
			}
			if (Unit && Live>1) return nullptr;
			return Result;
		}
		bool Series(const TCHAR* Label, double Age, double A, double B, double C, double D, double E)
		{
			const double Times[]={A,B,C,D,E};
			if (Index==UE_ARRAY_COUNT(Times)) return true;
			if (Age<Times[Index]) return false;
			const FString Id=FString::Printf(TEXT("%s_%02d"),Label,++Index);
			UE_LOG(LogTemp,Display,TEXT("EG inscription shot=%s t=%.5f stage=%d progress=%.4f"),
				*Id,Age,int32(Step),Measured.R);
			Captures.CaptureNext(Id);
			++Count;
			return false;
		}
		bool Fail(const FString& Why)
		{
			EGPlay::Picture(TEXT("Failure"));
			Test->AddError(FString::Printf(TEXT("Echoes step %d frame %d, %d charges, last %s: %s"),
				Step,Index,Shots,*Measured.ToString(),*Why));
			return true;
		}
		enum EStage {Title,Prepare,StartRound,Guard,Dodge,Ripple,Loss,One,Two,Three,Switch,Lotus,Jade,
			AfterMove,SecondStack,CastSkill,Gears,Salvo,Trigger,TraceShot,Harvest,Retire} Step=Title;
		FAutomationTestBase* Test;
		double Start=FPlatformTime::Seconds(),Since=0.;
		uint64 Frames=0;
		int32 Index=0,Count=0,Shots=0,Current=0;
		float Shield=0.f;
		FLinearColor Measured=FLinearColor::Transparent;
		EGPlay::FWindowCaptures Captures{140};
		bool bEncode = false;
		FGuid Vessel,Author;
		TWeakObjectPtr<UNiagaraComponent> MarkedEffect;
		TWeakObjectPtr<AEGChessUnit> Mark,Other;
		TWeakObjectPtr<UEGCueWorldSubsystem> FX;
		FDelegateHandle Listener;
		TMap<FString,TArray<TWeakObjectPtr<UNiagaraComponent>>> Visuals;
		const TArray<FName> Names={TEXT("LoveBeginning"), TEXT("Flawless"), TEXT("Deliverance"), TEXT("Gold"),
			TEXT("Daybreak"), TEXT("Stars"), TEXT("Vicissitude"), TEXT("Reverie"), TEXT("Kindred"),
			TEXT("LastBanquet"), TEXT("OriginFlower"), TEXT("Unity"), TEXT("Story")};
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGEchoesPIE, "ElyGambit.Integration.FullFlow.Echoes",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FEGEchoesPIE::RunTest(const FString&)
{
	if (!GEditor || !GUnrealEd || GEditor->PlayWorld || !FApp::CanEverRender()) return false;
	ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(EGGameData::BoardMapName().ToString()));
	ADD_LATENT_AUTOMATION_COMMAND(FEGStartInWindow());
	ADD_LATENT_AUTOMATION_COMMAND(FEchoesSequence(this));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}
#endif
