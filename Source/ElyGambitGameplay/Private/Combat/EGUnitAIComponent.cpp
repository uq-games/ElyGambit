#include "Combat/EGUnitAIComponent.h"
#include "AbilitySystemComponent.h"
#include "Board/EGBoardNavigationSubsystem.h"
#include "Board/EGChessUnit.h"
#include "Combat/EGBattleSubsystem.h"
#include "EGGameplayTags.h"
#include "GAS/EGAttributeSet.h"
#include "Engine/World.h"

UEGUnitAIComponent::UEGUnitAIComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	bAutoActivate = false;
}

void UEGUnitAIComponent::Start(AEGChessUnit& Avatar)
{
	Stop();
	Self = &Avatar;
	Activate();
}

void UEGUnitAIComponent::Stop()
{
	if (Self.IsValid())
	{
		if (auto* Nav = GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>())
		{
			Nav->Stop(*Self.Get());
		}
	}
	NextDecision = 0.f;
	ForcedSeconds = 0.f;
	Self.Reset();
	Selected.Reset();
	Forced.Reset();
	Deactivate();
}

void UEGUnitAIComponent::ForceTarget(AEGChessUnit* Focus, float Duration)
{
	if (!Self.IsValid() || !IsValid(Focus) || Focus->Round() != Self->Round() || Focus->Team() == Self->Team() ||
		!Focus->CanBeTargeted() || Duration <= 0.f)
	{
		return;
	}
	Forced = Focus;
	ForcedSeconds = Duration;
	NextDecision = 0.f;
}

void UEGUnitAIComponent::Decide(UEGBattleSubsystem& Battle, float DeltaTime)
{
	auto* Unit = Self.Get();
	if (!Unit || !IsActive() || !Unit->IsFighting())
	{
		return;
	}
	ForcedSeconds -= DeltaTime;
	if (ForcedSeconds <= 0 || !Forced.IsValid() || !Forced->CanBeTargeted() ||
		!Unit->GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateControlTaunt))
	{
		Forced.Reset();
	}
	NextDecision -= DeltaTime;
	if (!Unit->CanAct() || NextDecision > 0.f)
	{
		return;
	}
	NextDecision = .075f;
	auto* Nav = GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>();
	auto* ASC = Unit->GetAbilitySystemComponent();
	if (ASC->HasMatchingGameplayTag(EGTags::Acting))
	{
		Nav->Stop(*Unit);
		return;
	}
	if (Nav->InTransit(*Unit))
	{
		// Finish the claimed edge before steering again, including when the focus dies mid-step.
		NextDecision = 0.f;
		return;
	}
	if (Forced.IsValid())
	{
		Selected = Forced;
	}
	if (!Selected.IsValid() || !Selected->CanBeTargeted() || Selected->Round() != Unit->Round())
	{
		Selected = Battle.Nearest(*Unit, Unit->Team() == EEGTeam::Allies ? EEGTeam::Enemies : EEGTeam::Allies);
	}
	auto* Focus = Selected.Get();
	const auto& Attributes = Unit->Attributes();
	if (!Forced.IsValid() && Unit->Spec().Definition->TargetPolicy == EEGTargetPolicy::InjuredAlly)
	{
		Focus = nullptr;
		float Lowest = 1.f;
		for (auto* Member : Battle.Team(Unit->Team()))
		{
			const float Fraction = Member->Attributes().GetHealth() / Member->Attributes().GetMaxHealth();
			if (Member != Unit && Member->CanBeTargeted() && Fraction < Lowest)
			{
				Focus = Member;
				Lowest = Fraction;
			}
		}
		Selected = Focus;
	}
	if (Focus)
	{
		Focus = Nav->Pursue(*Unit, *Focus, Forced.IsValid() || Focus->Team() == Unit->Team());
		Selected = Focus;
	}
	if (!Forced.IsValid() && Attributes.GetMaxMana() > 0 && Attributes.GetMana() >= Attributes.GetMaxMana() &&
		!ASC->HasMatchingGameplayTag(EGTags::ControlSilence) &&
		ASC->TryActivateAbilitiesByTag(FGameplayTagContainer(EGTags::Ultimate), false))
	{
		return;
	}
	if (!Focus)
	{
		Nav->Stop(*Unit);
		return;
	}
	if (!Nav->InAttackRange(*Unit, *Focus))
	{
		return;
	}
	Nav->Stop(*Unit);
	Unit->Face(Nav->Contact(*Unit, *Focus));
	if (!ASC->HasMatchingGameplayTag(EGTags::StateDisarmed))
	{
		ASC->TryActivateAbilitiesByTag(FGameplayTagContainer(EGTags::BasicAttack), false);
	}
}
