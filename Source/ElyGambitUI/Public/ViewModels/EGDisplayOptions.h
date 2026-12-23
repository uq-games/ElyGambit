#pragma once

#include "CoreMinimal.h"
#include "GenericPlatform/GenericWindow.h"

// Draft, timed preview, and confirmed state are separate. Only the view model may
// issue a viewport request. This value type also runs without an OS window in tests.
struct ELYGAMBITUI_API FEGDisplayChoice
{
	FIntPoint Size = FIntPoint::ZeroValue;
	EWindowMode::Type Mode = EWindowMode::Windowed;

	bool operator==(const FEGDisplayChoice& Other) const { return Mode == Other.Mode && Size == Other.Size; }
};

struct ELYGAMBITUI_API FEGDisplayOptions
{
	void Open(FEGDisplayChoice Current, FIntPoint Desktop, TConstArrayView<FIntPoint> ExclusiveModes);
	bool StepMode();
	bool StepSize();
	bool Preview(double Now);
	bool Accept(double Now, FEGDisplayChoice Actual);
	void Discard();
	bool HasChanges() const { return !(Draft == Saved); }
	bool IsTesting() const { return Deadline > 0.; }
	bool CanResize() const;
	int32 SecondsLeft(double Now) const;
	FEGDisplayChoice Selection() const { return Draft; }
	FEGDisplayChoice Original() const { return Saved; }

private:
	FEGDisplayChoice Saved;
	FEGDisplayChoice Draft;
	FIntPoint NativeSize = FIntPoint::ZeroValue;
	FIntPoint LastSize = FIntPoint::ZeroValue;
	TArray<FIntPoint> Windowed;
	TArray<FIntPoint> Exclusive;
	double Deadline = 0.;
};
