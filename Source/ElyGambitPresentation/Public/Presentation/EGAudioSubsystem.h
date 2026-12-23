#pragma once

#include "CoreMinimal.h"
#include "EGSceneServices.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "EGAudioSubsystem.generated.h"

class AEGChessUnit;
class UAudioComponent;
class USoundBase;
class USoundConcurrency;
class USoundAttenuation;
struct FEGActionAudio;

DECLARE_MULTICAST_DELEGATE_ThreeParams(FEGSoundRequested, FName, USoundBase*, EEGAudioBus);

/** Mix state survives map travel. All spawned components remain local to their world. */
UCLASS()
class ELYGAMBITPRESENTATION_API UEGAudioSubsystem final : public UGameInstanceSubsystem, public IEGGameAudio
{
	GENERATED_BODY()
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	UFUNCTION(BlueprintCallable)
	virtual void SetLevel(EEGAudioBus Bus, float Value) override;
	UFUNCTION(BlueprintPure)
	virtual float Level(EEGAudioBus Bus) const override;
	UFUNCTION(BlueprintCallable)
	virtual void SaveLevels() const override;
	UFUNCTION(BlueprintCallable)
	virtual void PlayUI(FName Bank) override;
	void SetMusic(FName Bank, FName Loop = NAME_None);
	void StopWorld(UWorld* World);
	void StopCombat();
	void Cancel(const AEGChessUnit& Owner);
	void PlayAction(AEGChessUnit& Actor, const FEGActionAudio& Event, FVector Point);
	UAudioComponent* PlayBank(FName Bank, EEGAudioBus Bus = EEGAudioBus::Effects);
	UAudioComponent* Play(FName Id, USoundBase* Sound, EEGAudioBus Bus, float Gain = 1.f, AEGChessUnit* Owner = nullptr,
						  bool bCancel = false, TOptional<FVector> At = {}, USoundAttenuation* Attenuation = nullptr,
						  USoundConcurrency* Limit = nullptr);
	int32 VoiceLimit() const;
	FEGSoundRequested OnRequested;
	FEGSoundRequested OnStarted;

private:
	struct FPlaying
	{
		TWeakObjectPtr<UAudioComponent> Component;
		TWeakObjectPtr<AEGChessUnit> Owner;
		EEGAudioBus Bus = EEGAudioBus::Effects;
		float Gain = 1.f;
		bool bFromCombat = false;
		bool bStopOnCancel = false;
	};
	void EndMusic(UAudioComponent* Finished);
	float GainFor(EEGAudioBus Bus) const;
	USoundBase* Pick(FName Id, const TArray<TSoftObjectPtr<USoundBase>>& Choices, bool bAvoid);
	TArray<FPlaying> Playing;
	TMap<FName, FSoftObjectPath> Previous;
	TMap<EEGAudioBus, float> Levels;
	UPROPERTY(Transient)
	TObjectPtr<USoundConcurrency> VoiceGroup;
	TWeakObjectPtr<UAudioComponent> Music;
	FName Current;
	FName Next;
	FRandomStream Variation;
};
