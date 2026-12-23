#include "Presentation/EGCombatCue.h"

#include "AbilitySystemComponent.h"
#include "Board/EGChessBoard.h"
#include "Board/EGChessUnit.h"
#include "EGStigmataDataAsset.h"
#include "GAS/EGAttributeSet.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"

namespace
{
	const FName SignetInput(TEXT("User.Signet"));
	using EMotion = EEGSignetMotion;

	bool IsResponse(EMotion Mode, float Amount)
	{
		switch (Mode)
		{
			case EMotion::Cartridge: // Negative count is loading, positive radius is discharge.
			case EMotion::Frenzy: return Amount >= 0.f;
			case EMotion::Shield: return Amount < 0.f; // first kill or round payout
			default: return false;
		}
	}
}

bool UEGCueWorldSubsystem::FPlayback::IsHeld() const
{
	return Accent != EMotion::None && Accent != EMotion::Spark;
}

bool UEGCueWorldSubsystem::FPlayback::TracksFighters() const
{
	if (!IsHeld()) return true;
	const auto* Owner = Cast<AEGChessUnit>(Author.Get());
	const auto* Subject = Cast<AEGChessUnit>(Endpoint.Get());
	return Round.IsValid() && Owner && Subject && Subject->IsFighting() && Owner->IsFighting() &&
		Owner->Round() == Round && Subject->Round() == Round;
}

void UEGCueWorldSubsystem::FPlayback::SampleSignet()
{
	auto* Instance = Effect.Get();
	const auto* Subject = Cast<AEGChessUnit>(Endpoint.Get());
	if (!Instance || !Subject) return;
	const auto& Stats = Subject->Attributes();
	float Power = 1.f;
	switch (Accent)
	{
		case EMotion::Shield:
		{
			const float Shield = Stats.GetShield();
			if (LastShield > Shield + UE_KINDA_SMALL_NUMBER) LastPulse = Elapsed;
			LastShield = Shield;
			Power = Shield / FMath::Max(1.f, Value);
			break;
		}
		case EMotion::Cartridge:
		case EMotion::Growth:
		{
			const auto* ASC = Subject->GetAbilitySystemComponent();
			const float Count = ASC ? ASC->GetTagCount(RequiredState) : 0.f;
			Power = Count / (Accent == EMotion::Cartridge ? 3.f : 8.f);
			break;
		}
		case EMotion::Frenzy: Power = 2.f * (1.f - Stats.GetHealth() / FMath::Max(1.f, Stats.GetMaxHealth())); break;
		case EMotion::Brand: Power = Value / 3.f; break;
		default: break;
	}
	// Phase comes from the paused component's playback clock, not global shader time.
	// The four-second cycle wraps exactly for the orbit, spark and etching layers.
	Instance->SetVariableLinearColor(SignetInput, FLinearColor(
		FMath::Clamp(Power, 0.f, 1.f), FMath::Max(0.f, 1.f - (Elapsed - LastPulse) / .44f),
		FMath::Frac(Elapsed * .25f), FMath::Min(1.f, Elapsed / .14f)));
}

UNiagaraComponent* UEGCueWorldSubsystem::EmitSignet(AActor& Target, FGameplayTag Cue, const FEGCueAppearance& Look,
													const FGameplayCueParameters& Params)
{
	const auto* Board = Cast<AEGChessBoard>(&Target);
	auto* Unit = Cast<AEGChessUnit>(&Target);
	const bool bPrint = Board && Cast<UEGStigmataDataAsset>(Params.SourceObject.Get());
	const bool bAnswer = !bPrint && IsResponse(Look.SignetMotion, Params.RawMagnitude);
	auto* Asset = bPrint ? Look.Impression.Get() : bAnswer ? Look.Discharge.Get() : Look.System.Get();
	if (!Asset || (!Board && !Unit)) return nullptr;
	FPlayback Entry;
	Entry.Accent = bPrint || bAnswer ? EMotion::Spark : Look.SignetMotion;
	Entry.Author = Params.Instigator.Get();
	Entry.Endpoint = &Target;
	Entry.Notification = Cue;
	Entry.Value = Params.RawMagnitude;
	Entry.Round = Unit ? Unit->Round() : FGuid();
	Entry.RequiredState = Entry.IsHeld() ? Look.WhileActive : FGameplayTag();
	Entry.Remaining = bPrint ? .85f : Entry.IsHeld() ? -1.f : Look.Lifetime;
	if (!Entry.TracksFighters() || !Entry.HasRequiredState()) return nullptr;
	if (Entry.IsHeld())
	{
		// An owner's next brand can move to a different opponent. A group of attackers
		// on the same victim lights one mark, never a stack of coincident copies.
		for (int32 I = Playback.Num() - 1; I >= 0; --I)
		{
			auto& Old = Playback[I];
			if (Old.Notification != Cue || Old.Accent != Entry.Accent) continue;
			const bool bSame = Old.Endpoint == Entry.Endpoint;
			const bool bSwitch = Entry.Accent == EMotion::Brand && Entry.Author == Old.Author && !bSame;
			if (!bSame && !bSwitch) continue;
			auto* Active = Old.Effect.Get();
			if (bSame && Old.Round == Entry.Round && Active && Active->IsActive() && Old.Anchor == Target.GetRootComponent())
			{
				Old.Author = Entry.Author;
				Old.Value = Entry.Value;
				Old.LastPulse = Old.Elapsed;
				Old.SampleSignet();
				return Active;
			}
			Old.Release();
			Playback.RemoveAtSwap(I);
			if (Active) Active->DeactivateImmediate();
		}
	}
	auto* Root = Target.GetRootComponent();
	const bool bAttach = Unit && !bAnswer && (Entry.IsHeld() || Look.bFollow) && Unit->IsFighting();
	if (bAttach && (!IsValid(Root) || !Root->IsRegistered())) return nullptr;
	FVector Point = Params.Location;
	if (Unit) Point = Unit->GroundPosition();
	Point.Z += bPrint ? 14.f : bAnswer ? 15.f : Look.Height;
	if (Point.ContainsNaN()) return nullptr;
	const float Size = bPrint ? 1.f : Look.Scale;
	auto* Instance = UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), Asset, Point,
		FRotator::ZeroRotator, FVector(Size), true, false, ENCPoolMethod::None, false);
	if (!Instance) return nullptr;
	Entry.Effect = Instance;
	if (bAttach)
	{
		Instance->SetAbsolute(false, true, true);
		if (!Instance->AttachToComponent(Root, FAttachmentTransformRules::KeepWorldTransform))
		{
			Instance->DestroyComponent();
			return nullptr;
		}
		Entry.bLinked = true;
		Entry.Anchor = Root;
	}
	if (Entry.IsHeld())
	{
		Entry.SampleSignet();
	}
	else
	{
		const float Strength = Params.RawMagnitude;
		Instance->SetVariableLinearColor(SignetInput, bPrint ? Look.Enamel :
			FLinearColor(FMath::Min(FMath::Abs(Strength), 1.f), Strength < 0.f ? 1.f : 0.f, Strength > 1.f ? 1.f : 0.f, 1.f));
	}
	Instance->Activate(true);
	Playback.Add(Entry);
	OnSpawn.Broadcast(Cue, Instance, bAttach ? Root : nullptr, NAME_None);
	return Instance;
}