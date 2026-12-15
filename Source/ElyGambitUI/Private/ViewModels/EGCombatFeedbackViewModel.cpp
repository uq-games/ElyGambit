#include "ViewModels/EGCombatFeedbackViewModel.h"

#include "AbilitySystemComponent.h"
#include "Board/EGChessUnit.h"
#include "Combat/EGBattleSubsystem.h"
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
	constexpr double Duration = .88;
	constexpr double BatchWindow = .12;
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
	if (!bHadValues && Hits.IsEmpty())
	{
		return;
	}
	const double Now = Session().GetWorld()->GetTimeSeconds();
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
	Value.Level = Info.Level;
	Value.bAlly = Unit->Team() == EEGTeam::Allies;
	Value.bAwakened = Info.bAwakened;
	if (bCombat)
	{
		const auto& Stats = Unit->Attributes();
		Value.Life = EGView::Ratio(Stats.GetHealth(), Stats.GetMaxHealth());
		Value.Mana = EGView::Ratio(Stats.GetMana(), Stats.GetMaxMana());
		Value.Shield = EGView::Ratio(Stats.GetShield(), Stats.GetMaxHealth());
		Value.State = EffectLabel(*Unit->GetAbilitySystemComponent());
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
		AddValue(Target, Kind, Result.HealthLoss);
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

void UEGCombatFeedbackViewModel::AddValue(const AEGChessUnit& Target, EEGFeedbackKind Kind, float Amount)
{
	const double Now = Session().GetWorld()->GetTimeSeconds();
	int32 Lane = 0;
	bool bAssigned = false;
	for (int32 I = Hits.Num() - 1; I >= 0; --I)
	{
		auto& Existing = Hits[I];
		if (Now - Existing.Birth >= Duration * .56)
		{
			break;
		}
		if (Existing.Subject != Target.Id())
		{
			continue;
		}
		if (Existing.Kind == Kind && Now - Existing.Birth <= BatchWindow)
		{
			Existing.Amount += Amount;
			Existing.Number = FMath::RoundToInt(Existing.Amount);
			return;
		}
		if (!bAssigned)
		{
			Lane = (Existing.Lane + 1) % 3;
			bAssigned = true;
		}
	}
	if (Hits.Num() >= MaxValues)
	{
		Hits.RemoveAt(0, 1, EAllowShrinking::No);
	}
	auto& Value = Hits.AddDefaulted_GetRef();
	Value.Subject = Target.Id();
	Value.Kind = Kind;
	Value.Amount = Amount;
	Value.Number = FMath::RoundToInt(Amount);
	Value.Birth = Now;
	Value.Anchor = HeadPosition(Target);
	Value.Lane = Lane;
}
