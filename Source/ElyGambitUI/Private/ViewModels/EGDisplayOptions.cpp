#include "ViewModels/EGDisplayOptions.h"

void FEGDisplayOptions::Open(FEGDisplayChoice Current, FIntPoint Desktop, TConstArrayView<FIntPoint> ExclusiveModes)
{
	Saved = Draft = Current;
	LastSize = Current.Size;
	NativeSize = Desktop;
	Deadline = 0.;
	Windowed.Reset();
	Exclusive.Reset();
	auto Fits = [Desktop](FIntPoint Size)
	{
		return Size.X >= 1280 && Size.Y >= 720 && Size.X <= Desktop.X && Size.Y <= Desktop.Y;
	};
	for (auto Size : {FIntPoint(1280,720), FIntPoint(1600,900), FIntPoint(1920,1080),
					  FIntPoint(2560,1440), FIntPoint(3200,1800), FIntPoint(3840,2160)})
	{
		// Reserve frame and taskbar space when creating a new window.
		if (Fits(Size) && Size.Y + 64 <= Desktop.Y && Size.X + 12 <= Desktop.X)
		{
			Windowed.Add(Size);
		}
	}
	for (const auto Size : ExclusiveModes)
	{
		if (Fits(Size)) Exclusive.AddUnique(Size);
	}
	if (Current.Mode == EWindowMode::Windowed) Windowed.AddUnique(Current.Size);
	if (Current.Mode == EWindowMode::Fullscreen) Exclusive.AddUnique(Current.Size);
	if (Windowed.IsEmpty()) Windowed.Add(FIntPoint(FMath::Min(1280, Desktop.X), FMath::Min(720, Desktop.Y)));
	auto Less = [](FIntPoint A, FIntPoint B) { return A.X == B.X ? A.Y < B.Y : A.X < B.X; };
	Windowed.Sort(Less);
	Exclusive.Sort(Less);
}

bool FEGDisplayOptions::StepMode()
{
	if (IsTesting() || Windowed.IsEmpty()) return false;
	if (Draft.Mode != EWindowMode::WindowedFullscreen) LastSize = Draft.Size;
	if (Draft.Mode == EWindowMode::Windowed)
	{
		Draft = {NativeSize, EWindowMode::WindowedFullscreen};
	}
	else if (Draft.Mode == EWindowMode::WindowedFullscreen && !Exclusive.IsEmpty())
	{
		const auto Size = Saved.Mode == EWindowMode::Fullscreen ? Saved.Size : NativeSize;
		Draft = {Exclusive.Contains(Size) ? Size : Exclusive.Last(), EWindowMode::Fullscreen};
	}
	else
	{
		const auto Size = Saved.Mode == EWindowMode::Windowed ? Saved.Size : LastSize;
		Draft = {Windowed.Contains(Size) ? Size : Windowed.Last(), EWindowMode::Windowed};
	}
	return true;
}

bool FEGDisplayOptions::CanResize() const
{
	return !IsTesting() && Draft.Mode != EWindowMode::WindowedFullscreen &&
		   (Draft.Mode == EWindowMode::Windowed ? Windowed.Num() : Exclusive.Num()) > 1;
}

bool FEGDisplayOptions::StepSize()
{
	if (!CanResize()) return false;
	const auto& Options = Draft.Mode == EWindowMode::Windowed ? Windowed : Exclusive;
	Draft.Size = Options[(Options.IndexOfByKey(Draft.Size) + 1) % Options.Num()];
	LastSize = Draft.Size;
	return true;
}

bool FEGDisplayOptions::Preview(double Now)
{
	if (IsTesting() || !HasChanges() || !FMath::IsFinite(Now) || Now < 0. || Draft.Size.GetMin() < 1)
	{
		return false;
	}
	Deadline = Now + 15.;
	return true;
}

int32 FEGDisplayOptions::SecondsLeft(double Now) const
{
	return IsTesting() ? FMath::Clamp(FMath::CeilToInt(Deadline - Now), 0, 15) : 0;
}

bool FEGDisplayOptions::Accept(double Now, FEGDisplayChoice Actual)
{
	if (!IsTesting() || !FMath::IsFinite(Now) || Now >= Deadline || !(Actual == Draft)) return false;
	Saved = Draft;
	Deadline = 0.;
	return true;
}

void FEGDisplayOptions::Discard()
{
	Draft = Saved;
	LastSize = Saved.Size;
	Deadline = 0.;
}
