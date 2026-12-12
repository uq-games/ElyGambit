#include "UI/EGEditorProbeServiceImpl.h"
#include "Game/EGCardManager.h"
#include "Actor/EGArtPiece.h"
#include "Data/EGHeroDefinition.h"
#include "Game/EGChessGameMode.h"
#include "Components/EGBattleContextComponent.h"
#include "Blueprint/UserWidget.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Widgets/SViewport.h"
#include "Widgets/SWindow.h"
#include "UnrealClient.h"
#include "Slate/SceneViewport.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "Editor.h"
#include "PlayInEditorDataTypes.h"
#include "Character/EGChessUnit.h"
#include "AbilitySystem/EGAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/EGCombatExecution.h"
#include "Components/EGHeroSkillComponent.h"

bool FEGEditorProbeService::CapturePIE(const FString& Filename)
{
#if WITH_EDITOR
    if(!GEditor||!GEditor->PlayWorld||!GEditor->PlayWorld->GetGameViewport())return false;
    // A global FScreenshotRequest can be consumed by an editor viewport first.
    // Read only this PIE viewport widget, including its UMG overlay, synchronously.
    const TSharedPtr<SViewport> Viewport = GEditor->PlayWorld->GetGameViewport()->GetGameViewportWidget();
    if (!Viewport.IsValid()) return false;
    TArray<FColor> Pixels;
    FIntVector Size;
    if (!FSlateApplication::Get().TakeScreenshot(Viewport.ToSharedRef(), Pixels, Size)
        || Size.X <= 0 || Size.Y <= 0 || Pixels.Num() != static_cast<int64>(Size.X) * Size.Y) return false;
    for (FColor& Pixel : Pixels) Pixel.A = 255;
    TArray64<uint8> Compressed;
    FImageUtils::PNGCompressImageArray(Size.X, Size.Y, MakeArrayView(Pixels), Compressed);
    return !Compressed.IsEmpty() && FFileHelper::SaveArrayToFile(Compressed, *Filename);
#else
    return false;
#endif
}

bool FEGEditorProbeService::StartPIEWindow()
{
#if WITH_EDITOR
    if(!GEditor||GEditor->PlayWorld)return false;
    FRequestPlaySessionParams Params;Params.WorldType=EPlaySessionWorldType::PlayInEditor;
    GEditor->RequestPlaySession(Params);return true;
#else
    return false;
#endif
}

AEGArtPiece* FEGEditorProbeService::SpawnPresentationProbe(UEGHeroDefinition* Definition,FVector Position,FRotator Rotation)
{
#if WITH_EDITOR
    if(!GEditor||!GEditor->PlayWorld||!IsValid(Definition)||Position.ContainsNaN()||Rotation.ContainsNaN())return nullptr;
    FActorSpawnParameters Params;Params.Owner=GEditor->PlayWorld->GetFirstPlayerController();Params.ObjectFlags|=RF_Transient;Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Actor=GEditor->PlayWorld->SpawnActor<AEGArtPiece>(AEGArtPiece::StaticClass(),Position,Rotation,Params);
    if(Actor){Actor->Tags.Add(TEXT("BoardVisualProbe"));Actor->ApplyHeroDefinition(Definition);}
    return Actor;
#else
    return nullptr;
#endif
}

bool FEGEditorProbeService::TestPointer(FVector2D Position,FName Action)
{
#if WITH_EDITOR
    if(!GEditor||!GEditor->PlayWorld||!FSlateApplication::IsInitialized())return false;
    auto& App=FSlateApplication::Get();static TSet<FKey> Buttons;
    const FVector2D Last=App.GetCursorPos();
    App.SetCursorPos(Position);
    const bool bDown=Action==TEXT("Down")||Action==TEXT("RightDown");
    const bool bUp=Action==TEXT("Up")||Action==TEXT("RightUp");
    const FKey ChangedButton=Action==TEXT("RightDown")||Action==TEXT("RightUp")?EKeys::RightMouseButton:EKeys::LeftMouseButton;
    if(bDown)Buttons.Add(ChangedButton);
    if(bUp)Buttons.Remove(ChangedButton);
    const float Wheel=Action==TEXT("WheelUp")?1.f:Action==TEXT("WheelDown")?-1.f:0.f;
    const FPointerEvent Event(0,Position,Last,Buttons,Action==TEXT("Move")||Wheel!=0?FKey():ChangedButton,Wheel,FModifierKeysState());
    if(Wheel!=0)return App.ProcessMouseWheelOrGestureEvent(Event,nullptr);
    if(bDown)
    {
        return App.ProcessMouseButtonDownEvent(nullptr,Event);
    }
    if(bUp)return App.ProcessMouseButtonUpEvent(Event);
    return App.ProcessMouseMoveEvent(Event);
#else
    return false;
#endif
}

bool FEGEditorProbeService::TestApplicationActivation(bool bActive)
{
#if WITH_EDITOR
    if(!GEditor||!GEditor->PlayWorld||!FSlateApplication::IsInitialized())return false;
    if(bActive)
    {
        const auto Window=GEditor->PlayWorld->GetGameViewport()->GetWindow();
        if(Window.IsValid())Window->BringToFront(true);
    }
    return FSlateApplication::Get().OnApplicationActivationChanged(bActive);
#else
    return false;
#endif
}

bool FEGEditorProbeService::TestKey(FName KeyName)
{
#if WITH_EDITOR
    if(!GEditor||!GEditor->PlayWorld||!FSlateApplication::IsInitialized())return false;
    return FSlateApplication::Get().ProcessKeyDownEvent(FKeyEvent(FKey(KeyName),FModifierKeysState(),0,false,0,0));
#else
    return false;
#endif
}

bool FEGEditorProbeService::ProbeCombatFeedback(AEGChessUnit* Source,AEGChessUnit* Target,float Damage,float Healing,float Shield)
{
#if WITH_EDITOR
 if(!GEditor||!GEditor->PlayWorld||!IsValid(Source)||!IsValid(Target)||Source->GetWorld()!=GEditor->PlayWorld||Target->GetWorld()!=GEditor->PlayWorld||!FMath::IsFinite(Damage)||!FMath::IsFinite(Healing)||!FMath::IsFinite(Shield)||Damage<0||Healing<0||Shield<0)return false;
 Target->GetHeroSkill()->SetShield(Shield);
 bool Result=true;
 if(Damage>0)Result=FEGCombatExecution::Damage(Source,Target,Damage+Target->GetAttributes()->GetDefense(),0,1,FGameplayEffectContextHandle());
 if(Healing>0)Result=FEGCombatExecution::Heal(Target,Healing)&&Result;
 return Result;
#else
 return false;
#endif
}

bool FEGEditorProbeService::SetCombatProbeAttributes(AEGChessUnit* Unit,float MaxHealth,float Health,float Mana)
{
#if WITH_EDITOR
 if(!IsValid(Unit)||!Unit->HasAuthority()||!Unit->GetWorld()->IsGameWorld()||!FMath::IsFinite(MaxHealth)||!FMath::IsFinite(Health)||!FMath::IsFinite(Mana))return false;
 auto* ASC=Unit->GetAbilitySystemComponent();
 ASC->SetNumericAttributeBase(UEGAttributeSet::GetMaxHealthAttribute(),FMath::Max(1.f,MaxHealth));
 ASC->SetNumericAttributeBase(UEGAttributeSet::GetHealthAttribute(),FMath::Clamp(Health,0.f,MaxHealth));
 ASC->SetNumericAttributeBase(UEGAttributeSet::GetManaAttribute(),FMath::Clamp(Mana,0.f,Unit->GetAttributes()->GetMaxMana()));return true;
#else
 return false;
#endif
}

FVector2D FEGEditorProbeService::SetProbeRenderSize(int32 Width,int32 Height)
{
#if WITH_EDITOR
 if(!GEditor||!GEditor->PlayWorld||Width<64||Height<64||Width>4096||Height>4096)return FVector2D::ZeroVector;
 if(auto* Client=GEditor->PlayWorld->GetGameViewport())if(auto* View=Client->GetGameViewport())
 {View->SetFixedViewportSize(Width,Height);return FVector2D(View->GetSizeXY());}
#endif
 return FVector2D::ZeroVector;
}

FVector2D FEGEditorProbeService::GetProbeRenderSize()
{
#if WITH_EDITOR
 if(GEditor&&GEditor->PlayWorld)if(auto* Client=GEditor->PlayWorld->GetGameViewport())if(auto* View=Client->GetGameViewport())return FVector2D(View->GetSizeXY());
#endif
 return FVector2D::ZeroVector;
}

bool FEGEditorProbeService::CaptureProbeRender(const FString& Filename)
{
#if WITH_EDITOR
 if(!GEditor||!GEditor->PlayWorld)return false;
 auto* Client=GEditor->PlayWorld->GetGameViewport();auto* View=Client?Client->GetGameViewport():nullptr;if(!View)return false;
 const FIntPoint Size=View->GetSizeXY();TArray<FColor> Pixels;
 if(Size.X<=0||Size.Y<=0||!View->ReadPixels(Pixels)||Pixels.Num()!=static_cast<int64>(Size.X)*Size.Y)return false;
 for(auto& Pixel:Pixels)Pixel.A=255;
 TArray64<uint8> Compressed;FImageUtils::PNGCompressImageArray(Size.X,Size.Y,MakeArrayView(Pixels),Compressed);
 return !Compressed.IsEmpty()&&FFileHelper::SaveArrayToFile(Compressed,*Filename);
#else
 return false;
#endif
}

bool FEGEditorProbeService::SetProbePopulationFloor(AEGCardManager* Cards,int32 Count)
{
#if WITH_EDITOR
 if(!GEditor||!GEditor->PlayWorld||!IsValid(Cards)||Cards->GetWorld()!=GEditor->PlayWorld||!Cards->HasAuthority()||Count<1||Count>21)return false;
 Cards->SetPopulationFloor(Count);return true;
#else
 return false;
#endif
}

AEGChessUnit* FEGEditorProbeService::SpawnCombatProbeDuplicate(AEGChessUnit* Source,FVector Point)
{
#if WITH_EDITOR
 if(!IsValid(Source)||!Source->HasAuthority()||!Source->GetWorld()->IsGameWorld()||Point.ContainsNaN())return nullptr;
 auto* GM=Source->GetWorld()->GetAuthGameMode<AEGChessGameMode>();auto* Battle=Source->GetHeroSkill()->Battle.Get();
 if(!GM||!Battle||!Battle->IsBattleActive())return nullptr;
 const int32 Level=Source->GetHeroSkill()->GetLevel();
 const FGuid Round=Battle->GetRoundId();
 const TWeakObjectPtr<AEGChessGameMode> WeakMode=GM;
 const TWeakObjectPtr<UEGBattleContextComponent> WeakBattle=Battle;
 auto* Unit=GM->SpawnBattleSummon(Source->GetDefinition(),Level,Point);
 const TWeakObjectPtr<AEGChessUnit> WeakUnit=Unit;
 if(!WeakUnit.IsValid())return nullptr;
 Unit->GetHeroSkill()->bSummon=false;
 if(!Unit->GetHeroSkill()->Configure(Battle,Level,false)||!WeakUnit.IsValid()||!WeakBattle.IsValid()||
    !WeakBattle->IsBattleActive()||WeakBattle->GetRoundId()!=Round)
 {
  if(WeakMode.IsValid())WeakMode->DiscardBattleSummon(WeakUnit);
  return nullptr;
 }
 WeakBattle->EnterUnit(WeakUnit.Get());return WeakUnit.Get();
#else
 return nullptr;
#endif
}
