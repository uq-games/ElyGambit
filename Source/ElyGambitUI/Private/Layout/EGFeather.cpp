#include "Layout/EGFeather.h"
#include "Rendering/DrawElements.h"
#include "Widgets/SLeafWidget.h"

namespace
{
	class SEGFeather final : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SEGFeather) {}
		SLATE_END_ARGS()
		void Construct(const FArguments&, UEGFeather* Widget) { Source = Widget; }
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(32., 4.); }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Area, const FSlateRect&,
							  FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style,
							  bool) const override
		{
			const auto* Brush = Source.Get();
			if (!Brush)
			{
				return Layer;
			}
			const FVector2f Size(Area.GetLocalSize());
			const FVector2f Axis = Brush->bDown ? FVector2f(0, Size.Y) : FVector2f(Size.X, 0);
			const auto Tint = Style.GetColorAndOpacityTint();
			TArray<FSlateGradientStop> Stops;
			Stops.Emplace(FVector2f::ZeroVector, Brush->Start * Tint);
			Stops.Emplace(Axis * Brush->Peak, Brush->Middle * Tint);
			Stops.Emplace(Axis, Brush->End * Tint);
			const float R = Brush->Radius;
			FSlateDrawElement::MakeGradient(Elements, Layer, Area.ToPaintGeometry(), MoveTemp(Stops),
											Brush->bDown ? Orient_Horizontal : Orient_Vertical, ESlateDrawEffect::None,
											FVector4f(R, R, R, R));
			return Layer;
		}

	private:
		TWeakObjectPtr<UEGFeather> Source;
	};
} // namespace

TSharedRef<SWidget> UEGFeather::RebuildWidget()
{
	return SNew(SEGFeather, this);
}
