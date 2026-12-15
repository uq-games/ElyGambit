#include "UI/EGWidgetEditorLibrary.h"
#include "UI/EGEditorProbeService.h"
#include "Features/IModularFeatures.h"
#include "Blueprint/UserWidget.h"
#include "EGViewportProjection.h"

namespace
{
 IEGEditorProbeService* FindEditorProbeService()
 {
  auto& Features = IModularFeatures::Get();
  return Features.IsModularFeatureAvailable(IEGEditorProbeService::FeatureName())
   ? &Features.GetModularFeature<IEGEditorProbeService>(IEGEditorProbeService::FeatureName()) : nullptr;
 }

}

FVector2D UEGWidgetEditorLibrary::WidgetScreenPosition(UWidget* Widget, FVector2D Normalized)
{
	return EGViewportProjection::WidgetScreenPosition(Widget, Normalized);
}

FVector2D UEGWidgetEditorLibrary::WidgetLocalSize(UWidget* Widget)
{
	return EGViewportProjection::WidgetLocalSize(Widget);
}

FVector2D UEGWidgetEditorLibrary::WorldScreenPosition(APlayerController* PC, FVector Position)
{
	return EGViewportProjection::WorldScreenPosition(PC, Position);
}

bool UEGWidgetEditorLibrary::CapturePIE(const FString& Filename)
{
 auto* Service = FindEditorProbeService();
 return Service ? Service->CapturePIE(Filename) : false;
}
bool UEGWidgetEditorLibrary::StartPIEWindow()
{
 auto* Service = FindEditorProbeService();
 return Service ? Service->StartPIEWindow() : false;
}
AEGArtPiece* UEGWidgetEditorLibrary::SpawnPresentationProbe(UEGHeroDefinition* Definition,FVector Position,FRotator Rotation)
{
 auto* Service = FindEditorProbeService();
 return Service ? Service->SpawnPresentationProbe(Definition,Position,Rotation) : nullptr;
}
bool UEGWidgetEditorLibrary::TestPointer(FVector2D Position,FName Action)
{
 auto* Service = FindEditorProbeService();
 return Service ? Service->TestPointer(Position,Action) : false;
}
bool UEGWidgetEditorLibrary::TestApplicationActivation(bool bActive)
{
 auto* Service = FindEditorProbeService();
 return Service ? Service->TestApplicationActivation(bActive) : false;
}
bool UEGWidgetEditorLibrary::TestKey(FName KeyName)
{
 auto* Service = FindEditorProbeService();
 return Service ? Service->TestKey(KeyName) : false;
}

UWidget* UEGWidgetEditorLibrary::FindNamedWidget(UUserWidget* View,FName Name)
{return IsValid(View)?View->GetWidgetFromName(Name):nullptr;}
bool UEGWidgetEditorLibrary::ProbeCombatFeedback(AEGChessUnit* Source,AEGChessUnit* Target,float Damage,float Healing,float Shield)
{
 auto* Service = FindEditorProbeService();
 return Service ? Service->ProbeCombatFeedback(Source,Target,Damage,Healing,Shield) : false;
}
bool UEGWidgetEditorLibrary::SetCombatProbeAttributes(AEGChessUnit* Unit,float MaxHealth,float Health,float Mana)
{
 auto* Service = FindEditorProbeService();
 return Service ? Service->SetCombatProbeAttributes(Unit,MaxHealth,Health,Mana) : false;
}

FVector2D UEGWidgetEditorLibrary::SetProbeRenderSize(int32 Width,int32 Height)
{
 auto* Service = FindEditorProbeService();
 return Service ? Service->SetProbeRenderSize(Width,Height) : FVector2D::ZeroVector;
}
FVector2D UEGWidgetEditorLibrary::GetProbeRenderSize()
{
 auto* Service = FindEditorProbeService();
 return Service ? Service->GetProbeRenderSize() : FVector2D::ZeroVector;
}
bool UEGWidgetEditorLibrary::CaptureProbeRender(const FString& Filename)
{
 auto* Service = FindEditorProbeService();
 return Service ? Service->CaptureProbeRender(Filename) : false;
}
bool UEGWidgetEditorLibrary::SetProbePopulationFloor(AEGCardManager* Cards,int32 Count)
{
 auto* Service = FindEditorProbeService();
 return Service ? Service->SetProbePopulationFloor(Cards,Count) : false;
}
AEGChessUnit* UEGWidgetEditorLibrary::SpawnCombatProbeDuplicate(AEGChessUnit* Source,FVector Point)
{
 auto* Service = FindEditorProbeService();
 return Service ? Service->SpawnCombatProbeDuplicate(Source,Point) : nullptr;
}
