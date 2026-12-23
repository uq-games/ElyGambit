#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "EGSceneServices.generated.h"

class UTexture;

UENUM(BlueprintType)
enum class EEGSceneState : uint8
{
	Dormant,
	Menu,
	Loading,
	Opening,
	Board,
	Showdown,
	Transformation,
	Finale,
	Failed
};

UENUM(BlueprintType)
enum class EEGAudioBus : uint8
{
	Master,
	Music,
	Effects,
	Voice
};

/** Presentation owns the scene and its clocks. UI observes this contract in the current world. */
UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UEGSceneProvider : public UInterface
{
	GENERATED_BODY()
};

class ELYGAMBITCORE_API IEGSceneProvider
{
	GENERATED_BODY()
public:
	virtual EEGSceneState State() const = 0;
	virtual FSimpleMulticastDelegate& SceneChanged() = 0;
	virtual bool StartGame() = 0;
	virtual bool ReturnToTitle() = 0;
	virtual bool Skip() = 0;
	virtual UTexture* MovieFrame() const = 0;
	virtual FText Speaker() const = 0;
	virtual FText Subtitle() const = 0;
	virtual bool IsBlocking() const = 0;
	/** Negative until this world's two masters have made contact. */
	virtual float SettlementImpactAge() const = 0;
	virtual bool CanSkipSettlement() const = 0;
};

UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UEGGameAudio : public UInterface
{
	GENERATED_BODY()
};

class ELYGAMBITCORE_API IEGGameAudio
{
	GENERATED_BODY()
public:
	virtual void SetLevel(EEGAudioBus Bus, float Value) = 0;
	virtual float Level(EEGAudioBus Bus) const = 0;
	virtual void SaveLevels() const = 0;
	virtual void PlayUI(FName Bank) = 0;
};
