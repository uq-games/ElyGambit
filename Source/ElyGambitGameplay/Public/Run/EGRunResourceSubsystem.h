#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "EGRunResourceSubsystem.generated.h"

struct FStreamableHandle;
class UEGRunDataAsset;

DECLARE_DELEGATE_OneParam(FEGResourcesReady, bool);

/** World-scoped references. A retiring PIE world never unloads another world's primary objects. */
UCLASS()
class ELYGAMBITGAMEPLAY_API UEGRunResourceSubsystem final : public UWorldSubsystem
{
	GENERATED_BODY()
public:
	bool Request(const UEGRunDataAsset& Run, FEGResourcesReady Ready, bool bBlocking = false);
	bool IsReady() const { return bReady; }
	bool IsLoading() const { return Completion.IsBound() && !bReady; }
	void Release();
	bool Pin(const TArray<FSoftObjectPath>& Paths, FSimpleDelegate Loaded, bool bTitle = false);
	float Progress() const;
	void ReportPreparation(float Ratio) { PreparationProgress = FMath::Clamp(Ratio, 0.f, 1.f); }
	virtual void Deinitialize() override;

private:
	void Complete(uint64 RequestId);
	TSharedPtr<FStreamableHandle> Catalog;
	TArray<TSharedPtr<FStreamableHandle>> Pinned;
	TArray<TSharedPtr<FStreamableHandle>> TitlePins;
	TArray<FSoftObjectPath> Required;
	FEGResourcesReady Completion;
	uint64 Generation = 0;
	float PreparationProgress = 1.f;
	bool bReady = false;
};
