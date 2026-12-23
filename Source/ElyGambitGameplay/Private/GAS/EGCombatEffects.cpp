#include "GAS/EGCombatEffects.h"

#include "AbilitySystemComponent.h"
#include "Board/EGChessUnit.h"
#include "Combat/EGBattleSubsystem.h"
#include "EGGameplayTags.h"
#include "Engine/World.h"
#include "GAS/EGAttributeSet.h"

namespace
{
	FGameplayEffectContextHandle MakeTransaction(AEGChessUnit& Source, AEGChessUnit& Target,
												 const TSharedRef<FEGDamageEvaluation>& Transaction, FGameplayTag Cause,
												 FName Origin)
	{
		auto& Result = Transaction->Receipt;
		Result.RoundId = Target.Round();
		Result.SourceId = Source.Id();
		Result.TargetId = Target.Id();
		Result.CreditId = Source.Spec().CreditId;
		Result.Cause = Cause;
		Result.Origin = Origin;
		auto* Context = new FEGGameplayEffectContext();
		Context->AddInstigator(&Source, &Source);
		Context->AddSourceObject(Source.Spec().Definition);
		Context->Evaluation = Transaction;
		return FGameplayEffectContextHandle(Context);
	}
} // namespace

bool FEGCombatEffects::SharesRound(const AEGChessUnit& Source, const AEGChessUnit& Target, bool bAllowDeadSource)
{
	if (!IsValid(&Source) || !IsValid(&Target) || !Target.IsFighting() ||
		(!Source.IsFighting() && !(bAllowDeadSource && Source.IsEliminated())) || !Source.Round().IsValid() ||
		Source.Round() != Target.Round() || Source.GetWorld() != Target.GetWorld())
	{
		return false;
	}
	auto* World = Target.GetWorld();
	const auto* Battle = World ? World->GetSubsystem<UEGBattleSubsystem>() : nullptr;
	return Battle && Battle->Running() && !World->bIsTearingDown && Battle->RoundId() == Target.Round();
}

FEGCombatResolution FEGCombatEffects::Damage(AEGChessUnit& Source, AEGChessUnit& Target,
											 const FEGDamageRequest& Request)
{
	if (!SharesRound(Source, Target, Request.bAllowDeadSource) ||
		(Request.ExpectedRound.IsValid() && Target.Round() != Request.ExpectedRound) ||
		(!Request.bAllowFriendly && Source.Team() == Target.Team()) || !Request.Cause.MatchesTag(EGTags::DamageType) ||
		!FMath::IsFinite(Request.Coefficient) || !FMath::IsFinite(Request.Flat) ||
		!FMath::IsFinite(Request.DefenseScale) || !FMath::IsFinite(Request.Minimum) || Request.DefenseScale < 0.f ||
		Request.Minimum < 0.f || Request.Coefficient < 0.f || Request.Flat < 0.f ||
		(Request.Coefficient <= 0 && Request.Flat <= 0))
	{
		return {};
	}
	auto* Battle = Source.GetWorld()->GetSubsystem<UEGBattleSubsystem>();
	auto& Depth = Battle->DamageDepth(TEGWriteKey<FEGCombatEffects>());
	// Recursive chains must terminate even if a new reactive grant is misconfigured.
	if (!ensureMsgf(Depth < 16, TEXT("Combat proc recursion exceeded the round limit")))
	{
		return {};
	}
	TGuardValue<int32> Guard(Depth, Depth + 1);
	auto Transaction = MakeShared<FEGDamageEvaluation>();
	Transaction->Request = Request;
	auto Context = MakeTransaction(Source, Target, Transaction, Request.Cause, Request.Origin);
	auto* ASC = Source.GetAbilitySystemComponent();
	auto Spec = ASC->MakeOutgoingSpec(UGE_EGDamage::StaticClass(), Source.Spec().Level, Context);
	if (!Spec.IsValid())
	{
		return {};
	}
	Spec.Data->AddDynamicAssetTag(Request.Cause);
	Spec.Data->SetSetByCallerMagnitude(EGTags::Damage, Request.Flat);
	Spec.Data->SetSetByCallerMagnitude(EGTags::DataFactor, Request.Coefficient);
	Spec.Data->SetSetByCallerMagnitude(EGTags::DataMinimum, Request.Minimum);
	Spec.Data->SetSetByCallerMagnitude(EGTags::DataMitigation, Request.DefenseScale);
	ASC->ApplyGameplayEffectSpecToTarget(*Spec.Data, Target.GetAbilitySystemComponent());
	return Transaction->Receipt;
}

// Filling a newly created resource pool is neither combat healing nor a healing proc.
void FEGCombatEffects::Replenish(AEGChessUnit& Unit)
{
	if (!SharesRound(Unit, Unit))
	{
		return;
	}
	auto Context = MakeTransaction(Unit, Unit, MakeShared<FEGDamageEvaluation>(), EGTags::EffectReplenish, NAME_None);
	auto* ASC = Unit.GetAbilitySystemComponent();
	auto Spec = ASC->MakeOutgoingSpec(UGE_EGHealing::StaticClass(), 1.f, Context);
	if (!Spec.IsValid())
	{
		return;
	}
	Spec.Data->SetSetByCallerMagnitude(EGTags::DataAmount, Unit.Attributes().GetMaxHealth());
	ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data);
}

float FEGCombatEffects::Sacrifice(AEGChessUnit& Unit, float Amount)
{
	if (!SharesRound(Unit, Unit) || !FMath::IsFinite(Amount))
	{
		return 0.f;
	}
	Amount = FMath::Min(Unit.Attributes().GetHealth() - 1.f, Amount);
	if (Amount <= 0.f)
	{
		return 0.f;
	}
	auto Transaction = MakeShared<FEGDamageEvaluation>();
	auto Context = MakeTransaction(Unit, Unit, Transaction, EGTags::DamageCost, NAME_None);
	auto* ASC = Unit.GetAbilitySystemComponent();
	auto Spec = ASC->MakeOutgoingSpec(UGE_EGSacrifice::StaticClass(), 1.f, Context);
	if (!Spec.IsValid())
	{
		return 0.f;
	}
	Spec.Data->SetSetByCallerMagnitude(EGTags::DataAmount, Amount);
	ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data);
	return Transaction->Receipt.HealthLoss;
}

TArray<FActiveGameplayEffectHandle> FEGCombatEffects::Matching(AEGChessUnit& Source, AEGChessUnit& Target,
															   FGameplayTag Tag)
{
	auto* ASC = Target.GetAbilitySystemComponent();
	auto Handles =
		ASC->GetActiveEffects(FGameplayEffectQuery::MakeQuery_MatchAnyOwningTags(FGameplayTagContainer(Tag)));
	Handles.RemoveAll(
		[&](const auto& Handle)
		{
			const auto* Prior = ASC->GetActiveGameplayEffect(Handle);
			return !Prior || !Prior->Spec.DynamicGrantedTags.HasTagExact(Tag) ||
				   Prior->Spec.GetContext().GetInstigator() != &Source;
		});
	return Handles;
}

int32 FEGCombatEffects::Revoke(AEGChessUnit& Source, AEGChessUnit& Target, FGameplayTag Tag)
{
	int32 Count = 0;
	for (const auto Handle : Matching(Source, Target, Tag))
	{
		Count += Target.GetAbilitySystemComponent()->RemoveActiveGameplayEffect(Handle);
	}
	return Count;
}

FEGCombatResolution FEGCombatEffects::Heal(AEGChessUnit& Source, AEGChessUnit& Target, float Amount, FName Origin,
										   bool bBasic)
{
	if (!SharesRound(Source, Target) || !FMath::IsFinite(Amount) || Amount <= 0.f || Source.Team() != Target.Team())
	{
		return {};
	}
	auto Transaction = MakeShared<FEGDamageEvaluation>();
	auto Context = MakeTransaction(Source, Target, Transaction, EGTags::EffectHeal, Origin);
	auto* ASC = Source.GetAbilitySystemComponent();
	auto Spec = ASC->MakeOutgoingSpec(UGE_EGHealing::StaticClass(), 1.f, Context);
	if (!Spec.IsValid())
	{
		return {};
	}
	Transaction->Receipt.bBasic = bBasic;
	Transaction->Receipt.Raw = Amount * Source.Attributes().GetHealingMultiplier();
	Spec.Data->SetSetByCallerMagnitude(EGTags::DataAmount, Transaction->Receipt.Raw);
	ASC->ApplyGameplayEffectSpecToTarget(*Spec.Data, Target.GetAbilitySystemComponent());
	return Transaction->Receipt;
}

float FEGCombatEffects::Mana(AEGChessUnit& Source, AEGChessUnit& Target, float Amount, TSubclassOf<UGE_EGEffect> Effect)
{
	if (!SharesRound(Source, Target) || !FMath::IsFinite(Amount) || Amount == 0.f)
	{
		return 0.f;
	}
	auto* Receiver = Target.GetAbilitySystemComponent();
	if (Amount > 0.f && Receiver->HasMatchingGameplayTag(EGTags::StateBlockManaGain) &&
		Effect != UGE_EGUltimateRefund::StaticClass())
	{
		return 0.f;
	}
	if (!Effect)
	{
		Effect = UGE_EGMana::StaticClass();
	}
	if (Effect != UGE_EGMana::StaticClass() && Effect != UGE_EGUltimateCost::StaticClass() &&
		Effect != UGE_EGUltimateRefund::StaticClass())
	{
		return 0.f;
	}
	auto* ASC = Source.GetAbilitySystemComponent();
	auto Spec = ASC->MakeOutgoingSpec(Effect, 1.f, ASC->MakeEffectContext());
	if (!Spec.IsValid())
	{
		return 0.f;
	}
	Spec.Data->SetSetByCallerMagnitude(EGTags::Mana, Amount);
	const float Previous = Target.Attributes().GetMana();
	ASC->ApplyGameplayEffectSpecToTarget(*Spec.Data, Receiver);
	return Target.Attributes().GetMana() - Previous;
}

FActiveGameplayEffectHandle FEGCombatEffects::Apply(AEGChessUnit& Source, AEGChessUnit& Target,
													TSubclassOf<UGE_EGTimed> Class, FGameplayTag Tag, float Magnitude,
													float Duration, bool bStack, const UObject* Origin)
{
	if (!SharesRound(Source, Target) || !Class || !Tag.IsValid() || !FMath::IsFinite(Magnitude) ||
		!FMath::IsFinite(Duration) || (Duration <= 0.f && Duration != UGameplayEffect::INFINITE_DURATION))
	{
		return {};
	}
	auto* Receiver = Target.GetAbilitySystemComponent();
	const bool bControl = Tag.MatchesTag(EGTags::Control) && Tag != EGTags::StateControlImmune;
	if (bControl && Receiver->HasMatchingGameplayTag(EGTags::StateControlImmune))
	{
		return {};
	}
	auto* ASC = Source.GetAbilitySystemComponent();
	auto Context = ASC->MakeEffectContext();
	if (Origin)
	{
		Context.AddSourceObject(Origin);
	}
	auto Spec = ASC->MakeOutgoingSpec(Class, 1.f, Context);
	if (!Spec.IsValid())
	{
		return {};
	}
	Spec.Data->SetDuration(Duration, true);
	Spec.Data->SetSetByCallerMagnitude(EGTags::DataAmount, Magnitude);
	Spec.Data->DynamicGrantedTags.AddTag(Tag);
	if (Class->IsChildOf(UGE_EGShield::StaticClass()))
	{
		Spec.Data->DynamicGrantedTags.AddTag(EGTags::EffectShield);
	}
	if (bControl)
	{
		Spec.Data->DynamicGrantedTags.AddTag(EGTags::EffectControl);
	}
	TArray<FActiveGameplayEffectHandle> Retire;
	if (!bStack)
	{
		const auto Query = FGameplayEffectQuery::MakeQuery_MatchAnyOwningTags(FGameplayTagContainer(Tag));
		for (const auto Handle : Receiver->GetActiveEffects(Query))
		{
			const auto* Prior = Receiver->GetActiveGameplayEffect(Handle);
			if (Prior && Prior->Spec.Def->GetClass() == Class && Prior->Spec.DynamicGrantedTags.HasTagExact(Tag) &&
				Prior->Spec.GetContext().GetInstigator() == &Source)
			{
				Retire.Add(Handle);
			}
		}
	}
	// Successful replacement never exposes a transient gap to tag observers.
	const auto Applied = ASC->ApplyGameplayEffectSpecToTarget(*Spec.Data, Receiver);
	if (Applied.IsValid())
	{
		for (const auto Old : Retire)
		{
			Receiver->RemoveActiveGameplayEffect(Old);
		}
	}
	return Applied;
}

FActiveGameplayEffectHandle FEGCombatEffects::State(AEGChessUnit& Source, AEGChessUnit& Target, FGameplayTag Tag,
													float Duration, bool bStack)
{
	return Apply(Source, Target, UGE_EGTimed::StaticClass(), Tag, 0.f, Duration, bStack);
}

FActiveGameplayEffectHandle FEGCombatEffects::Shield(AEGChessUnit& Source, AEGChessUnit& Target, float Amount,
													 float Duration, FGameplayTag Tag, bool bStack,
													 TSubclassOf<UGE_EGShield> Class, const UObject* Origin)
{
	if (!SharesRound(Source, Target) || Amount <= 0.f || Source.Team() != Target.Team())
	{
		return {};
	}
	if (!Tag.IsValid())
	{
		Tag = EGTags::StateShieldDefault;
	}
	if (!Class)
	{
		Class = UGE_EGShield::StaticClass();
	}
	const float Size = Amount * Source.Attributes().GetShieldMultiplier();
	if (Size <= 0.f)
	{
		return {};
	}
	const auto Applied = Apply(Source, Target, Class, Tag, Size, Duration, bStack, Origin);
	if (Applied.IsValid())
	{
		Signal(Source, Target, EGTags::EventCombatShield, Size);
		Cue(Source, Target, EGTags::GameplayCueCombatShield, Size);
	}
	return Applied;
}

void FEGCombatEffects::Signal(AEGChessUnit& Source, AEGChessUnit& Target, FGameplayTag Tag, float Magnitude,
							  const UObject* Payload)
{
	if (!Tag.IsValid() || !Source.Round().IsValid() || Target.Round() != Source.Round())
	{
		return;
	}
	FGameplayEventData SignalData;
	SignalData.Instigator = &Source;
	SignalData.Target = &Target;
	SignalData.EventTag = Tag;
	SignalData.EventMagnitude = Magnitude;
	SignalData.OptionalObject = Payload;
	Source.GetAbilitySystemComponent()->HandleGameplayEvent(Tag, &SignalData);
}

void FEGCombatEffects::Cue(AEGChessUnit& Source, AEGChessUnit& Target, FGameplayTag Tag, float Magnitude,
						   TOptional<FVector> At, USceneComponent* Anchor)
{
	if (!Tag.IsValid() || !Target.Round().IsValid() || Source.Round() != Target.Round())
	{
		return;
	}
	FGameplayCueParameters Params;
	Params.Instigator = &Source;
	Params.EffectCauser = &Source;
	Params.SourceObject = Source.Spec().Definition;
	Params.Location = At.Get(Target.GroundPosition());
	Params.RawMagnitude = Magnitude;
	Params.GameplayEffectLevel = Source.Spec().Level;
	Params.TargetAttachComponent = Anchor;
	Target.GetAbilitySystemComponent()->ExecuteGameplayCue(Tag, Params);
}

bool FEGCombatEffects::StartCue(AEGChessUnit& Source, FGameplayTag Tag, const UObject& Owner, FVector Location,
								float Magnitude, USceneComponent* Anchor, AEGChessUnit* Recipient)
{
	if (!Tag.IsValid() || !Source.IsFighting() || !Source.Round().IsValid() ||
		(Recipient && !SharesRound(Source, *Recipient)))
	{
		return false;
	}
	FGameplayCueParameters Params;
	Params.Instigator = &Source;
	Params.EffectCauser = &Source;
	Params.SourceObject = &Owner;
	Params.Location = Location;
	Params.TargetAttachComponent = Anchor;
	Params.RawMagnitude = Magnitude;
	Params.GameplayEffectLevel = Source.Spec().Level;
	auto& OwnerUnit = Recipient ? *Recipient : Source;
	OwnerUnit.GetAbilitySystemComponent()->AddGameplayCue(Tag, Params);
	return true;
}

void FEGCombatEffects::EndCue(AEGChessUnit& Source, FGameplayTag Tag)
{
	auto* ASC = Source.GetAbilitySystemComponent();
	if (Tag.IsValid() && IsValid(ASC) && ASC->HasMatchingGameplayTag(Tag))
	{
		ASC->RemoveGameplayCue(Tag);
	}
}
