#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "EGLivePatchProvider.generated.h"

class UTexture2D;

// A value copy belongs to one run. Absence of an override preserves the authored rule.
struct ELYGAMBITCORE_API FEGRunConfigSnapshot
{
	int32 Revision = 0;
	TOptional<int32> StartingGold;

	bool IsValid() const
	{
		return Revision == 0 ? !StartingGold.IsSet()
							 : Revision > 0 && StartingGold.IsSet() && StartingGold.GetValue() >= 0 &&
								   StartingGold.GetValue() <= 99;
	}
};

enum class EEGManifestState : uint8
{
	Current,
	Polling,
	Available,
	Unavailable,
	Rejected,
	SaveFailed
};

struct ELYGAMBITCORE_API FEGLivePatchStatus
{
	FEGRunConfigSnapshot Active;
	TOptional<FEGRunConfigSnapshot> Pending;
	EEGManifestState State = EEGManifestState::Unavailable;
	bool bCanConfirm = false;
	bool bBaselineVerified = false;
	// Presentation data is deliberately absent from the campaign snapshot.
	TWeakObjectPtr<UTexture2D> TitlePicture;
	TWeakObjectPtr<UTexture2D> OfferedPicture;
	static constexpr const TCHAR* Version = TEXT("1.0");
};

/** A world owns the menu boundary. Both the title and the active run inhabit the same map. */
UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UEGTitleBoundary : public UInterface
{
	GENERATED_BODY()
};

class ELYGAMBITCORE_API IEGTitleBoundary
{
	GENERATED_BODY()
public:
	virtual bool IsAtTitle() const = 0;
};

UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UEGLivePatchProvider : public UInterface
{
	GENERATED_BODY()
};

class ELYGAMBITCORE_API IEGLivePatchProvider
{
	GENERATED_BODY()

public:
	virtual FEGRunConfigSnapshot CaptureRunConfig() const = 0;
	virtual FEGLivePatchStatus ReadPatchStatus() const = 0;
	virtual bool RequestManifest() = 0;
	virtual bool ConfirmManifest(int32 ExpectedRevision) = 0;
	virtual FSimpleMulticastDelegate& PatchChanged() = 0;
};
