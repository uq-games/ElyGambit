#include "UI/EGWidgetEditorLibrary.h"
#include "UI/EGWidgetAuthoringService.h"
#include "UI/EGEditorProbeService.h"
#include "Features/IModularFeatures.h"
#include "Blueprint/UserWidget.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Widgets/SViewport.h"
namespace
{
 IEGEditorProbeService* FindEditorProbeService()
 {
  auto& Features = IModularFeatures::Get();
  return Features.IsModularFeatureAvailable(IEGEditorProbeService::FeatureName())
   ? &Features.GetModularFeature<IEGEditorProbeService>(IEGEditorProbeService::FeatureName()) : nullptr;
 }

 IEGWidgetAuthoringService* FindWidgetAuthoringService()
 {
  auto& Features=IModularFeatures::Get();
  if(!Features.IsModularFeatureAvailable(IEGWidgetAuthoringService::FeatureName()))
  { UE_LOG(LogTemp,Warning,TEXT("EG widget authoring service is unavailable")); return nullptr; }
  return &Features.GetModularFeature<IEGWidgetAuthoringService>(IEGWidgetAuthoringService::FeatureName());
 }
}
bool UEGWidgetEditorLibrary::RenamePlannedAssets(const TArray<UObject*>& Assets,const TArray<FString>& Destinations)
{ auto* Service=FindWidgetAuthoringService(); return Service && Service->RenamePlannedAssets(Assets,Destinations); }
bool UEGWidgetEditorLibrary::MigrateWidgetNames(UObject* Object,const TMap<FName,FString>& Names)
{ auto* Service=FindWidgetAuthoringService(); return Service && Service->MigrateWidgetNames(Object,Names); }
bool UEGWidgetEditorLibrary::BuildBoardUIAssets()
{ auto* Service=FindWidgetAuthoringService(); return Service && Service->BuildBoardUIAssets(); }
bool UEGWidgetEditorLibrary::BuildWidgetAssets(bool bRebuild,bool bSaveAssets)
{ auto* Service=FindWidgetAuthoringService(); return Service && Service->BuildWidgetAssets(bRebuild,bSaveAssets); }
bool UEGWidgetEditorLibrary::ApplyBattleUIAssets(bool bSaveAssets)
{ auto* Service=FindWidgetAuthoringService(); return Service && Service->ApplyBattleUIAssets(bSaveAssets); }
bool UEGWidgetEditorLibrary::ApplyUnitVitalsAssets()
{ auto* Service=FindWidgetAuthoringService(); return Service && Service->ApplyUnitVitalsAssets(); }
bool UEGWidgetEditorLibrary::ApplyShopMotionAssets()
{ auto* Service=FindWidgetAuthoringService(); return Service && Service->ApplyShopMotionAssets(); }
bool UEGWidgetEditorLibrary::ApplyBoardCompositionAssets()
{ auto* Service=FindWidgetAuthoringService(); return Service && Service->ApplyBoardCompositionAssets(); }
bool UEGWidgetEditorLibrary::BuildRunPanelAsset(bool bSaveAssets)
{ auto* Service=FindWidgetAuthoringService(); return Service && Service->BuildRunPanelAsset(bSaveAssets); }
bool UEGWidgetEditorLibrary::ApplyCardInformationViews()
{ auto* Service=FindWidgetAuthoringService(); return Service && Service->ApplyCardInformationViews(); }
bool UEGWidgetEditorLibrary::RebuildPinnedUnitInformation()
{ auto* Service=FindWidgetAuthoringService(); return Service && Service->RebuildPinnedUnitInformation(); }
bool UEGWidgetEditorLibrary::ApplyGeneratedBoardControls()
{ auto* Service=FindWidgetAuthoringService(); return Service && Service->ApplyGeneratedBoardControls(); }
bool UEGWidgetEditorLibrary::RenderGeneratedControlSheet(const FString& Filename,FVector2D Size,bool bShopOpen)
{ auto* Service=FindWidgetAuthoringService(); return Service && Service->RenderGeneratedControlSheet(Filename,Size,bShopOpen); }
bool UEGWidgetEditorLibrary::RemoveCompanionCatalogue()
{ auto* Service=FindWidgetAuthoringService(); return Service && Service->RemoveCompanionCatalogue(); }
bool UEGWidgetEditorLibrary::ApplyOfficialCardAssets(const TMap<FName,UTexture2D*>& Artwork,const TArray<UEGHeroDefinition*>& Companions)
{ auto* Service=FindWidgetAuthoringService(); return Service && Service->ApplyOfficialCardAssets(Artwork,Companions); }
bool UEGWidgetEditorLibrary::ApplyReferenceShopUI()
{ auto* Service=FindWidgetAuthoringService(); return Service && Service->ApplyReferenceShopUI(); }
bool UEGWidgetEditorLibrary::ApplyShopDeploymentAssets()
{ auto* Service=FindWidgetAuthoringService(); return Service && Service->ApplyShopDeploymentAssets(); }
bool UEGWidgetEditorLibrary::ApplyShopPriceBadge()
{ auto* Service=FindWidgetAuthoringService(); return Service && Service->ApplyShopPriceBadge(); }
bool UEGWidgetEditorLibrary::ApplyUIExperienceAssets()
{ auto* Service=FindWidgetAuthoringService(); return Service && Service->ApplyUIExperienceAssets(); }

FVector2D UEGWidgetEditorLibrary::WidgetScreenPosition(UWidget* Widget,FVector2D Normalized)
{
    if(!IsValid(Widget))return FVector2D::ZeroVector;
    const auto& Geometry=Widget->GetCachedGeometry();
    return Geometry.LocalToAbsolute(Geometry.GetLocalSize()*Normalized);
}
FVector2D UEGWidgetEditorLibrary::WidgetLocalSize(UWidget* Widget)
{return IsValid(Widget)?Widget->GetCachedGeometry().GetLocalSize():FVector2D::ZeroVector;}
FVector2D UEGWidgetEditorLibrary::WorldScreenPosition(APlayerController* PC,FVector Position)
{
    if(!IsValid(PC)||!PC->GetWorld()->GetGameViewport())return FVector2D::ZeroVector;
    const auto View=PC->GetWorld()->GetGameViewport()->GetGameViewportWidget();
    if(!View.IsValid())return FVector2D::ZeroVector;
    FVector2D Pixels;int32 W,H;PC->GetViewportSize(W,H);
    if(W<=0||H<=0||!PC->ProjectWorldLocationToScreen(Position,Pixels))return FVector2D::ZeroVector;
    const auto& Geometry=View->GetCachedGeometry();
    return Geometry.LocalToAbsolute(Pixels*Geometry.GetLocalSize()/FVector2D(W,H));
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
