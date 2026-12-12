#pragma once
#include "CoreMinimal.h"
#include "Features/IModularFeature.h"
class AEGArtPiece;
class AEGChessUnit;
class AEGCardManager;
class UEGHeroDefinition;

/** Optional PIE diagnostics. The editor owns the implementation; runtime retains only stable reflection forwarding. */
class ELYGAMBIT_API IEGEditorProbeService : public IModularFeature
{
public:
 static FName FeatureName() { return TEXT("EGEditorProbeService"); }
 virtual ~IEGEditorProbeService() = default;
 virtual bool CapturePIE(const FString& Filename) = 0;
 virtual bool StartPIEWindow() = 0;
 virtual AEGArtPiece* SpawnPresentationProbe(UEGHeroDefinition* Definition,FVector Position,FRotator Rotation) = 0;
 virtual bool TestPointer(FVector2D Position,FName Action) = 0;
 virtual bool TestApplicationActivation(bool bActive) = 0;
 virtual bool TestKey(FName KeyName) = 0;
 virtual bool ProbeCombatFeedback(AEGChessUnit* Source,AEGChessUnit* Target,float Damage,float Healing,float Shield) = 0;
 virtual bool SetCombatProbeAttributes(AEGChessUnit* Unit,float MaxHealth,float Health,float Mana) = 0;
 virtual FVector2D SetProbeRenderSize(int32 Width,int32 Height) = 0;
 virtual FVector2D GetProbeRenderSize() = 0;
 virtual bool CaptureProbeRender(const FString& Filename) = 0;
 virtual bool SetProbePopulationFloor(AEGCardManager* Cards,int32 Count) = 0;
 virtual AEGChessUnit* SpawnCombatProbeDuplicate(AEGChessUnit* Source,FVector Point) = 0;
};
