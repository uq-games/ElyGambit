#include "Screens/EGBoardScreens.h"

#include "CommonTextBlock.h"
#include "Components/CanvasPanel.h"
#include "Components/Image.h"
#include "Components/ProgressBar.h"
#include "EGGameConfigDataAsset.h"
#include "EGGameplayTags.h"
#include "Game/EGChessPlayerController.h"
#include "Layout/EGRootLayoutWidget.h"
#include "Layout/EGViewModelSubsystem.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Run/EGRunDirectorSubsystem.h"

void UEGBoardHUD::ConfigurePressure()
{
	PressureButton->OnClicked().AddUObject(this, &ThisClass::TogglePressure);
	const auto& Balance = EGGameData::Balance();
	for (int32 I = 0; I < Balance.CorruptionTiers.Num(); ++I)
	{
		auto* Point = Cast<UEGActionButton>(GetWidgetFromName(*FString::Printf(TEXT("Tier%d"), I)));
		if (ensure(Point)) Point->OnClicked().AddUObject(this, &ThisClass::InspectPressure, I);
	}
	PressureSheet->SetRenderTransformPivot(FVector2D(.5, 0.));
	ThreatArrow->SetRenderTransformPivot(FVector2D(.5, .5));
	PressureSheet->SetVisibility(ESlateVisibility::Hidden);
	SkipAfterImpact->SetVisibility(ESlateVisibility::Hidden);
	SkipPlate->SetVisibility(ESlateVisibility::Hidden);
	DeltaPlate->SetVisibility(ESlateVisibility::Hidden);
	Seconds->SetColorAndOpacity(FSlateColor(FLinearColor::White));
}

bool UEGBoardHUD::ClosePressure()
{
	const bool bWasOpen = bPressureOpen;
	bPressureOpen = false;
	if (bWasOpen)
	{
		PressureSheet->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	return bWasOpen;
}

void UEGBoardHUD::TogglePressure()
{
	if (ClosePressure()) return;
	auto& UI = Session();
	auto* PC = UI.Player();
	if (!PC || PC->IsDragging() || UI.IsClosing() || !UI.Layout() || !UI.Scene() ||
		UI.Scene()->State() != EEGSceneState::Board || UI.Layout()->Active(EGTags::UILayerModal))
	{
		return;
	}
	if (auto* Drawer = UI.Layout()->Active(EGTags::UILayerGameMenu))
	{
		if (!Drawer->AllowsBoardInput()) return;
		UI.Back();
	}
	auto* VM = UI.Model<UEGMatchViewModel>();
	if (VM->MapVisible != ESlateVisibility::Collapsed) VM->ToggleStages();
	HoverUnit(nullptr, FVector2D::ZeroVector);
	HoverCard(nullptr, nullptr);
	PressureSheet->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	bPressureOpen = true;
	InspectPressure(INDEX_NONE);
	UI.PlayUI(TEXT("Hover"));
}

void UEGBoardHUD::InspectPressure(int32 Point)
{
	if (!bPressureOpen) return;
	const auto Display = Session().Model<UEGMatchViewModel>()->DescribePressure(
		PressureSelection == Point ? INDEX_NONE : Point);
	if (Display.Active == INDEX_NONE)
	{
		ClosePressure();
		return;
	}
	PressureSelection = Display.Selection;
	PressureTier->SetText(Display.Title);
	PressureTier->SetColorAndOpacity(FSlateColor(Display.Active == Display.Selection ?
		FLinearColor(.22f, 1.f, .68f) : FLinearColor(1.f, .80f, .41f)));
	PressureResult->SetText(Display.Outcome);
	const auto SetStat = [](UCommonTextBlock& Label, int32 Value)
	{
		Label.SetText(FText::FromString(Value == 0 ? TEXT("0%") : FString::Printf(TEXT("%+d%%"), Value)));
		Label.SetColorAndOpacity(FSlateColor(Value < 0 ? FLinearColor(.24f, 1.f, .72f) :
			Value > 0 ? FLinearColor(1.f, .8f, .48f) : FLinearColor(.88f, .96f, 1.f)));
	};
	SetStat(*PressureAttack, Display.Modifiers.X);
	SetStat(*PressureDefense, Display.Modifiers.Y);
	SetStat(*PressureHealth, Display.Modifiers.Z);
	PressureArmy->SetText(Display.Army);
	PressureStore->SetText(Display.Shop);
	PressureNote->SetText(Display.Note);
	const int32 Count = EGGameData::Balance().CorruptionTiers.Num();
	for (int32 I = 0; I <= Count; ++I)
	{
		if (auto* Label = Cast<UCommonTextBlock>(GetWidgetFromName(*FString::Printf(TEXT("Threshold%d"), I))))
		{
			Label->SetColorAndOpacity(FSlateColor(I == PressureSelection ? FLinearColor(1.f, .84f, .52f) :
				I <= Display.Active ? FLinearColor(.39f, 1.f, .73f) : FLinearColor(.56f, .64f, .68f)));
		}
	}
	if (auto* Meter = ThreatFlow->GetDynamicMaterial())
	{
		Meter->SetVectorParameterValue(TEXT("State"), FLinearColor(Display.Fill, float(PressureSelection) / Count, 1.f));
	}
}

void UEGBoardHUD::EnterSettlement(bool bActive)
{
	bInSettlement = bActive;
	if (bActive)
	{
		ClosePressure();
		HoverCard(nullptr, nullptr);
		HoverUnit(nullptr, FVector2D::ZeroVector);
	}
	GetRootWidget()->SetVisibility(bActive ? ESlateVisibility::HitTestInvisible : ESlateVisibility::SelfHitTestInvisible);
	ThreatArrow->SetVisibility(bActive ? ESlateVisibility::Hidden : ESlateVisibility::HitTestInvisible);
	SkipAfterImpact->SetVisibility(ESlateVisibility::Hidden);
	SkipPlate->SetVisibility(ESlateVisibility::Hidden);
	DeltaPlate->SetVisibility(ESlateVisibility::Hidden);
	Seconds->SetColorAndOpacity(FSlateColor(FLinearColor::White));
	Pressure->SetRenderScale(FVector2D(1.));
	Seconds->SetRenderScale(FVector2D(1.));
	Threat->SetRenderScale(FVector2D(1.));
	Threat->SetFillColorAndOpacity(FLinearColor(.22f, 1.f, .68f));
}

void UEGBoardHUD::AnimatePressure(float Delta)
{
	if (IsDesignTime() || !IsActivated() || Session().IsClosing()) return;
	if ((bPressureOpen || PressureEase > 0.f) && (bInSettlement || Session().Layout()->Active(EGTags::UILayerGameMenu) ||
		Session().Layout()->Active(EGTags::UILayerModal) || Session().Model<UEGHandViewModel>()->bDragging))
	{
		ClosePressure();
		// An overlapping drawer takes ownership in this frame. Do not crossfade two sets of labels.
		PressureEase = 0.f;
		ThreatArrow->SetRenderTransformAngle(0.f);
		PressureSheet->SetVisibility(ESlateVisibility::Hidden);
	}
	if (bPressureOpen || PressureEase > 0.f)
	{
		PressureEase = FMath::FInterpConstantTo(PressureEase, bPressureOpen ? 1.f : 0.f, Delta, 5.75f);
		const float Ease = FMath::SmoothStep(0.f, 1.f, PressureEase);
		// The upper edge is pinned. Even at the start of the reveal the scale never
		// brings the node labels across the pressure button.
		PressureSheet->SetRenderOpacity(bPressureOpen ? .70f + .30f * Ease : Ease);
		PressureSheet->SetRenderScale(FVector2D(.987 + .013 * Ease, .898 + .102 * Ease));
		ThreatArrow->SetRenderTransformAngle(180.f * Ease);
		if (!bPressureOpen && PressureEase <= 0.f) PressureSheet->SetVisibility(ESlateVisibility::Hidden);
	}
	if (!bInSettlement)
	{
		ThreatArrow->SetRenderScale(FVector2D(PressureButton->IsHovered() ? 1.27 : 1.));
		return;
	}
	const auto* Scene = Session().Scene();
	if (!Scene) return;
	const float Age = Scene->SettlementImpactAge();
	const float Flash = FMath::SmoothStep(0.f, .09f, Age) * (1.f - FMath::SmoothStep(.09f, .52f, Age));
	const bool bLoss = !Session().Director().Settlement().bWon;
	Threat->SetFillColorAndOpacity(bLoss ? FLinearColor(1.f, .16f, .29f) : FLinearColor(.22f, 1.f, .68f));
	Pressure->SetRenderScale(FVector2D(1.f + .25f * Flash));
	const auto& Flow = Session().Director();
	const bool bDelta = Age >= 0.f && Flow.ProjectedCorruption() != Flow.Corruption();
	DeltaPlate->SetVisibility(bDelta ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	Seconds->SetColorAndOpacity(FSlateColor(bLoss ? FLinearColor(1.f, .39f, .39f) : FLinearColor(.40f, 1.f, .71f)));
	Seconds->SetRenderScale(FVector2D(1.f + .18f * Flash));
	Threat->SetRenderScale(FVector2D(1.f, 1.f + 1.1f * Flash));
	const auto Hint = Scene->CanSkipSettlement() ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden;
	SkipAfterImpact->SetVisibility(Hint);
	SkipPlate->SetVisibility(Hint);
}
