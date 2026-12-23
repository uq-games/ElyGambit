#include "Presentation/EGAudioSubsystem.h"

#include "Board/EGChessUnit.h"
#include "Components/AudioComponent.h"
#include "EGGameConfigDataAsset.h"
#include "EGHeroDataAsset.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/ConfigCacheIni.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundConcurrency.h"

namespace
{
	constexpr auto AudioSection = TEXT("ElyGambit.Audio");
	const TCHAR* KeyForBus(EEGAudioBus Bus)
	{
		switch (Bus)
		{
			case EEGAudioBus::Master:
				return TEXT("Master");
			case EEGAudioBus::Music:
				return TEXT("Music");
			case EEGAudioBus::Voice:
				return TEXT("Voice");
			default:
				return TEXT("Effects");
		}
	}
} // namespace

void UEGAudioSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	VoiceGroup = NewObject<USoundConcurrency>(this);
	VoiceGroup->Concurrency.MaxCount = 2;
	VoiceGroup->Concurrency.ResolutionRule = EMaxConcurrentResolutionRule::StopOldest;
	VoiceGroup->Concurrency.bLimitToOwner = false;
	Variation.Initialize(FPlatformTime::Cycles());
	for (EEGAudioBus Bus : {EEGAudioBus::Master, EEGAudioBus::Music, EEGAudioBus::Effects, EEGAudioBus::Voice})
	{
		float Value = Bus == EEGAudioBus::Music ? .58f : .9f;
		if (GConfig)
		{
			GConfig->GetFloat(AudioSection, KeyForBus(Bus), Value, GGameUserSettingsIni);
		}
		SetLevel(Bus, Value);
	}
}

int32 UEGAudioSubsystem::VoiceLimit() const
{
	return VoiceGroup ? VoiceGroup->Concurrency.GetMaxCount() : 0;
}

void UEGAudioSubsystem::SaveLevels() const
{
	if (!GConfig || GGameUserSettingsIni.IsEmpty())
	{
		return;
	}
	for (const auto& Entry : Levels)
	{
		GConfig->SetFloat(AudioSection, KeyForBus(Entry.Key), Entry.Value, GGameUserSettingsIni);
	}
	GConfig->Flush(false, GGameUserSettingsIni);
}

void UEGAudioSubsystem::SetLevel(EEGAudioBus Bus, float Value)
{
	Levels.Add(Bus, FMath::IsFinite(Value) ? FMath::Clamp(Value, 0.f, 1.f) : 1.f);
	for (const auto& Item : Playing)
	{
		if (auto* Component = Item.Component.Get())
		{
			Component->SetVolumeMultiplier(Item.Gain * GainFor(Item.Bus));
		}
	}
}
float UEGAudioSubsystem::Level(EEGAudioBus Bus) const
{
	return Levels.FindRef(Bus);
}
float UEGAudioSubsystem::GainFor(EEGAudioBus Bus) const
{
	return Level(EEGAudioBus::Master) * (Bus == EEGAudioBus::Master ? 1.f : Level(Bus));
}

USoundBase* UEGAudioSubsystem::Pick(FName Id, const TArray<TSoftObjectPtr<USoundBase>>& Choices, bool bAvoid)
{
	if (Choices.IsEmpty())
	{
		return nullptr;
	}
	int32 Index = Variation.RandRange(0, Choices.Num() - 1);
	if (bAvoid && Choices.Num() > 1 && Choices[Index].ToSoftObjectPath() == Previous.FindRef(Id))
	{
		Index = (Index + 1) % Choices.Num();
	}
	Previous.Add(Id, Choices[Index].ToSoftObjectPath());
	return Choices[Index].Get();
}

UAudioComponent* UEGAudioSubsystem::Play(FName Id, USoundBase* Sound, EEGAudioBus Bus, float Gain, AEGChessUnit* Owner,
										 bool bCancel, TOptional<FVector> At, USoundAttenuation* Attenuation,
										 USoundConcurrency* Limit)
{
	UWorld* World = GetWorld();
	if (!Sound || !World || World->bIsTearingDown || !FMath::IsFinite(Gain) || Gain <= 0.f)
	{
		return nullptr;
	}
	OnRequested.Broadcast(Id, Sound, Bus);
	if (!World->AllowAudioPlayback())
	{
		return nullptr;
	}
	Playing.RemoveAllSwap([](const auto& Item) { return !Item.Component.IsValid() || !Item.Component->IsPlaying(); });
	const float Volume = Gain * GainFor(Bus);
	if (Bus == EEGAudioBus::Voice)
	{
		Limit = VoiceGroup;
	}
	auto* Component = At.IsSet()
						  ? UGameplayStatics::SpawnSoundAtLocation(World, Sound, At.GetValue(), FRotator::ZeroRotator,
																   Volume, 1.f, 0.f, Attenuation, Limit)
						  : UGameplayStatics::SpawnSound2D(World, Sound, Volume, 1.f, 0.f, Limit);
	if (Component)
	{
		auto& Item = Playing.AddDefaulted_GetRef();
		Item.Component = Component;
		Item.Owner = Owner;
		Item.bFromCombat = Owner != nullptr;
		Item.bStopOnCancel = bCancel;
		Item.Bus = Bus;
		Item.Gain = Gain;
		if (Component->IsPlaying())
		{
			OnStarted.Broadcast(Id, Sound, Bus);
		}
	}
	return Component;
}

void UEGAudioSubsystem::PlayAction(AEGChessUnit& Actor, const FEGActionAudio& Event, FVector Point)
{
	const auto* Form = Actor.Spec().Definition.Get();
	if (!Form || (Event.bVoice && !Event.bUltimate))
	{
		return;
	}
	const auto& Rig = Form->PresentationProfile;
	auto* Sound = Pick(Event.Node, Event.Sounds, Event.bAvoidImmediateRepeat);
	auto* Limit = Event.ConcurrencyOverride.IsValid() ? Event.ConcurrencyOverride.Get() : Rig.AudioConcurrency.Get();
	Play(Event.Node, Sound, Event.bVoice ? EEGAudioBus::Voice : EEGAudioBus::Effects,
		 Event.Volume * Rig.CombatAudioVolume, &Actor, Event.bStopOnCancel, Point, Rig.AudioAttenuation.Get(), Limit);
}

UAudioComponent* UEGAudioSubsystem::PlayBank(FName Bank, EEGAudioBus Bus)
{
	const auto* Config = EGGameData::Config();
	const auto* Set = Config ? Config->Audio.Find(Bank) : nullptr;
	if (Set)
	{
		return Play(Bank, Pick(Bank, Set->Variations, true), Bus, Set->Volume);
	}
	return nullptr;
}

void UEGAudioSubsystem::PlayUI(FName Bank)
{
	PlayBank(Bank);
}

void UEGAudioSubsystem::SetMusic(FName Bank, FName Loop)
{
	if (Current == Bank && Music.IsValid() && Music->IsPlaying())
	{
		return;
	}
	if (auto* Old = Music.Get())
	{
		Old->OnAudioFinishedNative.RemoveAll(this);
		Old->FadeOut(.32f, 0.f);
		Music.Reset();
	}
	Current = Bank;
	Next = Loop.IsNone() ? Bank : Loop;
	if (Bank.IsNone())
	{
		return;
	}
	const auto* Config = EGGameData::Config();
	const auto* Set = Config ? Config->Audio.Find(Bank) : nullptr;
	if (!Set)
	{
		return;
	}
	Music = Play(Bank, Pick(Bank, Set->Variations, true), EEGAudioBus::Music, Set->Volume);
	if (Music.IsValid())
	{
		Music->OnAudioFinishedNative.AddUObject(this, &ThisClass::EndMusic);
	}
}

void UEGAudioSubsystem::EndMusic(UAudioComponent* Finished)
{
	if (Music.Get() != Finished)
	{
		return;
	}
	Finished->OnAudioFinishedNative.RemoveAll(this);
	Music.Reset();
	if (GetWorld() && !GetWorld()->bIsTearingDown)
	{
		SetMusic(Next);
	}
}

void UEGAudioSubsystem::Cancel(const AEGChessUnit& Owner)
{
	for (auto& Item : Playing)
	{
		if (Item.Owner.Get() == &Owner && Item.bStopOnCancel)
		{
			if (auto* Component = Item.Component.Get())
			{
				Component->FadeOut(.04f, 0.f);
			}
		}
	}
}

void UEGAudioSubsystem::StopCombat()
{
	for (auto& Item : Playing)
	{
		if (Item.bFromCombat)
		{
			if (auto* Component = Item.Component.Get())
			{
				Component->FadeOut(.15f, 0.f);
			}
		}
	}
}

void UEGAudioSubsystem::StopWorld(UWorld* World)
{
	if (Music.IsValid() && (!World || Music->GetWorld() == World))
	{
		Music->OnAudioFinishedNative.RemoveAll(this);
		Music.Reset();
		Current = Next = NAME_None;
	}
	for (int32 I = Playing.Num() - 1; I >= 0; --I)
	{
		auto* Component = Playing[I].Component.Get();
		if (!Component || !World || Component->GetWorld() == World)
		{
			Playing.RemoveAtSwap(I);
			if (Component)
			{
				Component->Stop();
			}
		}
	}
}

void UEGAudioSubsystem::Deinitialize()
{
	StopWorld(nullptr);
	OnRequested.Clear();
	OnStarted.Clear();
	VoiceGroup = nullptr;
	Super::Deinitialize();
}
