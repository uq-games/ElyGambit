#if WITH_DEV_AUTOMATION_TESTS
#include "EGUIPlay.h"
#include "EGEffectReview.h"
#include "Tests/EGAbilityFixture.h"
#include "Game/EGChessPlayerController.h"
#include "Layout/EGRootLayoutWidget.h"
#include "Layout/EGViewModelSubsystem.h"
#include "Presentation/EGPresentationWorldSubsystem.h"
#include "Presentation/EGAvatarComponent.h"
#include "Presentation/EGCombatAnimInstance.h"
#include "Screens/EGBoardScreens.h"
#include "Screens/EGMenuScreens.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimMontage.h"
#include "Engine/SkinnedAsset.h"
#include "Curves/CurveFloat.h"
#include "EGHeroDataAsset.h"
#include "Abilities/GA_VillV.h"
#include "Misc/CommandLine.h"

namespace
{
	// Deterministic presentation review. No strength, timing or inventory overrides ship.
	// Stop only decision-making; activation, notifies, parts, ASC and HUD use the live PIE world.
	class FReviewSequence final : public IAutomationLatentCommand
	{
	public:
		explicit FReviewSequence(FAutomationTestBase* InTest) : Test(InTest)
		{
			FParse::Value(FCommandLine::Get(), TEXT("EGReview="), Set);
			Effects = MakeUnique<FEGEffectReview>(*Test);
			if (Effects->Configure(Set, Names)) return;
			Effects.Reset();
			if (Set == TEXT("Motion") || Set == TEXT("Cadence"))
				Names = {TEXT("Sakura"), TEXT("Human"), TEXT("Griseo")};
			else if (Set == TEXT("Fire"))
				Names = {TEXT("Hua"), TEXT("Mobius"), TEXT("Pardo")};
			else if (Set == TEXT("Curtain"))
				Names = {TEXT("Aponia"), TEXT("Griseo"), TEXT("Elysia")};
			else if (Set == TEXT("CurtainChord"))
				Names = {TEXT("Eden"), TEXT("GriseoAdult"), TEXT("Sakura")};
			else if (Set == TEXT("CurtainBloom"))
				Names = {TEXT("Pardo"), TEXT("Mobius"), TEXT("Hua")};
			else if (Set == TEXT("CurtainDawn"))
				Names = {TEXT("VillV"), TEXT("Human"), TEXT("CollapsedHua")};
			else if (Set == TEXT("Echo"))
				Names = {TEXT("CollapsedHua"), TEXT("Eden"), TEXT("GriseoAdult")};
			else
				Names = {TEXT("VillV"), TEXT("Elysia"), TEXT("Aponia")};
		}

		virtual ~FReviewSequence() override
		{
			if (BowWatch.IsValid()) FWorldDelegates::OnWorldTickEnd.Remove(BowWatch);
		}

		virtual bool Update() override
		{
			auto* W = GEditor ? GEditor->PlayWorld.Get() : nullptr;
			if (FPlatformTime::Seconds() - Start > 510.) return Fail(TEXT("Timeout"));
			if (!W || !W->HasBegunPlay() || W->bIsTearingDown || GFrameCounter <= Next) return false;
			auto* UI = W->GetSubsystem<UEGViewModelSubsystem>();
			auto* Root = UI->Layout();
			auto* View = W->GetSubsystem<UEGPresentationWorldSubsystem>();
			auto* Nav = W->GetSubsystem<UEGBoardNavigationSubsystem>();
			if (!Root || !View || !Nav->Board() || !UI->Player()) return false;
			auto& Flow = UI->Director();
			auto& E = UI->Economy();
			auto& Battle = UI->Battle();
			const double Now = W->GetTimeSeconds();
			if (Step == 0)
			{
				auto* Menu = Root->Active(EGTags::UILayerGameMenu);
				if (!UI->IsAtTitle() || !Menu || !Menu->GetCachedGeometry().GetLocalSize().X) return false;
				FString Why;
				if (!EGPlay::Click(Menu, TEXT("OpeningStart"), Why)) return Fail(Why);
				++Step;
				return false;
			}
			if (Step == 1)
			{
				auto* HUD = Cast<UEGBoardHUD>(Root->Active(EGTags::UILayerGame));
				if (!HUD || !Flow.CanEditBoard() || Root->Active(EGTags::UILayerOverlay) ||
					!HUD->GetCachedGeometry().GetLocalSize().X) return false;
				if (!Flow.SeedReviewPIE(Names, {}, Effects ? 2 : 0)) return Fail(TEXT("Seed review roster"));
				for (int32 I = 0; I < 3; ++I)
				{
					Ids.Add(E.Party().Records[I].Id);
					auto Order = E.NewOrder(EEGOrder::Deploy, Ids.Last());
					Order.Cell = FIntPoint(1 + 2 * I, 2);
					if (E.Execute(Order) != EEGOrderResult::Success) return Fail(TEXT("Deploy"));
				}
				if (Effects && Effects->IsBossSet() && !Flow.PrepareBossReviewPIE())
					return Fail(TEXT("Prepare final encounter"));
				++Step;
				Next = GFrameCounter + 8;
				return false;
			}
			if (Step == 2)
			{
				if (View->HasPendingEffects()) return false;
				for (auto Id : Ids)
				{
					auto* Unit = E.Unit(Id);
					if (!Unit || !UEGAvatarComponent::Observe(*Unit)->Ready()) return false;
				}
				EGPlay::Picture(Set + TEXT("_Board"));
				if (Effects) Effects->Begin(*W);
				if (!Flow.BeginCombat()) return Fail(TEXT("BeginCombat"));
				++Step;
			}
			if (Step == 3)
			{
				if (!Battle.Running()) return false;
				if (Effects && !Effects->IsBossSet() && !Flow.ExtendEffectReviewPIE()) return Fail(TEXT("Effect review clock"));
				for (AEGChessUnit* Member : Battle.Units())
				{
					Member->Brain()->Stop();
					if (Member->Team() == (Effects && Effects->IsBossSet() ? EEGTeam::Allies : EEGTeam::Enemies))
					{
						FEGCombatEffects::Apply(*Member, *Member, UGE_EGHealthBonus::StaticClass(), EGTags::StateMachineArmor,
							30000.f, UGameplayEffect::INFINITE_DURATION);
						FEGCombatEffects::Replenish(*Member);
					}
				}
				if (Set.StartsWith(TEXT("Curtain")))
				{
					// A stopped melee brain will not chase the chest. Stage its starting
					// square before the cast, leaving the runtime CanStart check intact.
					auto* Front = E.Unit(Ids[2]);
					auto* Foe = Front ? Battle.Nearest(*Front, EEGTeam::Enemies) : nullptr;
					if (!Foe) return Fail(TEXT("Missing front-line target"));
					if (!Nav->InAttackRange(*Front, *Foe))
					{
						Nav->Relocate(*Front, Nav->Board()->CellToWorld({4, 3}));
						Foe = Battle.Nearest(*Front, EEGTeam::Enemies);
						if (!Foe || !Nav->InAttackRange(*Front, *Foe))
							return Fail(TEXT("Cannot reach front-line target"));
					}
					Front->Face(Foe->GroundPosition());
				}
				W->GetWorldSettings()->SetTimeDilation(.42f);
				++Step;
				Since = Now;
				return false;
			}
			if (Effects) return Effects->Tick(*W, E, Battle, Ids);
			if (Set.StartsWith(TEXT("Curtain"))) return CaptureCurtain(*W, E, Battle, Flow, Now);
			if (!Battle.Running()) return Fail(TEXT("Round ended before last frame"));
			auto* Center = E.Unit(Ids[1]);
			auto* Left = E.Unit(Ids[0]);
			auto* Right = E.Unit(Ids[2]);
			auto* Target = Center ? Battle.Nearest(*Center, EEGTeam::Enemies) : nullptr;
			if (!Left || !Right || !Target) return Fail(TEXT("Missing sample subject"));
			double T = Now - Since;
			if (Step == 4)
			{
				if (T < .85) return false;
				if (Set == TEXT("Bow") || Set == TEXT("Focus"))
				{
					auto* Pilot = UGA_VillV_Pilot::Get(*Left);
					if (!Pilot || !Pilot->Mount()) return false;
					if (Set == TEXT("Focus") && !BowWatch.IsValid())
					{
						Archer = Center;
						BowWatch = FWorldDelegates::OnWorldTickEnd.AddRaw(this, &FReviewSequence::ObserveGrip);
					}
				}
				++Step;
				Since = Now;
				return false;
			}
			const int32 Beat = (Step - 5) / 2;
			const bool bFocus = Set == TEXT("Focus");
			const bool bCadence = Set == TEXT("Cadence");
			if (Beat >= (bCadence ? 8 : bFocus ? 7 : 5))
			{
				if (bFocus)
				{
					Test->AddInfo(FString::Printf(TEXT("grip ticks=%d missing=%d max_gap=%.4f min_radius=%.2f"),
						GripTicks, BadGrip, WorstGap, SmallestBow));
					if (!BowWatch.IsValid() || GripTicks < Total || BadGrip || WorstGap > .5 || SmallestBow < 150.)
						return Fail(TEXT("An intermittent bow attachment failed between captures"));
				}
				W->GetWorldSettings()->SetTimeDilation(1.f);
				Test->AddInfo(FString::Printf(TEXT("REVIEW=checked set=%s captures=%d"), *Set, Total));
				return true;
			}
			const bool bBow = Set == TEXT("Bow");
			const bool bMotion = Set == TEXT("Motion");
			const int32 Regular[] = {1, 0, 2, 0, 1};
			const int32 Focus[]   = {1, 1, 0, 0, 1, 2, 1};
			const int32 Cadence[] = {2, 2, 0, 2, 1, 1, 1, 1};
			const int32* Order = bFocus ? Focus : bCadence ? Cadence : Regular;
			AEGChessUnit* Performer = E.Unit(Ids[Order[Beat]]);
			AEGChessUnit* Child = nullptr;
			if (bCadence && Beat <= 1)
			{
				for (AEGChessUnit* Ally : Battle.Units())
					if (Ally && Ally->Spec().OwnerId == Right->Id() && Ally->Spec().Definition->Role == EEGUnitRole::Summon)
						Child = Ally;
				if (Step % 2 && !Child) return Fail(TEXT("Knight was not summoned"));
			}
			const bool bNumbers = Beat == 0 && bBow;
			const bool bMove = Beat == 0 && bMotion;
			const bool bBasic = bFocus ? Beat != 2 : bCadence ? Beat != 5 : Beat == 0 || Beat == 1;
			if (Step % 2)
			{
				if (Battle.Suspended() || (bCadence && Beat == 7 && T < .25) ||
					Performer->GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::Acting))
					return false;
				Series = FString::Printf(TEXT("%s_%d_%s_%s"), *Set, Beat, *Names[Order[Beat]].ToString(),
					bMove ? TEXT("Glide") : bNumbers ? TEXT("Volley") : bBasic ? TEXT("Attack") : TEXT("Ultimate"));
				Frame = 0;
				Since = Now;
				if (bFocus && Beat == 0)
				{
					FEGCombatEffects::Apply(*Center, *Center, UGE_EGHaste::StaticClass(), EGTags::StateHaste, 2.75f, 15.f);
				}
				if (bFocus && Beat == 3)
				{
					auto* Pilot = UGA_VillV_Pilot::Get(*Left);
					if (!Pilot || !Pilot->Mount() || Pilot->Seat() != 1)
					{
						if (T > 1.8) return Fail(TEXT("No second seat"));
						return false;
					}
				}
				if (bFocus && Beat == 4)
				{
					Series = Set + TEXT("_4_Elysia_Move");
					Nav->MoveTo(*Center, Nav->Board()->CellToWorld({3, 0}));
					Span = 1.1;
				}
				else if (bFocus && Beat == 6)
				{
					Series = Set + TEXT("_6_Elysia_React");
					FEGCombatEffects::Shield(*Center, *Center, 50.f, 2.f);
					FEGAbilityFixture::Fixed(*Target, *Center, Center->Attributes().GetMaxHealth() * .4f);
					Span = .91;
				}
				else if (bCadence && Beat == 7)
				{
					if (!Center->GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateFormHerrscherOrigin))
						return Fail(TEXT("No Origin stance to react in"));
					Series = Set + TEXT("_7_Human_OriginReact");
					FEGAbilityFixture::Fixed(*Target, *Center, Center->Attributes().GetMaxHealth() * .28f);
					Span = .84;
				}
				else if (bCadence && Beat == 0)
				{
					Series = Set + TEXT("_0_Knight_Move");
					Nav->MoveTo(*Child, Nav->Board()->CellToWorld({4, 0}));
					Span = 1.22;
				}
				else if (bCadence && Beat == 1)
				{
					Series = Set + TEXT("_1_Knight_Fade");
					FEGAbilityFixture::Fixed(*Target, *Child, 100000.f, true);
					if (!Child->IsEliminated()) return Fail(TEXT("Knight did not enter death"));
					Span = .93;
				}
				else if (bCadence && Beat == 2)
				{
					Series = Set + TEXT("_2_Sakura_Evade");
					Left->Face(Target->GroundPosition());
					FEGDamageRequest Hit(EGTags::DamageTypeBasic, 1.f);
					if (!FEGCombatEffects::Damage(*Target, *Left, Hit).bEvaded) return Fail(TEXT("No frontal evade"));
					Span = 1.04;
				}
				else if (bMove)
				{
					Nav->MoveTo(*Center, Nav->Board()->CellToWorld({3, 0}));
					FEGAbilityFixture::Fixed(*Target, *Left, 28.f);
					Span = 1.1;
				}
				else
				{
					auto* Enemy = Battle.Nearest(*Performer, EEGTeam::Enemies);
					if (bBasic && Enemy && !Nav->InAttackRange(*Performer, *Enemy))
					{
						const FIntPoint Front(Order[Beat] == 0 ? 2 : 4, 3);
						Nav->Relocate(*Performer, Nav->Board()->CellToWorld(Front));
					}
					if (bCadence && Beat == 6 && !Center->GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateFormHerrscherOrigin))
						return Fail(TEXT("No Origin form after entry"));
					auto* Action = FEGAbilityFixture::Start(*Performer, !bBasic);
					if (!Action || !Action->ActiveClip()) return Fail(TEXT("No montage for ") + Series);
					Span = UEGGameplayAbility::ActiveWindow(*Action->ActiveClip(), {}) /
						   (Action->PlaybackRate() * Action->ActiveClip()->RateScale);
					Span = FMath::Max(Span, bBasic ? .83 : 1.8);
					if (bFocus && Beat < 2 && (Action->PlaybackRate() < 1.85f || Action->PlaybackRate() > 2.251f))
						return Fail(TEXT("Extreme rate outside expected range"));
					Test->AddInfo(FString::Printf(TEXT("review %s clip=%s speed=%.3f span=%.3f"),
						*Series, *Action->ActiveClip()->GetName(), Action->PlaybackRate(), Span));
					if (bNumbers)
					{
						int32 I = 0;
						for (auto* Foe : Battle.Team(EEGTeam::Enemies))
						{
							FEGDamageRequest Hit(I == 0 ? EGTags::DamageTypeBasic : EGTags::DamageTypeEnvironment, 0.f, 125.f + 97.f * I);
							Hit.bCritical = I == 2;
							Hit.bSkill = I != 0;
							Hit.bIgnoreDefense = true;
							if (!FEGCombatEffects::Damage(*Center, *Foe, Hit).Hit()) return Fail(TEXT("Missing hit"));
							++I;
						}
						FEGAbilityFixture::Fixed(*Target, *Right, 78.f);
						FEGCombatEffects::Heal(*Center, *Right, 64.f);
						Span = 1.;
					}
				}
				++Step;
				return false;
			}
			const double Times[] = {.045, .145, .33, .55, .79, 1.015};
			if (T < Times[Frame] * Span) return false;
			EGPlay::Picture(Series + FString::Printf(TEXT("_%02d"), Frame + 1));
			if (bFocus || bBow)
			{
				if (auto* Pilot = UGA_VillV_Pilot::Get(*Left); Pilot && Pilot->Mount())
				{
					auto* Mount = Pilot->Mount();
					const FTransform Local = Mount->GetActorTransform().Inverse();
					FString Marks;
					for (auto* Mesh : {Left->GetMesh(), Mount->GetMesh()})
					{
						for (int32 B = 0; B < Mesh->GetNumBones(); ++B)
						{
							const FString Part = Mesh->GetBoneName(B).ToString();
							if (Part.EndsWith(TEXT("Pelvis")) || Part.EndsWith(TEXT("Hand")) ||
								Part.EndsWith(TEXT("Foot")) || (Mesh == Mount->GetMesh() && B < 12))
								Marks += FString::Printf(TEXT(" %s(%s)"), *Part, *Local.TransformPosition(
									Mesh->GetBoneLocation(Mesh->GetBoneName(B))).ToCompactString());
						}
					}
					const FName Pivot = TEXT("Bip001-Pelvis");
					const float Gap = FVector::Dist(Left->GetMesh()->GetSocketLocation(Pivot), Mount->GetMesh()->GetSocketLocation(Pivot));
					const auto Delta = (Left->GetMesh()->GetComponentRotation() - Mount->GetMesh()->GetComponentRotation()).GetNormalized();
					Test->AddInfo(FString::Printf(TEXT("seat %s f=%d slot=%d delta=%.1f gap=%.2f%s"), *Series, Frame + 1,
						Pilot->Seat(), Delta.Yaw, Gap, *Marks));
				}
				TInlineComponentArray<USkeletalMeshComponent*> Pieces(Center);
				for (auto* Part : Pieces)
				{
					if (Part == Center->GetMesh() || !Part->IsVisible()) continue;
					Test->AddInfo(FString::Printf(TEXT("part %s f=%d %s radius=%.2f dist=%.2f"),
						*Series, Frame + 1, *GetNameSafe(Part->GetSkinnedAsset()), Part->Bounds.SphereRadius,
						FVector::Dist(Part->GetComponentLocation(), Center->GetMesh()->GetSocketLocation(Part->GetAttachSocketName()))));
				}
			}
			if (bMove || (bFocus && Beat == 4) || (bCadence && Beat == 0))
			{
				const auto* Moving = bCadence ? Child : Center;
				if (!Moving) return Fail(TEXT("Moving subject absent"));
				if (Frame == 0) MoveOrigin = Moving->GroundPosition();
				if (Frame == 5 && FVector::Dist2D(MoveOrigin, Moving->GroundPosition()) < 100.)
					return Fail(TEXT("Glide/walk did not displace the piece"));
				Test->AddInfo(FString::Printf(TEXT("motion %s f=%d speed=%.2f pitch=%.2f ground=%s"),
					*Series, Frame + 1, Moving->Motion().Size2D(), Moving->GetMesh()->GetRelativeRotation().Roll,
					*Moving->GroundPosition().ToCompactString()));
			}
			for (const auto Id : Ids)
			{
				auto* Actor = E.Unit(Id);
				auto* Component = Actor->FindComponentByClass<UEGAvatarComponent>();
				auto* Anim = Cast<UEGCombatAnimInstance>(Actor->GetMesh()->GetAnimInstance());
				if (!Component || !Anim) return Fail(TEXT("Avatar detached"));
				if (bCadence && Beat == 7 && Actor == Center && (Anim->FormIndex != 2 || Anim->bHit ||
					!Anim->IdleClip || Anim->PassiveClip != Anim->IdleClip || Component->VisibleParts() < 3))
					return Fail(TEXT("Origin reaction replaced the transformed stance"));
				float Time, Weight;
				auto* Montage = Anim->GetDominantActionMontage(Time, Weight);
				Test->AddInfo(FString::Printf(TEXT("sample %s f=%d t=%.3f %s parts=%d montage=%s pos=%.3f weight=%.3f"),
					*Series, Frame + 1, T, *Actor->Spec().Definition->GetName(), Component->VisibleParts(),
					*GetNameSafe(Montage), Time, Weight));
			}
			++Total;
			if (++Frame == 6)
			{
				++Step;
				Since = Now;
			}
			return false;
		}
	private:
		// Sample after the world's component ticks. Screenshots alone could miss
		// a one-frame detach when switching drivers or blending adjacent shots.
		void ObserveGrip(UWorld* World, ELevelTick Tick, float)
		{
			auto* Hero = Archer.Get();
			if (!Hero || Hero->GetWorld() != World || Tick != LEVELTICK_All) return;
			++GripTicks;
			const FName Socket(TEXT("Bip001-L-Hand"));
			const auto* Body = Hero->GetMesh();
			int32 Count = 0;
			TInlineComponentArray<USkeletalMeshComponent*> Parts(Hero);
			for (auto* Part : Parts)
			{
				if (Part == Body || !Part->IsVisible() || Part->bHiddenInGame || !Part->IsRegistered() ||
					!Part->GetSkinnedAsset() || Part->GetSkinnedAsset()->GetFName() != TEXT("SK_C1_Bow") ||
					Part->GetAttachParent() != Body || Part->GetAttachSocketName() != Socket ||
					!Part->IsMaterialSectionShown(0, 0) || !Part->GetMaterial(0)) continue;
				++Count;
				WorstGap = FMath::Max(WorstGap, FVector::Dist(Part->GetComponentLocation(), Body->GetSocketLocation(Socket)));
				SmallestBow = FMath::Min(SmallestBow, double(Part->Bounds.SphereRadius));
			}
			if (Count != 1) ++BadGrip;
		}

		FDelegateHandle BowWatch;
		TWeakObjectPtr<AEGChessUnit> Archer;
		int32 GripTicks = 0, BadGrip = 0;
		double WorstGap = 0., SmallestBow = BIG_NUMBER;

		bool CaptureCurtain(UWorld& W, UEGEconomySubsystem& Economy, UEGBattleSubsystem& Battle,
							UEGRunDirectorSubsystem& Flow, double Now)
		{
			auto* Subject = Economy.Unit(Ids[1]);
			if (!Subject || Subject->IsHidden()) return Fail(TEXT("Missing surviving hero"));
			if (Step == 4)
			{
				if (Now - Since < .95) return false;
				if (Set == TEXT("CurtainDawn"))
				{
					const auto* Pilot = UGA_VillV_Pilot::Get(*Economy.Unit(Ids[0]));
					if (!Pilot || !Pilot->Mount()) return false;
				}
				// End the round with open casts, not on idle bodies. The persistent party must
				// retain its meshes while the combat ASC releases its sets.
				// The center of Dawn requests the real movie interlude and immediately
				// suspends the battle. Invoke it last, then sample after the movie.
				for (const int32 Index : {0, 2, 1})
				{
					auto* Hero = Economy.Unit(Ids[Index]);
					if (!Hero || !FEGAbilityFixture::Start(*Hero))
						return Fail(TEXT("Closing cast for ") + GetNameSafe(Hero ? Hero->Spec().Definition.Get() : nullptr));
				}
				++Step;
				Since = Now;
				return false;
			}
			if (Battle.Suspended()) return false;
			if (Step == 6)
			{
				if (Flow.Phase() != EEGRunPhase::Settlement)
				{
					if (Now - Since > 1.) return Fail(TEXT("Did not enter settlement"));
					return false;
				}
				if (!Flow.Settlement().bWon || Subject->Mode() != EEGUnitMode::Settlement)
					return Fail(TEXT("Lost settlement pose"));
				++Step;
				Since = Now;
				Frame = 0;
			}
			const bool bCasting = Step == 5;
			constexpr double Times[] = {.02, .13, .28, .44, .67, .87};
			if (Now - Since < Times[Frame]) return false;
			if (!bCasting && Flow.Phase() != EEGRunPhase::Settlement)
				return Fail(TEXT("Settlement ended early"));
			Series = Set + (bCasting ? TEXT("_0_") : TEXT("_1_")) + Names[1].ToString() +
					 (bCasting ? TEXT("_Cast") : TEXT("_Blend"));
			EGPlay::Picture(Series + FString::Printf(TEXT("_%02d"), Frame + 1));
			auto* Anim = Cast<UEGCombatAnimInstance>(Subject->GetMesh()->GetAnimInstance());
			if (!Anim) return Fail(TEXT("Hero mesh lost AnimGraph"));
			float Time, Weight;
			const auto* Montage = Anim->GetDominantActionMontage(Time, Weight);
			Test->AddInfo(FString::Printf(TEXT("curtain %s f=%d elapsed=%.3f montage=%s weight=%.3f"),
				*Series, Frame + 1, Now - Since, *GetNameSafe(Montage), Weight));
			++Total;
			if (++Frame < 6) return false;
			if (bCasting)
			{
				if (!Montage) return Fail(TEXT("Need active cast at victory"));
				const auto Foes = Battle.Team(EEGTeam::Enemies);
				for (auto* Enemy : Foes) FEGAbilityFixture::Fixed(*Subject, *Enemy, 100000.f, true);
				Since = Now;
				++Step;
				return false;
			}
			if (Montage || Subject->GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::Acting))
				return Fail(TEXT("Action did not relinquish parts"));
			int32 Inspected = 0;
			for (const auto& Id : Ids)
			{
				auto* Hero = Economy.Unit(Id);
				if (!Hero || Hero->IsHidden()) return Fail(TEXT("Missing survivor"));
				for (const auto& Pose : Hero->Spec().Definition->PresentationProfile.Motions)
				{
					if (Pose.Pose != EEGAvatarPose::Settlement || Pose.RequiredState.IsValid()) continue;
					for (const auto& Track : Pose.Tracks)
					{
						if (Track.Driver != EEGPartDriver::Main) continue;
						for (const auto& Slot : Track.Materials)
						{
							if (Slot.Visibility.IsNull()) continue;
							auto* Curve = Slot.Visibility.Get();
							if (!Curve) return Fail(TEXT("Missing preloaded section curve"));
							auto* Graph = CastChecked<UEGCombatAnimInstance>(Hero->GetMesh()->GetAnimInstance());
							const bool bExpected = Curve->GetFloatValue(Graph->PassiveTime) > .5f;
							if (Hero->GetMesh()->IsMaterialSectionShown(Slot.Slot, 0) != bExpected)
								return Fail(FString::Printf(TEXT("Unmatched section %d on %s"),
									Slot.Slot, *GetNameSafe(Hero->Spec().Definition.Get())));
							++Inspected;
						}
					}
				}
			}
			Test->AddInfo(FString::Printf(TEXT("Curtain slots checked=%d"), Inspected));
			W.GetWorldSettings()->SetTimeDilation(1.f);
			Test->AddInfo(FString::Printf(TEXT("REVIEW=checked set=%s captures=%d"), *Set, Total));
			return true;
		}

		bool Fail(const FString& Reason)
		{
			Test->AddError(FString::Printf(TEXT("Review %s step %d: %s"), *Set, Step, *Reason));
			EGPlay::Picture(TEXT("Failure"));
			return true;
		}
		TUniquePtr<FEGEffectReview> Effects;
		FAutomationTestBase* Test;
		TArray<FName> Names;
		TArray<FGuid> Ids;
		FString Set = TEXT("Bow"), Series;
		FVector MoveOrigin = FVector::ZeroVector;
		double Start = FPlatformTime::Seconds(), Since = 0., Span = 1.;
		int32 Frame = 0, Step = 0, Total = 0;
		uint64 Next = 0;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGReviewPIE, "ElyGambit.Integration.FullFlow.Review",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FEGReviewPIE::RunTest(const FString&)
{
	if (!GEditor || !GUnrealEd || GEditor->PlayWorld || !FApp::CanEverRender()) return false;
	ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(EGGameData::BoardMapName().ToString()));
	ADD_LATENT_AUTOMATION_COMMAND(FEGStartInWindow());
	ADD_LATENT_AUTOMATION_COMMAND(FReviewSequence(this));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}
#endif
