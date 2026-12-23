#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/EGBossArena.h"

#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "EGAssetReferences.h"
#include "Engine/StreamableManager.h"
#include "Engine/SkeletalMesh.h"
#include "Presentation/AnimNotify_EGGameplayEvent.h"
#include "Presentation/EGAudioSubsystem.h"
#include "Presentation/EGAvatarComponent.h"
#include "Presentation/EGCombatAnimInstance.h"
#include "Sound/SoundBase.h"

namespace
{
	struct FAnimatedAction
	{
		FEGBossArena Session;
		AEGChessUnit* Unit = nullptr;
		TWeakObjectPtr<UEGGameplayAbility> Active;
		TSharedPtr<FStreamableHandle> Art;
		FGameplayTagContainer Events{EGTags::EventAnim};
		FDelegateHandle Marker, Audio, Action;
		int32 Steps = 0;
		int32 Hits = 0;
		int32 Commits = 0;
		int32 Sounds = 0;
		int32 Voices = 0;
		bool bUltimate = false;
		bool bHasAudioMarker = false;
		FString Label;

		bool Start(FAutomationTestBase& Test, FString Asset, bool bSkill, bool bHaste = false)
		{
			Label = Asset + (bSkill ? TEXT(".Ultimate") : TEXT(".Basic"));
			bUltimate = bSkill;
			const bool bBoss = Asset == TEXT("Boss_Corruption");
			const bool bMonster = Asset.StartsWith(TEXT("Monster_"));
			if (bBoss)
			{
				if (!Session.ReachBoss())
				{
					return false;
				}
				Unit = Session.Enemy;
			}
			else if (Asset == TEXT("Hero_VillV"))
			{
				Unit = Session.WithHero(TEXT("VillV"));
				if (Unit)
				{
					Session.HoldAI();
					Session.Battle->Tick(2.f);
				}
			}
			else
			{
				if (!Session.Begin())
				{
					return false;
				}
				if (Asset == TEXT("Hero_Elysia"))
				{
					Unit = Session.Starter;
				}
				else
				{
					Unit = Session.Add(*Asset, bMonster ? *Session.Enemy : *Session.Starter, {1, 2});
				}
			}
			if (!Test.TestNotNull(Label + TEXT(" unit"), Unit))
			{
				return false;
			}
			Session.HoldAI();
			auto* Target =
				Session.Battle->Nearest(*Unit, Unit->Team() == EEGTeam::Allies ? EEGTeam::Enemies : EEGTeam::Allies);
			if (!Target)
			{
				return false;
			}
			// Contact for short-reach attackers is the sum of capsule radii plus a 12-unit tolerance.
			Session.Near(*Target, *Unit, Unit->Radius() + Target->Radius() + 6.f);
			if (Asset == TEXT("Monster_Spore"))
			{
				Session.Near(*Session.Enemy, *Unit, 175.f);
				Session.Fixed(*Session.Starter, *Session.Enemy, 250.f, true);
			}
			FEGCombatEffects::Shield(*Target, *Target, 5000.f, 30.f);
			TSet<FSoftObjectPath> Paths;
			TArray<AEGChessUnit*> Group{Unit};
			Group.Append(Session.Battle->FindSummonsByTag(Unit->Id()));
			for (auto* Member : Group)
			{
				EGAssetReferences::CollectStruct(Member->Spec().Definition->PresentationProfile, Paths);
			}
			Art = UAssetManager::GetStreamableManager().RequestSyncLoad(Paths.Array());
			if (!Art)
			{
				return false;
			}
			for (auto* Member : Group)
			{
				auto* View = UEGAvatarComponent::Observe(*Member);
				if (!Test.TestTrue(Label + TEXT(" live AnimGraph"),
								   View && View->Ready() &&
									   Member->GetMesh()->GetAnimInstance()->IsA<UEGCombatAnimInstance>()))
				{
					return false;
				}
				Test.TestTrue(TEXT("No duplicate observation"), View == UEGAvatarComponent::Observe(*Member));
			}
			UEGAudioSubsystem* AudioService = Session.Instance->GetSubsystem<UEGAudioSubsystem>();
			if (!AudioService || !Test.TestEqual(TEXT("Global voice budget"), AudioService->VoiceLimit(), 2))
			{
				return false;
			}
			Audio = AudioService->OnRequested.AddLambda(
				[this](FName, USoundBase* Sound, EEGAudioBus Bus)
				{
					if (Sound)
					{
						++Sounds;
					}
					if (Bus == EEGAudioBus::Voice)
					{
						++Voices;
					}
				});
			auto* ASC = Unit->GetAbilitySystemComponent();
			Marker = ASC->AddGameplayEventTagContainerDelegate(
				Events, FGameplayEventTagMulticastDelegate::FDelegate::CreateLambda(
							[this](FGameplayTag Tag, const FGameplayEventData* Payload)
							{
								if (Payload && Payload->Instigator.Get() == Unit && Active.IsValid() &&
									Payload->OptionalObject.Get() == Active->ActiveClip() &&
									Cast<UAnimNotify_EGGameplayEvent>(Payload->OptionalObject2.Get()) &&
									(Tag == EGTags::EventAnimLaunch || Tag == EGTags::EventAnimHit))
								{
									++Hits;
								}
							}));
			Action = Session.Battle->OnAction.AddLambda(
				[this](AEGChessUnit& Actor, FGameplayTag)
				{
					if (&Actor == Unit)
					{
						++Commits;
					}
				});
			if (bHaste)
			{
				FEGCombatEffects::Apply(*Unit, *Unit, UGE_EGHaste::StaticClass(), EGTags::StateHaste, 3.f, 8.f);
			}
			Active = Session.Start(*Unit, bUltimate);
			if (!Test.TestTrue(Label + TEXT(" starts PlayMontageAndWait"),
							   Active.IsValid() && Active->ActiveClip() &&
								   ASC->GetCurrentMontage() == Active->ActiveClip()))
			{
				return false;
			}
			auto* Clip = Active->ActiveClip();
			const auto& Rig = Unit->Spec().Definition->PresentationProfile;
			for (const auto& Event : Clip->Notifies)
			{
				if (const auto* Signal = Cast<UAnimNotify_EGGameplayEvent>(Event.Notify))
				{
					bHasAudioMarker |= !Signal->AudioNode.IsNone() && Rig.AudioEvents.ContainsByPredicate(
																		  [&](const FEGActionAudio& Entry)
																		  {
																			  return Entry.Node == Signal->AudioNode &&
																					 Entry.bUltimate == bSkill &&
																					 Entry.AttackIndex <= 0;
																		  });
				}
			}
			return true;
		}

		~FAnimatedAction()
		{
			if (Audio.IsValid())
			{
				if (auto* Service = Session.Instance->GetSubsystem<UEGAudioSubsystem>())
				{
					Service->OnRequested.Remove(Audio);
				}
			}
			if (IsValid(Unit) && Marker.IsValid())
			{
				Unit->GetAbilitySystemComponent()->RemoveGameplayEventTagContainerDelegate(Events, Marker);
			}
			if (Session.Battle)
			{
				Session.Battle->OnAction.Remove(Action);
			}
		}
	};
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGOvertimeContract, "ElyGambit.Contract.Presentation.OvertimeTransition",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

namespace
{
	// Skinned meshes guard evaluation by engine frame. Multiple UWorld::Tick calls in
	// a synchronous test advance timers, but do not tick a montage multiple times.
	class FEGOvertimePlayback final : public IAutomationLatentCommand
	{
	public:
		FEGOvertimePlayback(FAutomationTestBase& InTest, bool bInSkill) : Test(InTest), bSkill(bInSkill) {}

		virtual bool Update() override
		{
			if (!Fixture)
			{
				Fixture = MakeUnique<FAnimatedAction>();
				if (!Test.TestTrue(TEXT("Spawn and arm overtime caster"),
									Fixture->Start(Test, TEXT("Hero_Elysia"), bSkill, true))) return true;
				Clip = Fixture->Active->ActiveClip();
			}
			auto& F = Fixture->Session;
			auto* Anim = CastChecked<UEGCombatAnimInstance>(Fixture->Unit->GetMesh()->GetAnimInstance());
			if (!Test.TestTrue(TEXT("Cast retained its animation asset"), Clip.IsValid())) return true;
			if (Fixture->Steps++ == 0)
			{
				F.World->Tick(LEVELTICK_All, .05f);
				const float Cap = bSkill ? 1.45f : 2.25f;
				const float Before = Anim->Montage_GetPlayRate(Clip.Get()) * Clip->RateScale;
				Test.TestTrue(TEXT("Exercises a clip that would exceed the cap at overtime"),
							  Before * EGGameData::Balance().OvertimeSpeed > Cap);
				F.Director->Tick(F.Director->Time().Remaining + .05f);
				const auto Clock = F.Director->Time();
				const float Effective = Anim->Montage_GetPlayRate(Clip.Get()) * Clip->RateScale *
										F.World->GetWorldSettings()->GetEffectiveTimeDilation();
				Test.TestTrue(TEXT("Real overtime"), Clock.bOvertime && Clock.Speed > 1.f);
				Test.TestEqual(TEXT("Screen-space montage rate"), Effective, Cap, .001f);
				Test.AddInfo(FString::Printf(TEXT("%s cast %.3f overtime %.3f effective %.3f"),
					*Clip->GetName(), Before, Clock.Speed, Effective));
				return false;
			}
			F.World->Tick(LEVELTICK_All, .0125f);
			float Position = 0.f, Weight = 0.f;
			if (AfterRelease == 0)
			{
				if (Fixture->Active.IsValid() && Fixture->Active->IsActive() && Fixture->Steps <= 420)
					return false;
				Test.TestTrue(TEXT("Ability finished before timeout"), Fixture->Steps <= 420);
				Test.TestTrue(TEXT("Released in overtime"), Fixture->Hits > 0 && Fixture->Commits == 1);
				Test.TestTrue(TEXT("No stranded casting tag"),
					!Fixture->Unit->GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::Acting));
				Test.TestTrue(TEXT("Weapon continues through blend-out"),
					Anim->GetDominantActionMontage(Position, Weight) == Clip.Get() && Weight > .15f);
				Test.AddInfo(FString::Printf(TEXT("%s ticks %d markers %d releases %d blend %.3f weight %.3f"),
					*Clip->GetName(), Fixture->Steps, Fixture->Hits, Fixture->Commits, Position, Weight));
			}
			if (++AfterRelease <= 24) return false;
			Test.TestTrue(TEXT("Blend-out relinquishes the weapon"), !Anim->GetDominantActionMontage(Position, Weight));
			Test.TestEqual(TEXT("No second release during blend-out"), Fixture->Commits, 1);
			return true;
		}

	private:
		FAutomationTestBase& Test;
		const bool bSkill;
		TUniquePtr<FAnimatedAction> Fixture;
		TWeakObjectPtr<UAnimMontage> Clip;
		int32 AfterRelease = 0;
	};
}

bool FEGOvertimeContract::RunTest(const FString&)
{
	ADD_LATENT_AUTOMATION_COMMAND(FEGOvertimePlayback(*this, false));
	ADD_LATENT_AUTOMATION_COMMAND(FEGOvertimePlayback(*this, true));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGTimingContract, "ElyGambit.Contract.Presentation.ActionTiming",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FEGTimingContract::RunTest(const FString&)
{
	using Policy = UEGGameplayAbility;
	FEGActionClip Default;
	TestEqual(TEXT("Slow minimum"), Policy::BoundedRate(.2f, Default, false, false), .9f);
	TestEqual(TEXT("Ordinary attack ceiling"), Policy::BoundedRate(4.f, Default, false, false), 2.05f);
	TestEqual(TEXT("Extreme ceiling"), Policy::BoundedRate(5.f, Default, false, true), 2.25f);
	TestEqual(TEXT("Ultimate ceiling"), Policy::BoundedRate(5.f, Default, true, true), 1.45f);
	TArray<FPrimaryAssetId> Forms;
	auto& Assets = UAssetManager::Get();
	Assets.GetPrimaryAssetIdList(TEXT("Hero"), Forms);
	int32 Heroes = 0, Checked = 0;
	for (const auto& Id : Forms)
	{
		const auto* Form = Cast<UEGHeroDataAsset>(Assets.GetPrimaryAssetPath(Id).TryLoad());
		if (!Form || Form->Role != EEGUnitRole::Hero)
		{
			continue;
		}
		++Heroes;
		const auto& Profile = Form->PresentationProfile;
		auto FindPose = [&](EEGAvatarPose Pose)
		{
			return Profile.Motions.FindByPredicate([Pose](const FEGAvatarMotion& Motion)
			{
				return Motion.Pose == Pose && !Motion.RequiredState.IsValid();
			});
		};
		// Swapping a main-body track restores all sections. Settlement must explicitly
		// author any channel that prevents duplicate summons or built-in equipment.
		const auto* Idle = FindPose(EEGAvatarPose::Idle);
		if (const auto* AtRest = FindPose(EEGAvatarPose::Settlement); AtRest && Idle)
		{
			for (const auto& Base : Idle->Tracks)
			{
				if (Base.Driver != EEGPartDriver::Main) continue;
				for (const auto& Section : Base.Materials)
				{
					if (Section.Visibility.IsNull()) continue;
					TestTrue(FString::Printf(TEXT("%s settlement owns visibility of body slot %d"),
						*Form->GetName(), Section.Slot),
						AtRest->Tracks.ContainsByPredicate([&](const FEGPartTrack& Part)
						{
							return Part.Driver == EEGPartDriver::Main &&
								   Part.Materials.ContainsByPredicate([&](const FEGMaterialTrack& Slot)
								   {
									   return Slot.Slot == Section.Slot && !Slot.Visibility.IsNull();
								   });
						}));
				}
			}
		}
		auto Check = [&](const FEGActionClip& Item, bool bSkill)
		{
			const auto* Clip = Item.Montage.LoadSynchronous();
			if (!TestNotNull(Form->GetName() + TEXT(" montage"), Clip))
			{
				return;
			}
			++Checked;
			float Finish = -1.f, Release = -1.f;
			int32 Count = 0;
			for (const auto& Event : Clip->Notifies)
			{
				const auto* Signal = Cast<UAnimNotify_EGGameplayEvent>(Event.Notify);
				if (!Signal) continue;
				if (Signal->EventTag == EGTags::EventAnimFinish)
				{
					Finish = Event.GetTime();
					++Count;
				}
				if (Signal->EventTag == EGTags::EventAnimLaunch || Signal->EventTag == EGTags::EventAnimHit)
				{
					Release = Event.GetTime();
				}
			}
			TestTrue(Clip->GetName() + TEXT(" exactly one finish after release"), Count == 1 && Release >= 0.f &&
					 Finish > Release && Finish <= Clip->GetPlayLength());
			TestEqual(Clip->GetName() + TEXT(" tagged window"), Policy::ActiveWindow(*Clip, Item), Finish, .001f);
			FEGActionClip Override = Item;
			Override.ActiveWindowSeconds = .4f;
			TestEqual(TEXT("Explicit override"), Policy::ActiveWindow(*Clip, Override), .4f);
			if (bSkill)
			{
				const float Speed = Policy::BoundedRate(FMath::Clamp(Profile.UltimatePlaybackRate,
					Finish / 3.16f, Finish / 1.8f), Item, true, false);
				const float Duration = FMath::Max(1.8f, Finish / Speed);
				TestTrue(Clip->GetName() + TEXT(" ultimate window"), Duration >= 1.8f && Duration <= 3.2f && Speed <= 1.45f);
				AddInfo(FString::Printf(TEXT("%s launch %.3f finish %.3f rate %.2f gate %.3f"), *Clip->GetName(), Release, Finish, Speed, Duration));
			}
		};
		for (const auto& Entry : Profile.AttackSequence) Check(Entry, false);
		if (Profile.UltimateSequence.IsEmpty())
		{
			FEGActionClip Single;
			Single.Montage = Profile.SkillMontage;
			Check(Single, true);
		}
		for (const auto& Entry : Profile.UltimateSequence) Check(Entry, true);
	}
	TestTrue(TEXT("All playable forms and rotations"), Heroes >= 12 && Checked >= 60);
	return !HasAnyErrors();
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FEGAnimatedTick, TSharedPtr<FAnimatedAction>, Run, FAutomationTestBase*,
											   Test);

bool FEGAnimatedTick::Update()
{
	auto& F = Run->Session;
	F.World->Tick(LEVELTICK_All, .05f);
	++Run->Steps;
	if (Run->Active.IsValid() && Run->Active->IsActive() && Run->Steps < 500)
	{
		return false;
	}
	if (IsValid(Run->Unit))
	{
		TArray<USkeletalMeshComponent*> Parts;
		Run->Unit->GetComponents(Parts);
		for (auto* Part : Parts)
		{
			if (Part->IsVisible() && Part->GetAttachSocketName() != NAME_None)
			{
				const double Radius = Part->Bounds.SphereRadius;
				Test->AddInfo(FString::Printf(TEXT("%s: %s socket radius %.1f scale %.2f"), *Run->Label,
											  *GetNameSafe(Part->GetSkeletalMeshAsset()), Radius,
											  Part->GetComponentScale().GetMax()));
				Test->TestTrue(TEXT("Socket must not inherit source bone unit conversion twice"),
							   Radius > 0. && Radius < 1500.);
			}
		}
	}
	Test->TestTrue(Run->Label + TEXT(" ability finishes"), Run->Steps < 500);
	Test->TestTrue(Run->Label + TEXT(" typed montage notifies"), Run->Hits > 0);
	Test->TestEqual(Run->Label + TEXT(" exactly one authoritative release"), Run->Commits, 1);
	Test->TestTrue(Run->Label +
					   (Run->bHasAudioMarker ? TEXT(" audio marker resolved") : TEXT(" action sound resolved")),
				   Run->Sounds > 0);
	if (!Run->bUltimate)
	{
		Test->TestEqual(Run->Label + TEXT(" basic has no spoken line"), Run->Voices, 0);
	}
	Test->AddInfo(FString::Printf(TEXT("%s ticks=%d markers=%d releases=%d audio=%d voices=%d"), *Run->Label,
								  Run->Steps, Run->Hits, Run->Commits, Run->Sounds, Run->Voices));
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FEGAnimatedContract, "ElyGambit.Contract.Presentation.Montage",
								  EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FEGAnimatedContract::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	for (const FString Asset :
		 {TEXT("Hero_Elysia"), TEXT("Hero_Hua"), TEXT("Hero_CollapsedHua"), TEXT("Hero_Eden"), TEXT("Hero_Aponia"),
		  TEXT("Hero_Mobius"), TEXT("Hero_Pardo"), TEXT("Hero_Griseo"), TEXT("Hero_GriseoAdult"), TEXT("Hero_Sakura"),
		  TEXT("Hero_VillV"), TEXT("Hero_Human"), TEXT("Monster_Chest"), TEXT("Monster_Eye"), TEXT("Monster_Spore"),
		  TEXT("Monster_Flower"), TEXT("Boss_Corruption"), TEXT("Summon_Can"), TEXT("Summon_Knight")})
	{
		Names.Add(Asset + TEXT(".Basic"));
		Commands.Add(Names.Last());
		if (Asset.StartsWith(TEXT("Summon_")))
		{
			continue;
		}
		Names.Add(Asset + TEXT(".Ultimate"));
		Commands.Add(Names.Last());
	}
}

bool FEGAnimatedContract::RunTest(const FString& Params)
{
	auto Run = MakeShared<FAnimatedAction>();
	FString Id, Action;
	Params.Split(TEXT("."), &Id, &Action);
	if (!TestTrue(TEXT("Spawn and arm animated caster"), Run->Start(*this, Id, Action == TEXT("Ultimate"))))
	{
		return false;
	}
	ADD_LATENT_AUTOMATION_COMMAND(FEGAnimatedTick(Run, this));
	return true;
}
#endif
