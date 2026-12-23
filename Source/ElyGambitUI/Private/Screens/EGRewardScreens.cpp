#include "Screens/EGRewardScreens.h"

#include "CommonTextBlock.h"
#include "Components/DynamicEntryBox.h"
#include "Components/Image.h"
#include "Components/RichTextBlock.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/World.h"
#include "Layout/EGViewModelSubsystem.h"
#include "ViewModels/EGViewText.h"

namespace
{
	UEGStigmataViewModel* ResolveSignets(const UUserWidget& Source)
	{
		if (Source.IsDesignTime() || !Source.GetWorld() || Source.GetWorld()->bIsTearingDown)
		{
			return nullptr;
		}
		auto* UI = Source.GetWorld()->GetSubsystem<UEGViewModelSubsystem>();
		return UI && !UI->IsClosing() ? UI->Model<UEGStigmataViewModel>() : nullptr;
	}
} // namespace

void UEGSignetCard::Present(const FEGSignetChoice& Entry)
{
	CancelSeal();
	ResetHold();
	bCommitted = false;
	FocusAmount = 0.f;
	SetRenderScale(FVector2D(1.));
	SetRenderTranslation(FVector2D::ZeroVector);
	SetRenderOpacity(1.f);
	FrameMaterial = Highlight->GetDynamicMaterial();
	FillMaterial = HoldProgress->GetDynamicMaterial();
	ensure(FrameMaterial && FillMaterial);
	// The arrow occupies only the central six percent of the source print.
	auto MarkBrush = SelectedMark->GetBrush();
	MarkBrush.SetUVRegion(FBox2D(FVector2D(.439,.415), FVector2D(.561,.585)));
	SelectedMark->SetBrush(MarkBrush);
	FocusGlow->SetRenderOpacity(0.f);
	FocusGlow->SetVisibility(ESlateVisibility::HitTestInvisible);
	FocusGlow->SetColorAndOpacity(Entry.bRoute ? FLinearColor(1.f, .7f, .45f) :
		Entry.Members.IsEmpty() ? FLinearColor(1.f, .8f, .92f) : FLinearColor(.62f, .8f, 1.f));
	Signet = Entry;
	SetIsEnabled(!Entry.bRoute || Entry.bEffective);
	SignetTitle->SetText(Entry.Name);
	SignetClass->SetText(Entry.Category);
	State->SetText(Entry.Availability);
	State->SetVisibility(EGView::Label(Entry.Members.IsEmpty() && !Entry.Availability.IsEmpty()));
	Engraving->SetText(EGView::Highlight(Entry.Description));
	UImage* Chips[] = {BondPill0, BondPill1, BondPill2};
	UCommonTextBlock* Labels[] = {BondLabel0, BondLabel1, BondLabel2};
	for (int32 I = 0; I < 3; ++I)
	{
		const bool bMember = Entry.Members.IsValidIndex(I);
		Chips[I]->SetVisibility(EGView::Label(bMember));
		Labels[I]->SetVisibility(EGView::Label(bMember));
		if (bMember)
		{
			const FVector2D Shift(Entry.Members.Num() == 2 ? 74. : 0., 0.);
			const bool bOn = Entry.Present[I];
			Chips[I]->SetRenderTranslation(Shift);
			Labels[I]->SetRenderTranslation(Shift);
			Labels[I]->SetText(FText::FromString(Entry.Members[I].ToString() + (bOn ? TEXT(" ✓") : TEXT(" ×"))));
			Chips[I]->SetRenderOpacity(bOn ? 1.f : .35f);
			Labels[I]->SetRenderOpacity(bOn ? 1.f : .46f);
		}
	}
	HoldProgress->SetRenderTransformPivot(FVector2D(.5, .5));
	ApplyPortraits(Entry);
	ReflectSelection(NAME_None);
}

void UEGSignetCard::ApplyPortraits(const FEGSignetChoice& Entry)
{
	// The designer owns the group composition. Never infer gameplay eligibility from the illustration.
	const auto* Group = Compositions.FindByPredicate([&](const auto& Layout) { return Layout.Choice == Entry.Id; });
	const int32 Count = Group ? Group->Members.Num() : 0;
	const bool bGroup = Count == 2 || Count == 3;
	auto Frame = [](UImage& Face, UTexture2D* Art, const FLinearColor& UV, float Feather)
	{
		if (auto* Clean = Face.GetDynamicMaterial())
		{
			Clean->SetTextureParameterValue(TEXT("PortraitTexture"), Art);
			Clean->SetVectorParameterValue(TEXT("CropUV"), FLinearColor(UV.R, UV.G, Feather, UV.A));
			auto Brush = Face.GetBrush();
			Brush.SetUVRegion(FBox2D(FVector2D(UV.R, UV.B), FVector2D(UV.G, UV.A)));
			Face.SetBrush(Brush);
		}
	};
	Portrait->SetVisibility(bGroup ? ESlateVisibility::Hidden : ESlateVisibility::HitTestInvisible);
	Symbol->SetBrushFromTexture(Entry.Icon);
	if (!bGroup)
	{
		const auto UV = Count == 1 ? Group->Members[0].Crop : FLinearColor(0.f, 1.f, 0.f, 1.f);
		Frame(*Portrait, Entry.Artwork, UV, Count == 1 ? .029f : .056f);
		// Match the authored box to the real aspect ratio of this crop.
		const auto* Art = Entry.Artwork.Get();
		const double Aspect = Art && Art->GetSizeY() > 0 ?
			(Art->GetSizeX() * (UV.G - UV.R)) / FMath::Max(.01f, Art->GetSizeY() * (UV.A - UV.B)) : 1.;
		Portrait->SetRenderScale(FVector2D(FMath::Clamp(Aspect * 400. / 548., .47, .91), 1.));
	}
	UImage* Faces[] = {LeftPortrait, RightPortrait, MiddlePortrait};
	UImage* Crests[] = {LeftCrest, RightCrest, MiddleCrest};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Faces); ++Index)
	{
		const bool bUsed = bGroup && Index < Count;
		const auto Usage = bUsed ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden;
		Faces[Index]->SetVisibility(Usage);
		Crests[Index]->SetVisibility(Usage);
		if (!bUsed)
		{
			continue;
		}
		const auto& Member = Group->Members[Index];
		Frame(*Faces[Index], Member.Art, Member.Crop, .038f);
		const double Shift = Count == 2 ? (Index == 0 ? 35. : -35.) : 0.;
		Faces[Index]->SetRenderTranslation(FVector2D(Shift, Count == 2 ? -16. : 0.));
		Faces[Index]->SetRenderScale(Count == 2 ? FVector2D(1.08, 1.08) : FVector2D(1.));
		Crests[Index]->SetBrushFromTexture(Member.Crest);
		Crests[Index]->SetRenderTranslation(FVector2D(Shift, 0.));
		Crests[Index]->SetRenderOpacity(.78f);
	}
}

void UEGSignetCard::ReflectSelection(FName Choice)
{
	SelectedId = Choice;
	DrawSelection(0.f, 0.f);
}

void UEGSignetCard::ResetHold()
{
	PressTime = -1.;
	bHoldSound = false;
	LastPercent = -2;
}

void UEGSignetCard::TrySeal(double Now)
{
	if (PressTime < 0. || Now - PressTime < HoldSeconds || bCommitted)
	{
		return;
	}
	auto* VM = ResolveSignets(*this);
	if (VM && VM->BeginSeal(Signet.Id, Signet.Revision))
	{
		bCommitted = true;
		FlashStart = Now;
	}
	ResetHold();
}

void UEGSignetCard::CancelSeal()
{
	if (FlashStart >= 0.)
	{
		FlashStart = -1.;
		if (auto* VM = ResolveSignets(*this))
		{
			VM->EndSeal(Signet.Id, Signet.Revision, false);
		}
	}
}

void UEGSignetCard::NativeOnPressed()
{
	Super::NativeOnPressed();
	if (FlashStart < 0.)
	{
		bCommitted = false;
		PressTime = FPlatformTime::Seconds();
	}
}

void UEGSignetCard::NativeOnReleased()
{
	// A release can arrive between two UI ticks. A completed hold owns its short
	// flash even if the player lifts the pointer immediately after the threshold.
	if (IsHovered())
	{
		TrySeal(FPlatformTime::Seconds());
	}
	ResetHold();
	Super::NativeOnReleased();
}

void UEGSignetCard::NativeDestruct()
{
	CancelSeal();
	ResetHold();
	Super::NativeDestruct();
}

void UEGSignetCard::DrawSelection(float Progress, float Flash)
{
	const bool bChosen = !SelectedId.IsNone() && SelectedId == Signet.Id;
	const bool bCharging = Progress > 0.f || FlashStart >= 0.;
	const float Strength = bChosen ? 1.f : FMath::Max(.42f * FocusAmount, .86f * Progress);
	FocusGlow->SetRenderOpacity(FMath::Min(1.f, FocusAmount * .69f + Flash * .08f));
	SetRenderOpacity(bChosen || bCharging ? 1.f : FMath::Lerp(SelectedId.IsNone() ? .92f : .72f, 1.f, FocusAmount));
	SetRenderScale(FVector2D(1. + .021 * FocusAmount + .009 * Flash));
	SetRenderTranslation(FVector2D(0., -11. * FocusAmount));
	if (FrameMaterial)
	{
		FrameMaterial->SetVectorParameterValue(TEXT("State"), FLinearColor(Strength, Progress, Flash, 0.));
	}
	if (FillMaterial)
	{
		FillMaterial->SetScalarParameterValue(TEXT("Progress"), Progress);
	}
	Highlight->SetRenderOpacity(Strength);
	SelectedMark->SetRenderOpacity(bChosen ? 1.f : 0.f);
	SelectedMark->SetRenderTranslation(FVector2D(0., 3. * Flash));
	SelectedMark->SetRenderScale(FVector2D(1. + .23 * Flash));
	ActivePlate->SetRenderOpacity(FMath::Min(1.f, Strength * .7f + Flash));
	ActivePlate->SetRenderScale(FVector2D(.48 + .52 * Strength, .54 + .31 * Flash));
	HoldRing->SetRenderOpacity(.36f * FocusAmount);
	HoldProgress->SetRenderOpacity(bCharging ? 1.f : 0.f);
	// The ring's right edge is one design unit from the heading. Pulse inward,
	// keeping the fully lit stroke outside the crest and inside its own slot.
	HoldProgress->SetRenderScale(FVector2D(1. - .065 * Flash));
	HoldLabel->SetRenderOpacity(FocusAmount);
	const int32 Percent = bCharging ? FMath::FloorToInt(Progress * 100.f) : INDEX_NONE;
	if (Percent != LastPercent || HoldLabel->GetText().IsEmpty())
	{
		LastPercent = Percent;
		const FString Text = Percent < 0 ? TEXT("长按铭刻") :
			Percent == 100 ? TEXT("铭刻完成") : FString::Printf(TEXT("铭刻中　%d%%"), Percent);
		HoldLabel->SetText(FText::FromString(Text));
	}
}

void UEGSignetCard::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);
	const bool bFocused = IsHovered() || SelectedId == Signet.Id || PressTime >= 0. || FlashStart >= 0.;
	const float PreviousFocus = FocusAmount;
	FocusAmount = FMath::FInterpTo(FocusAmount, bFocused ? 1.f : 0.f, DeltaTime, 16.f);
	const double Now = FPlatformTime::Seconds();
	if (PressTime >= 0.)
	{
		auto* VM = ResolveSignets(*this);
		if (!VM || !IsPressed() || VM->Revision() != Signet.Revision)
		{
			ResetHold();
		}
		else
		{
			if (Now - PressTime >= .25 && !bHoldSound)
			{
				bHoldSound = true;
				VM->Session().PlayUI(TEXT("StigmaHold"));
			}
			TrySeal(Now);
		}
	}
	if (FlashStart >= 0.)
	{
		const double Age = Now - FlashStart;
		if (Age >= FlashSeconds)
		{
			FlashStart = -1.;
			if (auto* VM = ResolveSignets(*this))
			{
				VM->EndSeal(Signet.Id, Signet.Revision, true);
			}
			return;
		}
		DrawSelection(1.f, FMath::Sin(UE_PI * FMath::Sqrt(Age / FlashSeconds)));
		return;
	}
	if (PreviousFocus != FocusAmount || PressTime >= 0. || LastPercent != INDEX_NONE)
	{
		const float Progress = PressTime >= 0. ? FMath::Clamp((Now - PressTime) / HoldSeconds, 0., 1.) : 0.f;
		DrawSelection(Progress, 0.f);
	}
}

void UEGSignetCard::NativeOnClicked()
{
	Super::NativeOnClicked();
	if (bCommitted)
	{
		return;
	}
	if (auto* Model = ResolveSignets(*this))
	{
		Model->Select(Signet.Id, Signet.Revision);
	}
}

void UEGSignetCard::NativeOnHovered()
{
	Super::NativeOnHovered();
	if (auto* Model = ResolveSignets(*this))
	{
		Model->Session().PlayUI(TEXT("StigmaHover"));
	}
}

void UEGSignetCard::NativeOnUnhovered()
{
	ResetHold();
	Super::NativeOnUnhovered();
}

void UEGSignetShortcut::Present(const FEGSignetChoice& Entry)
{
	ItemId = Entry.Id;
	ImprintStart = Entry.ImprintStart;
	Symbol->SetBrushFromTexture(Entry.Icon);
	DrawImprint();
	RouteFrame->SetVisibility(EGView::Label(Entry.bRoute));
	Inactive->SetVisibility(EGView::Label(!Entry.bEffective));
}

void UEGSignetShortcut::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);
	if (ImprintStart >= 0.)
	{
		DrawImprint();
	}
}

void UEGSignetShortcut::DrawImprint()
{
	const double Age = FPlatformTime::Seconds() - ImprintStart;
	if (ImprintStart < 0. || Age >= .85)
	{
		ImprintStart = -1.;
		Symbol->SetRenderScale(FVector2D(1.));
		Symbol->SetRenderTranslation(FVector2D::ZeroVector);
		Imprint->SetRenderOpacity(0.f);
		Gleam->SetRenderOpacity(0.f);
		return;
	}
	const double Lift = FMath::Clamp(Age / .24, 0., 1.);
	const double Tail = FMath::Clamp((Age - .16) / .69, 0., 1.);
	const double Kick = FMath::Exp(-6. * Age);
	Symbol->SetRenderScale(FVector2D(1. - .56 * Kick * FMath::Cos(Age * 17.)));
	Symbol->SetRenderTranslation(FVector2D(0., 16. * (1. - Lift) * (1. - Lift)));
	Imprint->SetRenderScale(FVector2D(.52 + .48 * Lift + .32 * Tail));
	Imprint->SetRenderOpacity(Lift * (1. - Tail) * .94);
	Gleam->SetRenderTranslation(FVector2D(0., -12. + 24. * Tail));
	Gleam->SetRenderOpacity(FMath::Sin(UE_PI * Tail) * (1. - Tail));
}

void UEGSignetShortcut::NativeOnClicked()
{
	Super::NativeOnClicked();
	if (auto* Model = ResolveSignets(*this))
	{
		Model->Preview(ItemId);
	}
}

void UEGSignetShortcut::NativeOnHovered()
{
	Super::NativeOnHovered();
	if (auto* Model = ResolveSignets(*this))
	{
		Model->Preview(ItemId);
	}
}

void UEGSignetShortcut::NativeOnUnhovered()
{
	Super::NativeOnUnhovered();
	if (auto* Model = ResolveSignets(*this))
	{
		Model->ClearPreview(ItemId);
	}
}

void UEGRewardChoice::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	ConfirmChoice->OnClicked().AddUObject(Session().Model<UEGStigmataViewModel>(), &UEGStigmataViewModel::Confirm);
}

UWidget* UEGRewardChoice::NativeGetDesiredFocusTarget() const
{
	if (Options && Options->GetAllEntries().Num() > 0)
	{
		return Options->GetAllEntries()[0];
	}
	return ConfirmChoice;
}

void UEGRewardChoice::SetChoices(const TArray<FEGSignetChoice>& Entries)
{
	if (!Options)
	{
		return;
	}
	Options->Reset();
	for (const auto& Item : Entries)
	{
		auto* Card = Options->CreateEntry<UEGSignetCard>();
		if (!ensure(Card))
		{
			return;
		}
		Card->Present(Item);
		Card->ReflectSelection(Selection);
	}
}

void UEGRewardChoice::SetSelectedChoice(FName Chosen)
{
	Selection = Chosen;
	if (Options)
	{
		for (auto* Item : Options->GetAllEntries())
		{
			if (auto* Card = Cast<UEGSignetCard>(Item))
			{
				Card->ReflectSelection(Chosen);
			}
		}
	}
}

void UEGRunResult::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	Retry->OnClicked().AddUObject(&Session(), &UEGViewModelSubsystem::RetryFinal);
	NewRun->OnClicked().AddUObject(&Session(), &UEGViewModelSubsystem::Restart);
	ToTitle->OnClicked().AddUObject(&Session(), &UEGViewModelSubsystem::MainMenu);
}
