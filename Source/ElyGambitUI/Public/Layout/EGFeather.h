#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "EGFeather.generated.h"

/** Resolution-independent gradient brush. Stops are authored in the WBP, in local space. */
UCLASS()
class ELYGAMBITUI_API UEGFeather : public UWidget
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, Category = "Gradient")
	FLinearColor Start = FLinearColor::Transparent;
	UPROPERTY(EditAnywhere, Category = "Gradient")
	FLinearColor Middle = FLinearColor::White;
	UPROPERTY(EditAnywhere, Category = "Gradient")
	FLinearColor End = FLinearColor::Transparent;
	UPROPERTY(EditAnywhere, Category = "Gradient", meta = (ClampMin = ".01", ClampMax = ".99"))
	float Peak = .5f;
	UPROPERTY(EditAnywhere, Category = "Gradient")
	bool bDown = false;
	UPROPERTY(EditAnywhere, Category = "Gradient")
	float Radius = 0.f;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
};
