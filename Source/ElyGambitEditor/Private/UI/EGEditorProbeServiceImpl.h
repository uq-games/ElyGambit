#pragma once
#include "UI/EGEditorProbeService.h"

/** Editor-module implementation of PIE input, capture and controlled test fixtures. */
class FEGEditorProbeService final : public IEGEditorProbeService
{
public:
 bool CapturePIE(const FString& Filename) override;
 bool StartPIEWindow() override;
 AEGArtPiece* SpawnPresentationProbe(UEGHeroDefinition* Definition,FVector Position,FRotator Rotation) override;
 bool TestPointer(FVector2D Position,FName Action) override;
 bool TestApplicationActivation(bool bActive) override;
 bool TestKey(FName KeyName) override;
 bool ProbeCombatFeedback(AEGChessUnit* Source,AEGChessUnit* Target,float Damage,float Healing,float Shield) override;
 bool SetCombatProbeAttributes(AEGChessUnit* Unit,float MaxHealth,float Health,float Mana) override;
 FVector2D SetProbeRenderSize(int32 Width,int32 Height) override;
 FVector2D GetProbeRenderSize() override;
 bool CaptureProbeRender(const FString& Filename) override;
 bool SetProbePopulationFloor(AEGCardManager* Cards,int32 Count) override;
 AEGChessUnit* SpawnCombatProbeDuplicate(AEGChessUnit* Source,FVector Point) override;
};
