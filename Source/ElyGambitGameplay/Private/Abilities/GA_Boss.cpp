#include "Abilities/GA_Boss.h"

#include "Abilities/EGBossPhaseComponent.h"
#include "Abilities/Tasks/AbilityTask_WaitDelay.h"
#include "AbilitySystemComponent.h"
#include "Board/EGBoardNavigationSubsystem.h"
#include "Board/EGChessBoard.h"
#include "Board/EGChessUnit.h"
#include "Combat/EGBattleSubsystem.h"
#include "EGGameConfigDataAsset.h"
#include "EGGameplayTags.h"
#include "Engine/World.h"
#include "GAS/EGAttributeSet.h"
#include "GAS/EGCombatEffects.h"

void UGA_Boss_Phases::BeginPassive()
{
	Machine = NewObject<UEGBossPhaseComponent>(Unit(), NAME_None, RF_Transient);
	Machine->RegisterComponent();
	Machine->Start(TEGWriteKey<UGA_Boss_Phases>(), *Parameters());
	Track(*Unit(),
		  FEGCombatEffects::State(*Unit(), *Unit(), EGTags::StateControlImmune, UGameplayEffect::INFINITE_DURATION));
}

void UGA_Boss_Phases::EndPassive()
{
	if (IsValid(Machine))
	{
		Machine->Stop();
		Machine->DestroyComponent();
	}
	Machine = nullptr;
}

bool UGA_Boss_Pulse::CanStart(const AEGChessUnit& Actor) const
{
	const auto* Phase = Actor.FindComponentByClass<UEGBossPhaseComponent>();
	return Phase && Phase->Life() == EEGBossLife::First && !Phase->PulsePending();
}

void UGA_Boss_Pulse::Release(AEGChessUnit& Actor, AEGChessUnit* Victim)
{
	auto* Phase = Actor.FindComponentByClass<UEGBossPhaseComponent>();
	const auto* Grid = GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->Board();
	if (!Phase || Phase->Life() != EEGBossLife::First || !Grid)
	{
		return;
	}
	auto* Field = Battle()->SpawnObject<AEGDamageField>(Actor, AimPoint());
	if (!Field)
	{
		return;
	}
	Phase->RememberPulse(*Field);
	Field->Configure(Param(TEXT("FirstPulseWarningSeconds")), 1.f, 1,
					 Grid->CellWidth * Param(TEXT("FirstPulseRadiusCells")),
					 FEGDamageRequest(EGTags::DamageTypeUltimate, Param(TEXT("FirstPulseDamageMultiplier"))),
					 CueFor(TEXT("Pulse")), CueFor(TEXT("Impact")));
}

UGA_Boss_Invocation::UGA_Boss_Invocation()
{
	ActivationRequiredTags.AddTag(EGTags::StateBossPhase2);
	ActivationOwnedTags.AddTag(EGTags::StateActingCast);
	ActivationOwnedTags.AddTag(EGTags::Casting);
	ActivationBlockedTags.AddTag(EGTags::Acting);
	ActivationBlockedTags.AddTag(EGTags::ControlSilence);
}

bool UGA_Boss_Invocation::CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
											 const FGameplayTagContainer* SourceTags,
											 const FGameplayTagContainer* TargetTags,
											 FGameplayTagContainer* Failures) const
{
	const auto* Actor = Info ? Cast<AEGChessUnit>(Info->AvatarActor.Get()) : nullptr;
	const auto* Phase = Actor ? Actor->FindComponentByClass<UEGBossPhaseComponent>() : nullptr;
	return Phase && Actor->CanAct() && Phase->Ready(Action) &&
		   Super::CanActivateAbility(Handle, Info, SourceTags, TargetTags, Failures);
}

void UGA_Boss_Invocation::ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
										  FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Trigger)
{
	ActiveRound = Unit()->Round();
	auto* Target = Battle()->Nearest(*Unit(), OpposingTeam());
	auto* Phase = Unit()->FindComponentByClass<UEGBossPhaseComponent>();
	if (!Target || !Phase || !InRound() || !CommitAbility(Handle, Info, Activation))
	{
		EndAbility(Handle, Info, Activation, false, true);
		return;
	}
	GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->Stop(*Unit());
	Center = Target->GroundPosition();
	Unit()->Face(Center);
	const float Delay = Warn(*Phase);
	if (!InRound())
	{
		return;
	}
	auto* Warning = UAbilityTask_WaitDelay::WaitDelay(this, FMath::Max(.01f, Delay));
	Warning->OnFinish.AddDynamic(this, &UGA_Boss_Invocation::Impact);
	Warning->ReadyForActivation();
}

void UGA_Boss_Invocation::Impact()
{
	if (!InRound())
	{
		return;
	}
	auto* Phase = Unit()->FindComponentByClass<UEGBossPhaseComponent>();
	if (Phase && Phase->Life() == EEGBossLife::Second)
	{
		Phase->Completed(Action);
		Resolve(*Phase);
	}
	if (IsActive())
	{
		EndAbility(GetCurrentAbilitySpecHandle(), GetCurrentActorInfo(), GetCurrentActivationInfo(), false, false);
	}
}

void UGA_Boss_Invocation::EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
									 FGameplayAbilityActivationInfo Activation, bool bReplicate, bool bCancelled)
{
	if (WarningRecipients.IsEmpty())
	{
		if (auto* Actor = Unit(); Actor && Actor->Round() == ActiveRound)
		{
			FEGCombatEffects::EndCue(*Actor, ActiveZone);
		}
	}
	else
	{
		for (const auto& Ref : WarningRecipients)
		{
			if (auto* Recipient = Ref.Get(); Recipient && Recipient->Round() == ActiveRound)
			{
				FEGCombatEffects::EndCue(*Recipient, ActiveZone);
			}
		}
		WarningRecipients.Reset();
	}
	ActiveZone = FGameplayTag();
	ActiveRound.Invalidate();
	Super::EndAbility(Handle, Info, Activation, bReplicate, bCancelled);
}

UGA_Boss_Spread::UGA_Boss_Spread()
{
	Action = EGTags::AbilitySpread;
	SetAssetTags(FGameplayTagContainer(Action));
}

float UGA_Boss_Spread::Warn(UEGBossPhaseComponent& Phase)
{
	Radius =
		GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->Board()->CellWidth * Param(TEXT("SpreadRadiusCells"));
	const auto Tag = CueFor(TEXT("Spread"));
	if (FEGCombatEffects::StartCue(*Unit(), Tag, *this, Center, Radius))
	{
		ActiveZone = Tag;
	}
	return Param(TEXT("SpreadWarningSeconds"));
}

void UGA_Boss_Spread::Resolve(UEGBossPhaseComponent& Phase)
{
	FEGCombatEffects::Cue(*Unit(), *Unit(), CueFor(TEXT("Impact")), Radius, Center);
	const FEGDamageRequest Request(EGTags::DamageTypeUltimate, Param(TEXT("SpreadDamageMultiplier")));
	for (auto* Target : Battle()->Within(OpposingTeam(), Center, Radius))
	{
		if (InRound())
		{
			FEGCombatEffects::Damage(*Unit(), *Target, Request);
		}
	}
}

UGA_Boss_Mimic::UGA_Boss_Mimic()
{
	Action = EGTags::AbilityMimic;
	SetAssetTags(FGameplayTagContainer(Action));
}

float UGA_Boss_Mimic::Warn(UEGBossPhaseComponent& Phase)
{
	if (const auto* Definition = Phase.ChooseEcho())
	{
		Pattern = Definition->Echo;
	}
	else
	{
		Pattern = FEGEchoPattern();
		Pattern.Target = EEGEchoTarget::Area;
		Pattern.RadiusCells = Param(TEXT("DefaultEchoRadius"));
		Pattern.DamageScale = Param(TEXT("DefaultEchoDamage"));
	}
	const float Cell = GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->Board()->CellWidth;
	Radius = Cell * Pattern.RadiusCells;
	MarkerRadius = Pattern.Target == EEGEchoTarget::Area ? Radius : .64f * Cell;
	if (Pattern.Target == EEGEchoTarget::Self)
	{
		Center = Unit()->GroundPosition();
	}
	const auto Tag = CueFor(TEXT("Mimic"));
	if (Pattern.Target == EEGEchoTarget::AllEnemies)
	{
		// This echo has zero area radius. Mark each opponent and follow movement instead of
		// drawing a small fixed warning under the nearest unit. Attribution stays on the boss.
		for (auto* Target : Battle()->Team(OpposingTeam()))
		{
			if (Target->CanBeTargeted() && FEGCombatEffects::StartCue(*Unit(), Tag, *this, Target->GroundPosition(),
				MarkerRadius, Target->GetRootComponent(), Target))
			{
				WarningRecipients.Add(Target);
				ActiveZone = Tag;
			}
		}
	}
	else if (FEGCombatEffects::StartCue(*Unit(), Tag, *this, Center, MarkerRadius,
		Pattern.Target == EEGEchoTarget::Self ? Unit()->GetRootComponent() : nullptr))
	{
		ActiveZone = Tag;
	}
	return Param(TEXT("MimicWarningSeconds"));
}

void UGA_Boss_Mimic::Resolve(UEGBossPhaseComponent& Phase)
{
	auto& Actor = *Unit();
	if (Pattern.Target == EEGEchoTarget::Self)
	{
		FEGCombatEffects::Shield(Actor, Actor, Phase.OpeningHealth() * Pattern.ShieldFraction,
								 Param(TEXT("MimicShieldSeconds")), EGTags::StateEchoShield);
		return;
	}
	const auto Targets = Pattern.Target == EEGEchoTarget::AllEnemies ? Battle()->Team(OpposingTeam())
																	 : Battle()->Within(OpposingTeam(), Center, Radius);
	const FEGDamageRequest Hit(EGTags::DamageTypeUltimate, Pattern.DamageScale * Param(TEXT("MimicDamageMultiplier")));
	for (auto* Target : Targets)
	{
		if (!InRound() || !Target->CanBeTargeted())
		{
			continue;
		}
		FEGCombatEffects::Cue(Actor, *Target, CueFor(TEXT("Impact")), MarkerRadius, Target->GroundPosition());
		FEGCombatEffects::Damage(Actor, *Target, Hit);
	}
	if (InRound() && Pattern.Mana > 0.f)
	{
		FEGCombatEffects::Mana(Actor, Actor, Pattern.Mana);
	}
}

void UGA_Elite_Copy::BeginPassive()
{
	Listen(80, EEGDamageScope::Outgoing);
	Battle()->OnAction.AddUObject(this, &UGA_Elite_Copy::OnAction);
}

void UGA_Elite_Copy::OnAction(AEGChessUnit& Actor, FGameplayTag Tag)
{
	if (&Actor != Unit() || Tag != EGTags::Ultimate || !InRound() ||
		Actor.Spec().Definition->FindStats()->GrowthType != EEGGrowthType::Support)
	{
		return;
	}
	const auto& Rules = EGGameData::Config()->Boss;
	for (auto* Ally : Battle()->Within(Actor.Team(), Actor.GroundPosition(), Rules.SupportRadius))
	{
		if (Ally != &Actor)
		{
			FEGCombatEffects::Mana(Actor, *Ally, Rules.SupportMana);
		}
	}
}

void UGA_Elite_Copy::AfterDamage(AEGChessUnit& From, AEGChessUnit& To, const FEGCombatResolution& Hit)
{
	if (!InRound() || !Hit.Hit() || Hit.Cause == EGTags::DamageTypeLinked || From.Team() == To.Team())
	{
		return;
	}
	const auto Role = From.Spec().Definition->FindStats()->GrowthType;
	if (Role == EEGGrowthType::Frontline)
	{
		FEGCombatEffects::Heal(From, From, (Hit.HealthLoss + Hit.Absorbed) * Param(TEXT("Lifesteal")));
	}
	if (Role != EEGGrowthType::Backline || !Hit.bSkill)
	{
		return;
	}
	FEGDamageRequest Splash(EGTags::DamageTypeLinked, 0.f, Hit.Loss() * Param(TEXT("EchoFraction")));
	Splash.bIgnoreBonuses = true;
	Splash.bPrimaryHit = false;
	for (auto* Other : Battle()->Within(To.Team(), To.GroundPosition(), Param(TEXT("EchoRadius"))))
	{
		if (Other != &To && InRound())
		{
			FEGCombatEffects::Damage(From, *Other, Splash);
		}
	}
}
