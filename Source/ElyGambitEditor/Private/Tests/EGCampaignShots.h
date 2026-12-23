#pragma once

#if WITH_DEV_AUTOMATION_TESTS
#include "EGUIPlay.h"
#include "EGViewportProjection.h"
#include "Components/DynamicEntryBox.h"
#include "Misc/FileHelper.h"
#include "Screens/EGWorldIndicators.h"
#include "ViewModels/EGCombatFeedbackViewModel.h"
#include "Engine/World.h"
#include "GameplayTagContainer.h"
#include "NiagaraComponent.h"
#include "Run/EGRunDirectorSubsystem.h"
#include "UnrealClient.h"

// Passive only. Sample the player's battle using the actual launch socket and game clock.
// This path is opt-in and may not be combined with a timing run.
class FEGCampaignShots
{
public:
	void Launch(FGameplayTag Tag, UNiagaraComponent& System, const USceneComponent* Mesh, FName Socket)
	{
		auto* World = System.GetWorld();
		const auto* Flow = World ? World->GetSubsystem<UEGRunDirectorSubsystem>() : nullptr;
		if (!Flow || Flow->Phase() != EEGRunPhase::Combat) return;
		const int32 Stage = Flow->Stage();
		const FName Cue = Tag.GetTagName();
		FString Name;
		if (Cue == TEXT("GameplayCue.Hero.Eden.Projectile") && (Stage == 1 || Stage == 5))
		{
			if (!Mesh || !Mesh->DoesSocketExist(Socket) ||
				!Mesh->GetSocketLocation(Socket).Equals(System.GetComponentLocation(), .1))
			{
				UE_LOG(LogTemp, Error, TEXT("Misplaced or missing gun on %s"), *Socket.ToString());
				return;
			}
			Name = TEXT("Eden_") + Socket.ToString();
		}
		else if (Cue == TEXT("GameplayCue.Hero.Griseo.Projectile") && Stage == 2) Name = TEXT("Griseo");
		else if (Cue == TEXT("GameplayCue.Hero.Aponia.Projectile") && Stage == 3) Name = TEXT("Aponia");
		else if (Stage == 7)
		{
			// The six opening samples can precede every ultimate. Use the first live cue
			// of each kind, without directing a character or moving the game camera.
			const FString Path = Cue.ToString();
			// The human ultimate opens a movie. Frame the first in-play star field after it.
			const bool bHero = Cue != TEXT("GameplayCue.Hero.Human.Ultimate") &&
				Path.StartsWith(TEXT("GameplayCue.Hero.")) &&
				(Path.EndsWith(TEXT(".Ultimate")) || Cue == TEXT("GameplayCue.Hero.Human.Manta") ||
				 Cue == TEXT("GameplayCue.Hero.Human.Finisher") || Cue == TEXT("GameplayCue.Hero.Mobius.Storm") ||
				 Cue == TEXT("GameplayCue.Hero.Human.StarSea") || Cue == TEXT("GameplayCue.Hero.Hua.Revive") ||
				 Cue == TEXT("GameplayCue.Hero.Elysia.Rain"));
			if (bHero || Cue == TEXT("GameplayCue.Boss.Corruption.Ultimate") ||
				Cue == TEXT("GameplayCue.Boss.Corruption.Phase2") || Cue == TEXT("GameplayCue.Boss.Corruption.Pulse") ||
				Cue == TEXT("GameplayCue.Boss.Corruption.Rage") || Cue == TEXT("GameplayCue.Boss.Corruption.Spread"))
			{
				Name = Path;
				Name.RemoveFromStart(TEXT("GameplayCue."));
				Name.ReplaceInline(TEXT("."), TEXT("_"));
			}
		}
		if (Name.IsEmpty()) return;
		Name = FString::Printf(TEXT("Live%d_%s"), Stage, *Name);
		if (Seen.Contains(Name) || Active.IsSet()) return;
		Seen.Add(Name);
		Active.Emplace(FBurst{Name, World->GetTimeSeconds(), 0, Stage});
		UE_LOG(LogTemp, Display, TEXT("EG campaign FX source=%s at=%s"), *Name, *System.GetComponentLocation().ToCompactString());
	}

	bool Update(UWorld& World, int32 Stage)
	{
		// Copy the actual PIE back buffer. Keep synchronous Slate redraws and
		// PNG work off the five samples' clock. Retired bursts own their file
		// names until all pending writes complete, including after a retry.
		if (Images.Pump(Active.IsSet()) && !Retries.IsEmpty())
		{
			for (const auto& Name : Retries) Seen.Remove(Name);
			Retries.Reset();
		}
		if (!Active.IsSet()) return false;
		auto& Burst = Active.GetValue();
		const double Elapsed = World.GetTimeSeconds() - Burst.Start;
		static constexpr double Flight[] = {.032, .096, .164, .240, .338};
		static constexpr double Finale[] = {.060, .165, .270, .410, .555};
		static_assert(UE_ARRAY_COUNT(Flight) == UE_ARRAY_COUNT(Finale));
		const double Due = Burst.Stage == 7 ? Finale[Burst.Count] : Flight[Burst.Count];
		if (Elapsed < Due || FScreenshotRequest::IsScreenshotRequested()) return false;
		// Reject a burst whose middle frames missed the action because of capture pressure.
		if (Elapsed > Due + .129)
		{
			UE_LOG(LogTemp, Display, TEXT("EG campaign FX retry=%s age=%.4f"), *Burst.Key, Elapsed);
			Retries.Add(Burst.Key);
			Active.Reset();
			return false;
		}
		const FString Shot = FString::Printf(TEXT("%s_%02d"), *Burst.Key, ++Burst.Count);
		Images.CaptureNext(Shot);
		UE_LOG(LogTemp, Display, TEXT("EG campaign FX frame=%s age=%.4f stage=%d tick=%llu"), *Shot, Elapsed, Stage, GFrameCounter);
		if (Stage != Burst.Stage)
			UE_LOG(LogTemp, Error, TEXT("Campaign FX crossed the stage boundary in %s"), *Shot);
		if (Burst.Count == int32(UE_ARRAY_COUNT(Flight))) Active.Reset();
		return true;
	}

	// Stage seven action photography only. Sample the same padded ink rectangle used
	// by the widget, after layout, without retaining UObjects or issuing new events.
	void MeasureLabels(const UDynamicEntryBox& Numbers, const UEGCombatFeedbackViewModel& Model,
					   const UWidget& BossPanel)
	{
		const auto& Space = Numbers.GetCachedGeometry();
		const auto& Panel = BossPanel.GetCachedGeometry();
		const FBox2D Boss(Space.AbsoluteToLocal(Panel.LocalToAbsolute(FVector2D::ZeroVector)),
						  Space.AbsoluteToLocal(Panel.LocalToAbsolute(Panel.GetLocalSize())));
		const bool bBoss = BossPanel.IsVisible() && Boss.GetArea() > 0.;
		const auto& Entries = Numbers.GetAllEntries();
		if (Entries.Num() != Model.Hits.Num())
		{
			UE_LOG(LogTemp, Error, TEXT("Hit count differs from displayed entries at %llu"), GFrameCounter);
			return;
		}
		for (int32 I = 0; I < Entries.Num(); ++I)
		{
			const auto* Widget = CastChecked<UEGDamageNumber>(Entries[I]);
			const auto& Value = Model.Hits[I];
			const auto Ink = Widget->HalfInk();
			const auto Reservation = Widget->FlightInk(Value.Progress);
			if (Reservation.X < Ink.X || Reservation.Y != Ink.Y ||
				(Value.Progress >= .15f && Reservation != Ink))
			{
				UE_LOG(LogTemp, Error, TEXT("Invalid reservation on damage number %d"), Value.Seed);
			}
			if (Value.Kind == EEGFeedbackKind::Skill && !Value.bCritical && !Value.bHeavy &&
				Value.Progress < .12f && Value.Number < 100)
			{
				if (Reservation.X <= Ink.X)
				{
					UE_LOG(LogTemp, Error, TEXT("Missing room for a combo total on skill %d"), Value.Seed);
				}
				SmallSkillSlots.FindOrAdd(Value.Seed, Reservation.X);
			}
			if (Value.Number >= 1000)
			{
				double Slot = 0.;
				if (SmallSkillSlots.RemoveAndCopyValue(Value.Seed, Slot))
				{
					UE_LOG(LogTemp, Display, TEXT("EG combo flight=%d total=%d reserved=%.2f ink=%.2f"),
						Value.Seed, Value.Number, Slot, Ink.X);
					if (Ink.X > Slot && Value.Number <= 9999)
						UE_LOG(LogTemp, Error, TEXT("Combined skill total exceeded its launch slot"));
				}
			}
			const auto& Motion = Widget->GetRenderTransform();
			const auto Center = Motion.Translation + Widget->GetDesiredSize() * .5;
			const auto Half = Widget->HalfInk() * Motion.Scale;
			if (Widget->IsVisible() && !Observed.Contains(Value.Seed))
			{
				FVector2D Target;
				if (!EGViewportProjection::TryProject(Widget->GetOwningPlayer(), Value.Anchor, Target))
				{
					UE_LOG(LogTemp, Error, TEXT("No source for number %d"), Value.Seed);
				}
				else
				{
					Observed.Add(Value.Seed);
					const auto Head = Space.AbsoluteToLocal(Target);
					LaunchRows.Appendf(TEXT("%llu,%d,%s,%.2f,%.2f,%.2f,%.2f\n"),
						GFrameCounter, Value.Seed, *Value.Subject.ToString(EGuidFormats::Digits), Head.X, Head.Y,
						Widget->LaunchPoint.X, Widget->LaunchPoint.Y);
				}
			}
			if (bBoss && Widget->IsVisible() && Widget->GetRenderOpacity() >= .5f)
			{
				++BossSamples;
				if (Boss.Intersect(FBox2D(Center - Half, Center + Half)) && ++BossContacts == 1)
					UE_LOG(LogTemp, Error, TEXT("Damage %d overlaps boss status at %llu"), Value.Number, GFrameCounter);
			}
			LabelRows.Appendf(TEXT("%llu,%d,%d,%d,%d,%d,%.4f,%.4f,%.2f,%.2f,%.2f,%.2f,%.4f\n"),
				GFrameCounter, I, Value.Seed, Value.Number, int32(Value.Kind), int32(Value.bCritical || Value.bHeavy),
				Value.Progress, Widget->IsVisible() ? Widget->GetRenderOpacity() : 0.f, Center.X, Center.Y,
				Half.X, Half.Y, Motion.Scale.X);
		}
	}

	void WriteLabels(const FString& Folder) const
	{
		if (Folder.IsEmpty()) return;
		UE_LOG(LogTemp, Display, TEXT("EG boss readout samples=%d contacts=%d"), BossSamples, BossContacts);
		FFileHelper::SaveStringToFile(LaunchRows, *(Folder / TEXT("NumberOrigins.csv")),
			FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		FFileHelper::SaveStringToFile(LabelRows, *(Folder / TEXT("NumberBounds.csv")),
			FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}

private:
	TSet<int32> Observed;
	FString LaunchRows = TEXT("frame,seed,subject,head_x,head_y,origin_x,origin_y\n");
	FString LabelRows = TEXT("frame,index,seed,value,kind,heavy,progress,opacity,x,y,half_x,half_y,scale\n");
	struct FBurst
	{
		FString Key;
		double Start;
		int32 Count;
		int32 Stage;
	};
	TSet<FString> Seen;
	TMap<int32, double> SmallSkillSlots;
	int32 BossSamples = 0;
	int32 BossContacts = 0;
	TOptional<FBurst> Active;
	TSet<FString> Retries;
	EGPlay::FWindowCaptures Images{140};
};
#endif
