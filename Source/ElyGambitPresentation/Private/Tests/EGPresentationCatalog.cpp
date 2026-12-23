#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/EGBossArena.h"

#include "Abilities/GA_VillV.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimMontage.h"
#include "Animation/Skeleton.h"
#include "Components/SkeletalMeshComponent.h"
#include "EGAssetReferences.h"
#include "Engine/SkeletalMesh.h"
#include "NiagaraSystem.h"
#include "Presentation/EGAvatarComponent.h"
#include "Presentation/EGCombatCue.h"
#include "Presentation/EGCombatAnimInstance.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGCueCatalogContract, "ElyGambit.Contract.Presentation.NiagaraCatalog",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGCueCatalogContract::RunTest(const FString&)
{
	auto* Manager = UAbilitySystemGlobals::Get().GetGameplayCueManager();
	auto* Set = Manager ? Manager->GetRuntimeCueSet() : nullptr;
	if (!TestNotNull(TEXT("GameplayCue library"), Set))
	{
		return false;
	}
	TSet<FGameplayTag> Observed;
	TSet<UNiagaraSystem*> Effects;
	int32 Loops = 0;
	for (const auto& Entry : Set->GameplayCueData)
	{
		const FName ObjectName = Entry.GameplayCueNotifyObj.GetAssetFName();
		if (!ObjectName.ToString().StartsWith(TEXT("GCN_")))
		{
			continue;
		}
		auto* Class = Cast<UClass>(Entry.GameplayCueNotifyObj.TryLoad());
		if (!TestNotNull(*ObjectName.ToString(), Class))
		{
			continue;
		}
		const auto* Burst = Cast<UEGCombatBurst>(Class->GetDefaultObject());
		const auto* Zone = Cast<AEGCombatZone>(Class->GetDefaultObject());
		if (!TestTrue(ObjectName.ToString() + TEXT(" cue base"), Burst || Zone))
		{
			continue;
		}
		const auto& Appearance = Burst ? Burst->Appearance : Zone->Appearance;
		const auto Tag = Entry.GameplayCueTag;
		TestTrue(ObjectName.ToString() + TEXT(" unique registered cue"), Tag.IsValid() && !Observed.Contains(Tag));
		TestTrue(ObjectName.ToString() + TEXT(" Niagara profile"),
				 Appearance.System && Appearance.Lifetime > 0.f && FMath::IsFinite(Appearance.Scale) &&
					 Appearance.Scale > 0.f && Appearance.ReferenceRadius >= 0.f);
		if (Zone)
		{
			++Loops;
		}
		Observed.Add(Tag);
		Effects.Add(Appearance.System.Get());
	}
	TestTrue(TEXT("Burst and loop coverage"), Observed.Num() >= 140 && Effects.Num() >= 106 && Loops >= 7);
	AddInfo(FString::Printf(TEXT("Validated %d notifications / %d continuous / %d distinct systems"), Observed.Num(),
							Loops, Effects.Num()));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGEffectBindings, "ElyGambit.Contract.Presentation.EffectBindings",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGEffectBindings::RunTest(const FString&)
{
	auto* Manager = UAbilitySystemGlobals::Get().GetGameplayCueManager();
	auto* Set = Manager ? Manager->GetRuntimeCueSet() : nullptr;
	if (!TestNotNull(TEXT("Cue set"), Set)) return false;
	int32 Flights = 0, Beams = 0, WeaponEffects = 0;
	bool bAlternate = false;
	TSet<UNiagaraSystem*> Dedicated;
	for (const auto& Entry : Set->GameplayCueData)
	{
		const FString Name = Entry.GameplayCueTag.ToString();
		if (!Name.StartsWith(TEXT("GameplayCue.Hero.")) && !Name.StartsWith(TEXT("GameplayCue.Boss.")) &&
			Entry.GameplayCueTag != EGTags::GameplayCueCombatDeath) continue;
		auto* Class = Cast<UClass>(Entry.GameplayCueNotifyObj.TryLoad());
		if (!TestNotNull(Name, Class)) continue;
		const auto* Burst = Cast<UEGCombatBurst>(Class->GetDefaultObject());
		const auto* Zone = Cast<AEGCombatZone>(Class->GetDefaultObject());
		if (!TestTrue(Name, Burst || Zone)) continue;
		const auto& Look = Burst ? Burst->Appearance : Zone->Appearance;
		if (!TestNotNull(Name, Look.System.Get())) continue;
		if (Entry.GameplayCueTag == EGTags::GameplayCueCombatDeath)
		{
			bAlternate = Look.AlliedSystem && Look.AlliedSystem != Look.System;
			TestTrue(TEXT("Allied star dust and enemy dissolve"), bAlternate &&
				Look.System->GetFName() == TEXT("NS_CorruptionDissolve") &&
				Look.AlliedSystem->GetFName() == TEXT("NS_Allies_StellarFarewell"));
			continue;
		}
		TestFalse(Name + TEXT(" reused system"), Dedicated.Contains(Look.System.Get()));
		Dedicated.Add(Look.System.Get());
		if (Name == TEXT("GameplayCue.Hero.Griseo.Bubble"))
			TestTrue(Name + TEXT(" bubble state"), Look.WhileActive == EGTags::StateBubble && Look.bFollow);
		if (Name == TEXT("GameplayCue.Hero.CollapsedHua.Shield"))
			TestTrue(Name + TEXT(" phoenix state"), Look.WhileActive == EGTags::StatePhoenixGuard && Look.bFollow);
		if (Name == TEXT("GameplayCue.Boss.Corruption.Barrier"))
			TestTrue(Name + TEXT(" divider"), Look.WhileActive == EGTags::StateBossBarrier &&
				Look.Origin == EEGEffectOrigin::Board && Look.ReferenceRadius > 0.f);
		const bool bFlight = Look.Origin == EEGEffectOrigin::Flight;
		const bool bBeam = Look.Origin == EEGEffectOrigin::Beam;
		if (bFlight || bBeam)
		{
			Flights += bFlight;
			Beams += bBeam;
			const FNiagaraVariableBase Param(FNiagaraTypeDefinition::GetVec3Def(),
				bFlight ? FName(TEXT("User.Flight")) : FName(TEXT("User.BeamOffset")));
			TestTrue(Name + TEXT(" typed motion vector"), Look.bFollow &&
				Look.System->GetExposedParameters().FindParameterOffset(Param) != nullptr);
		}
		if (Look.Origin == EEGEffectOrigin::Weapon)
		{
			++WeaponEffects;
			TestTrue(Name + TEXT(" mesh anchor"), !Look.Sockets.IsEmpty() && !Look.Sockets.Contains(NAME_None));
		}
		if (Name == TEXT("GameplayCue.Hero.VillV.Basic") || Name == TEXT("GameplayCue.Hero.VillV.Burst"))
			TestTrue(Name + TEXT(" sequential muzzles"), Look.Sockets == TArray<FName>{TEXT("FirePoint1"), TEXT("FirePoint2"), TEXT("FirePoint3")});
		if (Name == TEXT("GameplayCue.Hero.VillV.MainMuzzle") || Name == TEXT("GameplayCue.Hero.VillV.Cannon"))
			TestTrue(Name + TEXT(" cannon muzzle"), Look.Sockets == TArray<FName>{TEXT("CannonFire")});
	}
	TestTrue(TEXT("Distinct hero, summon and boss effects plus team-specific death"), Dedicated.Num() >= 99 && bAlternate);
	TestTrue(TEXT("Socket, ballistic and linked effects"), WeaponEffects >= 17 && Flights >= 14 && Beams >= 2);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGDoubleSeatContract, "ElyGambit.Contract.Presentation.MountedParts",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

namespace
{
	struct FSeatTest
	{
		FEGBossArena Arena;
		TWeakObjectPtr<AEGChessUnit> Rider;
		TSharedPtr<FStreamableHandle> Animations;
		int32 First = INDEX_NONE;
		int32 Ticks = 0;
		TWeakObjectPtr<AEGVillVEmplacement> Selected;
	};
} // namespace

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FEGTickSeat, TSharedPtr<FSeatTest>, Run, FAutomationTestBase*, Test);

bool FEGTickSeat::Update()
{
	auto& F = Run->Arena;
	// A skeletal mesh can evaluate its pose only once per engine frame. Boarding also
	// happens in the simulation after the animation tick. Sample on the next update.
	F.World->Tick(LEVELTICK_All, .05f);
	auto* Rider = Run->Rider.Get();
	auto* Pilot = Rider ? UGA_VillV_Pilot::Get(*Rider) : nullptr;
	if (!Test->TestNotNull(TEXT("Active pilot"), Pilot))
	{
		return true;
	}
	if (++Run->Ticks > 100)
	{
		Test->AddError(TEXT("Mount did not complete"));
		return true;
	}
	auto* Device = Pilot->Mount();
	if (!Device || Device != Run->Selected.Get())
	{
		Run->Selected = Device;
		return false;
	}
	const auto* Definition = Rider->Spec().Definition.Get();
	const auto* Rules = Definition->AbilitySet.Get();
	const FGameplayTag Tag = Device->IsCannon() ? EGTags::StateSecondSeat : EGTags::StateFirstSeat;
	const auto* SeatPose = Definition->PresentationProfile.Motions.FindByPredicate(
		[&](const auto& Entry) { return Entry.Pose == EEGAvatarPose::Idle && Entry.RequiredState == Tag; });
	const auto* Graph = Cast<UEGCombatAnimInstance>(Rider->GetMesh()->GetAnimInstance());
	const FString Label = Tag.ToString();
	if (!Test->TestTrue(Label + TEXT(" passive authored"), SeatPose && SeatPose->Passive.IsValid()) ||
		!Test->TestNotNull(Label + TEXT(" combat graph"), Graph) ||
		!Test->TestNotNull(Label + TEXT(" ability set"), Rules))
	{
		return true;
	}
	Test->TestTrue(Label + TEXT(" GE granted"), Rider->GetAbilitySystemComponent()->HasMatchingGameplayTag(Tag));
	Test->TestEqual(Label + TEXT(" idle clip"), GetNameSafe(Graph->IdleClip), GetNameSafe(SeatPose->Passive.Get()));
	Test->TestEqual(Label + TEXT(" sampled clip"), GetNameSafe(Graph->PassiveClip),
					GetNameSafe(SeatPose->Passive.Get()));
	Test->AddInfo(Label + TEXT(" seated ") + GetNameSafe(Graph->PassiveClip));
	const auto& DeviceProfile = Device->Spec().Definition->PresentationProfile;
	for (auto* Clip : {DeviceProfile.Entrance.Get(), DeviceProfile.AttackAnimation.Get()})
	{
		Test->TestTrue(Label + TEXT(" deployment and recoil match this mechanical rig"),
					   Clip && Clip->GetSkeleton()->IsCompatibleMesh(Device->GetMesh()->GetSkeletalMeshAsset()));
	}
	auto* Victim = F.Battle->Nearest(*Device, EEGTeam::Enemies);
	if (!Test->TestNotNull(Label + TEXT(" live target"), Victim))
	{
		return true;
	}
	Device->Fire(*Rider, *Victim, *Rules, 1.f, false);
	const auto* Recoil = Device->GetMesh()->GetAnimInstance()->GetCurrentActiveMontage();
	Test->TestTrue(Label + TEXT(" shot started the correct recoil montage"),
				   Recoil && !Recoil->SlotAnimTracks.IsEmpty() &&
					   !Recoil->SlotAnimTracks[0].AnimTrack.AnimSegments.IsEmpty() &&
					   Recoil->SlotAnimTracks[0].AnimTrack.AnimSegments[0].GetAnimReference() ==
						   DeviceProfile.AttackAnimation.Get());
	if (Run->First != INDEX_NONE)
	{
		Test->TestTrue(TEXT("Second device selected"), Pilot->Seat() != Run->First);
		return true;
	}
	Run->First = Pilot->Seat();
	if (!Test->TestTrue(TEXT("Disembark"), Pilot->Switch()))
	{
		return true;
	}
	Test->TestFalse(TEXT("Previous idle pose revoked immediately"),
					Rider->GetAbilitySystemComponent()->HasMatchingGameplayTag(Tag));
	return false;
}

bool FEGDoubleSeatContract::RunTest(const FString&)
{
	auto Run = MakeShared<FSeatTest>();
	auto& F = Run->Arena;
	auto* Rider = F.WithHero(TEXT("VillV"));
	if (!TestNotNull(TEXT("Pilot"), Rider))
	{
		return false;
	}
	Run->Rider = Rider;
	F.HoldAI();
	auto Participants = F.Battle->FindSummonsByTag(Rider->Id());
	if (!TestEqual(TEXT("Two mounted parts"), Participants.Num(), 2))
	{
		return false;
	}
	Participants.Add(Rider);
	TSet<FSoftObjectPath> Animations;
	for (auto* Unit : Participants)
	{
		EGAssetReferences::CollectStruct(Unit->Spec().Definition->PresentationProfile, Animations);
	}
	Run->Animations = UAssetManager::GetStreamableManager().RequestSyncLoad(Animations.Array());
	if (!Run->Animations)
	{
		return false;
	}
	for (auto* Unit : Participants)
	{
		if (!TestTrue(TEXT("Part AnimGraph connected"), UEGAvatarComponent::Observe(*Unit)->Ready()))
		{
			return false;
		}
	}
	ADD_LATENT_AUTOMATION_COMMAND(FEGTickSeat(Run, this));
	return true;
}
#endif
