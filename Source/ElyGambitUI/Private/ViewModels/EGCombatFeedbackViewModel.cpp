#include "ViewModels/EGCombatFeedbackViewModel.h"

#include "AbilitySystemComponent.h"
#include "Board/EGChessUnit.h"
#include "Combat/EGBattleSubsystem.h"
#include "Components/SkeletalMeshComponent.h"
#include "Combat/EGCombatResolution.h"
#include "EGGameConfigDataAsset.h"
#include "EGGameplayTags.h"
#include "Engine/World.h"
#include "GAS/EGAttributeSet.h"
#include "Layout/EGViewModelSubsystem.h"
#include "Run/EGEconomySubsystem.h"
#include "Run/EGRunDirectorSubsystem.h"
#include "ViewModels/EGViewText.h"

namespace
{
	// 263 ms rise, 402 ms steady, 210 ms fade at normal speed. Clock freezes with the world.
	constexpr double Duration = .875;
	constexpr double BatchWindow = .10;
	constexpr double VolleyWindow = .55;
	static_assert(VolleyWindow < Duration * .76);
	constexpr int32 MaxValues = 80;

	FVector HeadPosition(const AEGChessUnit& Unit)
	{
		const auto& Profile = Unit.Spec().Definition->PresentationProfile;
		const float Height = Profile.VitalsAnchorHeight > 0.f ? Profile.VitalsAnchorHeight : Profile.PresentationHeight;
		return Unit.GroundPosition() + FVector::UpVector * Height;
	}

	FText EffectLabel(const UAbilitySystemComponent& ASC)
	{
		if (ASC.HasMatchingGameplayTag(EGTags::StateReviving))
		{
			return NSLOCTEXT("EGStatus", "Revive", "复苏");
		}
		if (ASC.HasMatchingGameplayTag(EGTags::ControlFreeze))
		{
			return NSLOCTEXT("EGStatus", "Freeze", "冻结");
		}
		if (ASC.HasMatchingGameplayTag(EGTags::ControlStun))
		{
			return NSLOCTEXT("EGStatus", "Stun", "眩晕");
		}
		if (ASC.HasMatchingGameplayTag(EGTags::StateInvulnerable))
		{
			return NSLOCTEXT("EGStatus", "Immune", "无敌");
		}
		if (ASC.HasMatchingGameplayTag(EGTags::ControlSilence))
		{
			return NSLOCTEXT("EGStatus", "Silence", "沉默");
		}
		if (ASC.HasMatchingGameplayTag(EGTags::StateControlTaunt))
		{
			return NSLOCTEXT("EGStatus", "Taunt", "嘲讽");
		}
		if (ASC.HasMatchingGameplayTag(EGTags::StateControlRoot))
		{
			return NSLOCTEXT("EGStatus", "Root", "禁锢");
		}
		if (ASC.HasMatchingGameplayTag(EGTags::StateDisarmed))
		{
			return NSLOCTEXT("EGStatus", "Disarm", "缴械");
		}
		return FText::GetEmpty();
	}
} // namespace

bool FEGFloatingValue::SameChannel(const FEGFloatingValue& Next) const
{
	return Subject == Next.Subject && Kind == Next.Kind && bCritical == Next.bCritical &&
		   bHeavy == Next.bHeavy && bConcentrated == Next.bConcentrated;
}

double FEGFloatingValue::ReleaseAt() const
{
	// Periodic skill pulses can be half a second apart. Reuse their own
	// column after the .263 s rise and a readable pause. Longer running
	// focus totals still need their full accumulation window.
	const double Hold = !bConcentrated && Kind == EEGFeedbackKind::Skill && !bHeavy && !bCritical ? .47 : .605;
	return FMath::Max(Birth + Hold, LastPulse + .23);
}

bool FEGFloatingValue::CanYieldTo(const FEGFloatingValue& Next) const
{
	// A fresh pulse may replace the previous readout only after it has risen,
	// held, and displayed its final amount. Keep other types on separate tracks.
	return SameChannel(Next) && Next.Birth >= ReleaseAt();
}

bool FEGFloatingValue::TryCombine(const FEGFloatingValue& Next, float MaxHealth)
{
	if (!SameChannel(Next) || Next.Birth < FMath::Max(Birth, LastPulse))
	{
		return false;
	}
	const double Age = Next.Birth - Birth;
	if (Age > BatchWindow && (!bConcentrated || Age > VolleyWindow ||
		!Anchor.Equals(Next.Anchor, 60.)))
	{
		return false;
	}
	LastPulse = Next.Birth;
	Amount += Next.Amount;
	Number = FMath::RoundToInt(Amount);
	if (Kind == EEGFeedbackKind::Strike || Kind == EEGFeedbackKind::Skill || Kind == EEGFeedbackKind::Received)
	{
		Intensity = FMath::Clamp((Amount / FMath::Max(1.f, MaxHealth) - .12f) * 4.f, 0.f, 1.f);
	}
	return true;
}

void UEGCombatFeedbackViewModel::Connect()
{
	Session().Battle().OnCombatResolved.AddUObject(this, &ThisClass::Resolve);
}

void UEGCombatFeedbackViewModel::Disconnect()
{
	Session().Battle().OnCombatResolved.RemoveAll(this);
	Reset();
}

void UEGCombatFeedbackViewModel::Reset()
{
	Meters.Reset();
	Hits.Reset();
	Numbers.Reset();
	bHadValues = false;
	ActiveRound.Invalidate();
	UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(Meters);
	UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(Hits);
}

void UEGCombatFeedbackViewModel::BeginRound(FGuid RoundId)
{
	if (RoundId == ActiveRound)
	{
		return;
	}
	Hits.Reset();
	Numbers.Reset();
	ActiveRound = RoundId;
}

void UEGCombatFeedbackViewModel::Update()
{
	auto& Battle = Session().Battle();
	Meters.Reset();
	if (Session().Director().Phase() == EEGRunPhase::Combat)
	{
		BeginRound(Battle.RoundId());
		for (const AEGChessUnit* Unit : Battle.Units())
		{
			Sample(Unit, true);
		}
	}
	else if (Session().Director().Phase() == EEGRunPhase::Settlement)
	{
		// Allow the last hit to finish its existing flight. Do not sample frozen vitals.
		if (Session().Director().SettlementElapsed() >= Duration) BeginRound(FGuid());
	}
	else
	{
		BeginRound(FGuid());
		for (const auto* Unit : Session().Economy().BoardUnits())
		{
			Sample(Unit, false);
		}
		for (const AEGChessUnit* Unit : Battle.PreviewUnits())
		{
			Sample(Unit, false);
		}
	}
	UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(Meters);
	const double Now = Session().GetWorld()->GetTimeSeconds();
	Numbers.Flush(Hits, Now);
	if (!bHadValues && Hits.IsEmpty())
	{
		return;
	}
	Hits.RemoveAll([Now](const FEGFloatingValue& Item) { return Now - Item.Birth >= Duration; });
	for (auto& Value : Hits)
	{
		Value.Progress = FMath::Clamp((Now - Value.Birth) / Duration, 0., 1.);
	}
	bHadValues = !Hits.IsEmpty();
	UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(Hits);
}

void UEGCombatFeedbackViewModel::Sample(const AEGChessUnit* Unit, bool bCombat)
{
	if (!IsValid(Unit) || Unit->IsHidden() || !Unit->Spec().Definition || (bCombat && !Unit->IsFighting()) ||
		(!bCombat && Unit->Mode() != EEGUnitMode::Preparation))
	{
		return;
	}
	const auto& Info = Unit->Spec();
	auto& Value = Meters.AddDefaulted_GetRef();
	Value.Id = Unit->Id();
	Value.Anchor = HeadPosition(*Unit);
	const auto& Rig = Info.Definition->PresentationProfile;
	const auto* Body = Unit->GetMesh();
	if (bCombat && Body && !Rig.VitalsBone.IsNone() && Body->DoesSocketExist(Rig.VitalsBone))
	{
		Value.Face = Body->GetSocketLocation(Rig.VitalsBone);
		Value.Top = Value.Face.GetValue() + FVector::UpVector * (132. * Rig.BoardModelScale);
	}
	else if (bCombat && Info.Definition->Role != EEGUnitRole::Device)
	{
		Value.Face = Unit->GroundPosition() + FVector::UpVector * (.83 * Rig.PresentationHeight);
	}
	Value.Level = Info.Level;
	Value.bAlly = Unit->Team() == EEGTeam::Allies;
	Value.bAwakened = Info.bAwakened;
	if (bCombat)
	{
		const auto& Stats = Unit->Attributes();
		Value.Life = EGView::Ratio(Stats.GetHealth(), Stats.GetMaxHealth());
		Value.Mana = EGView::Ratio(Stats.GetMana(), Stats.GetMaxMana());
		Value.Shield = EGView::Ratio(Stats.GetShield(), Stats.GetMaxHealth());
		const auto* ASC = Unit->GetAbilitySystemComponent();
		Value.State = EffectLabel(*ASC);
		if (Info.OwnerId.IsValid() && ASC->HasMatchingGameplayTag(EGTags::StateMounted))
		{
			Value.RiderId = Info.OwnerId;
		}
	}
	else
	{
		Value.Life = 1.f;
		Value.Mana = Info.Definition->Role == EEGUnitRole::Hero && Info.Stats.MaxMana > 0.f
						 ? EGGameData::Balance().InitialHeroMana
						 : 0.f;
	}
}

void UEGCombatFeedbackViewModel::Resolve(AEGChessUnit& Source, AEGChessUnit& Target, const FEGCombatResolution& Result)
{
	if (Session().IsClosing() || !Result.RoundId.IsValid() || Result.RoundId != Session().Battle().RoundId() ||
		!IsValid(&Target) || !Target.Spec().Definition || Target.Id() != Result.TargetId)
	{
		return;
	}
	BeginRound(Result.RoundId);
	if (Result.bEvaded)
	{
		AddValue(Target, EEGFeedbackKind::Evade, 0.f);
	}
	if (Result.HealthLoss > 0.f)
	{
		const auto Kind = Target.Team() == EEGTeam::Allies ? EEGFeedbackKind::Received
						  : Result.bSkill				   ? EEGFeedbackKind::Skill
														   : EEGFeedbackKind::Strike;
		AddValue(Target, Kind, Result.HealthLoss, &Result);
	}
	if (Result.Absorbed + Result.BarrierLoss > 0.f)
	{
		AddValue(Target, EEGFeedbackKind::Shield, Result.Absorbed + Result.BarrierLoss);
	}
	if (Result.Healing > 0.f)
	{
		AddValue(Target, EEGFeedbackKind::Healing, Result.Healing);
	}
}

void UEGCombatFeedbackViewModel::AddValue(const AEGChessUnit& Target, EEGFeedbackKind Kind, float Amount,
										   const FEGCombatResolution* Damage)
{
	FEGFloatingValue Pulse;
	Pulse.Subject = Target.Id();
	Pulse.Kind = Kind;
	Pulse.Amount = Amount;
	Pulse.Number = FMath::RoundToInt(Amount);
	Pulse.Birth = Session().GetWorld()->GetTimeSeconds();
	Pulse.Anchor = HeadPosition(Target);
	Pulse.bCritical = Damage && Damage->bCritical;
	Pulse.bHeavy = Damage && Damage->bHeavy;
	Pulse.bConcentrated = Target.Spec().Definition->Role == EEGUnitRole::Boss &&
						  (Damage || Kind == EEGFeedbackKind::Shield);
	const float MaxHP = FMath::Max(1.f, Target.Attributes().GetMaxHealth());
	Pulse.Intensity = Damage ? FMath::Clamp((Amount / MaxHP - .12f) * 4.f, 0.f, 1.f) : 0.f;
	Numbers.Push(Hits, Pulse, MaxHP);
}

void FEGNumberQueue::Reset()
{
	Waiting.Reset();
	Sequence = 0;
}

void FEGNumberQueue::Flush(TArray<FEGFloatingValue>& Hits, double Now)
{
	for (int32 I = 0; I < Waiting.Num();)
	{
		if (Now < Waiting[I].Ready)
		{
			++I;
			continue;
		}
		const int32 Prior = Waiting[I].Prior;
		Hits.RemoveAll([Prior](const FEGFloatingValue& Item) { return Item.Seed == Prior; });
		auto Pulse = Waiting[I].Total;
		Pulse.Birth = Now;
		Launch(Hits, Pulse);
		Waiting.RemoveAt(I, 1, EAllowShrinking::No);
	}
}

void FEGNumberQueue::Push(TArray<FEGFloatingValue>& Hits, FEGFloatingValue Pulse, float MaxHP)
{
	if (Pulse.bConcentrated)
	{
		Flush(Hits, Pulse.Birth);
		for (auto& Pending : Waiting)
			if (Pending.Total.TryCombine(Pulse, MaxHP)) return;
	}
	bool bAssigned = false;
	for (int32 I = Hits.Num() - 1; I >= 0; --I)
	{
		auto& Existing = Hits[I];
		if (Pulse.Birth - Existing.Birth > Duration) break;
		if (Existing.Subject != Pulse.Subject) continue;
		if (Existing.TryCombine(Pulse, MaxHP)) return;
		if (Existing.CanYieldTo(Pulse))
		{
			Hits.RemoveAt(I, 1, EAllowShrinking::No);
			continue;
		}
		// Same victim, same tier, same place. If a late pellet just
		// updated the amount, accumulate the next volley separately for
		// at most .23 world seconds, then re-use the channel in place.
		if (Pulse.bConcentrated && Existing.SameChannel(Pulse) &&
			Pulse.Birth > Existing.Birth + VolleyWindow && Existing.Anchor.Equals(Pulse.Anchor, 60.) &&
			Waiting.Num() < MaxValues)
		{
			Waiting.Add(FPending{Existing.Seed, Existing.ReleaseAt(), Pulse});
			return;
		}
		if (!bAssigned)
		{
			Pulse.Lane = (Existing.Lane + 1) % 3;
			bAssigned = true;
		}
	}
	Launch(Hits, Pulse);
}

void FEGNumberQueue::Launch(TArray<FEGFloatingValue>& Hits, FEGFloatingValue Pulse)
{
	if (Hits.Num() >= MaxValues)
	{
		Hits.RemoveAt(0, 1, EAllowShrinking::No);
	}
	Pulse.Seed = int32(++Sequence);
	Hits.Add(Pulse);
}
