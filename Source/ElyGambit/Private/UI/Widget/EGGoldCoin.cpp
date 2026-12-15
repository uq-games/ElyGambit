#include "UI/Widget/EGGoldCoin.h"
#include "EGGameConfigDataAsset.h"
#include "Engine/Texture2D.h"

TSharedRef<SWidget> UEGGoldCoin::RebuildWidget()
{
 // Keep existing UImage bindings. The brush owns the texture for GC and the
 // saved Widget Blueprint brush reference includes the source icon in cooking.
 if(auto* Texture=EGGameData::Load<UTexture2D>(TEXT("T_HonkaiEnergy")))
 {
  SetBrushFromTexture(Texture,false);
  SetDesiredSizeOverride(FVector2D(24,24));
  SetColorAndOpacity(FLinearColor::White);
 }
 return Super::RebuildWidget();
}
