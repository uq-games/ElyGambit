#pragma once
#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "EGWidgetEditorLibrary.generated.h"

class UWidget;
class APlayerController;
class AEGChessUnit;
class UUserWidget;
class UEGHeroDefinition;
class AEGArtPiece;
class UTexture2D;
class AEGCardManager;

/** Screen projection helpers and optional editor-only PIE probes. */
UCLASS()
class ELYGAMBIT_API UEGWidgetEditorLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    UFUNCTION(BlueprintCallable,Category="UI|Editor") static bool CapturePIE(const FString& Filename);
    /** Routes editor test input through Slate, exercising the real widget callbacks. */
    UFUNCTION(BlueprintCallable,Category="UI|Editor") static bool TestPointer(FVector2D AbsolutePosition,FName Action);
    UFUNCTION(BlueprintCallable,Category="UI|Editor") static bool TestKey(FName KeyName);
    UFUNCTION(BlueprintCallable,Category="UI|Editor") static bool StartPIEWindow();
    /** Transient visual-only fixture in the owned PIE world; never enters gameplay registries. */
    UFUNCTION(BlueprintCallable,Category="UI|Editor") static AEGArtPiece* SpawnPresentationProbe(UEGHeroDefinition* Definition,FVector Position,FRotator Rotation);
    UFUNCTION(BlueprintPure,Category="UI|Editor") static FVector2D WidgetScreenPosition(UWidget* Widget,FVector2D NormalizedPosition);
    UFUNCTION(BlueprintPure,Category="UI|Editor") static FVector2D WidgetLocalSize(UWidget* Widget);
    UFUNCTION(BlueprintPure,Category="UI|Editor") static FVector2D WorldScreenPosition(APlayerController* PC,FVector Position);
    UFUNCTION(BlueprintCallable,Category="UI|Editor") static bool TestApplicationActivation(bool bActive);
    UFUNCTION(BlueprintCallable,Category="UI|Editor") static bool SetCombatProbeAttributes(AEGChessUnit* Unit,float MaxHealth,float Health,float Mana);
    /** PIE-only test population; never changes a run asset or production population rules. */
    UFUNCTION(BlueprintCallable,Category="UI|Editor") static bool SetProbePopulationFloor(AEGCardManager* Cards,int32 Count);
    /** Fix the actual PIE render target size independently from desktop window decoration. */
    UFUNCTION(BlueprintCallable,Category="UI|Editor") static FVector2D SetProbeRenderSize(int32 Width,int32 Height);
    UFUNCTION(BlueprintPure,Category="UI|Editor") static FVector2D GetProbeRenderSize();
    /** Capture the render target pixels, independently from the Slate widget's displayed size. */
    UFUNCTION(BlueprintCallable,Category="UI|Editor") static bool CaptureProbeRender(const FString& Filename);
    /** Editor-only concurrency fixture, registered through the ordinary battle lifetime. */
    UFUNCTION(BlueprintCallable,Category="UI|Editor") static AEGChessUnit* SpawnCombatProbeDuplicate(AEGChessUnit* Source,FVector Point);
    UFUNCTION(BlueprintPure,Category="UI|Editor") static UWidget* FindNamedWidget(UUserWidget* View,FName Name);
    UFUNCTION(BlueprintCallable,Category="UI|Editor") static bool ProbeCombatFeedback(AEGChessUnit* Source,AEGChessUnit* Target,float Damage,float Healing,float Shield);
};
