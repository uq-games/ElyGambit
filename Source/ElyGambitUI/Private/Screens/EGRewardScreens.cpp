#include "Screens/EGRewardScreens.h"

#include "CommonTextBlock.h"
#include "Components/DynamicEntryBox.h"
#include "Components/Image.h"
#include "Engine/Texture2D.h"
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
	Signet = Entry;
	SignetTitle->SetText(Entry.Name);
	SignetClass->SetText(Entry.Category);
	State->SetText(Entry.Availability);
	Description->SetText(Entry.Description);
	Portrait->SetBrushFromTexture(Entry.Artwork);
	Symbol->SetBrushFromTexture(Entry.Icon);
	ReflectSelection(NAME_None);
}

void UEGSignetCard::ReflectSelection(FName Choice)
{
	SelectedId = Choice;
	const bool bChosen = !Choice.IsNone() && Choice == Signet.Id;
	Highlight->SetVisibility(EGView::Label(bChosen || IsHovered()));
	SelectedMark->SetVisibility(EGView::Label(bChosen));
}

void UEGSignetCard::NativeOnClicked()
{
	Super::NativeOnClicked();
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
		Highlight->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
}

void UEGSignetCard::NativeOnUnhovered()
{
	Super::NativeOnUnhovered();
	if (Highlight)
	{
		Highlight->SetVisibility(EGView::Label(!SelectedId.IsNone() && SelectedId == Signet.Id));
	}
}

void UEGSignetShortcut::Present(const FEGSignetChoice& Entry)
{
	ItemId = Entry.Id;
	Symbol->SetBrushFromTexture(Entry.Icon);
	RouteFrame->SetVisibility(EGView::Label(Entry.bRoute));
	Inactive->SetVisibility(EGView::Label(!Entry.bEffective));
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
