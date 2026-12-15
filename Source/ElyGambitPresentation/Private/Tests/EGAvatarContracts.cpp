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

		bool Start(FAutomationTestBase& Test, FString Asset, bool bSkill)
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
