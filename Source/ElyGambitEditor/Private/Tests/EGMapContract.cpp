#if WITH_DEV_AUTOMATION_TESTS
#include "Board/EGChessBoard.h"
#include "Camera/CameraActor.h"
#include "EGGameConfigDataAsset.h"
#include "Engine/Level.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Game/EGCombatGameMode.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGMapContract,"ElyGambit.Contract.Maps.FormalEntryAndSingleBoard",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGMapContract::RunTest(const FString&)
{
    const auto* Config=EGGameData::Config();
    if (!TestNotNull(TEXT("Game config"),Config)) return false;
    TestTrue(TEXT("Title data complete"),Config->Title.IsValid());
    {
        auto* World=Config->CombatMap.LoadSynchronous();
        if (!TestTrue(TEXT("Configured map exists"),World && World->PersistentLevel)) return false;
        const auto* Settings=World->PersistentLevel->GetWorldSettings();
        const UClass* Mode=AEGCombatGameMode::StaticClass();
        TestTrue(TEXT("WorldSettings owns the expected native entry point"),Settings && Settings->DefaultGameMode.Get()==Mode);
        int32 Boards=0,Cameras=0,Surfaces=0,Landings=0;
        for (const auto& Actor:World->PersistentLevel->Actors)
        {
            if (!IsValid(Actor)) continue;
            if (auto* Board=Cast<AEGChessBoard>(Actor))
            {
                ++Boards;
                TestTrue(TEXT("Playable grid dimensions"),Board->Columns==7 && Board->Rows==7 && Board->PlayerRows==3);
                TestTrue(TEXT("Retained authored world spacing"),FMath::IsNearlyEqual(Board->CellWidth,499.96054f,.01f) &&
                    FMath::IsNearlyEqual(Board->CellDepth,500.67874f,.01f));
            }
            if (auto* Static=Cast<AStaticMeshActor>(Actor); Static && Static->GetStaticMeshComponent() &&
                Static->GetStaticMeshComponent()->GetStaticMesh()==Config->Title.Landing.Get()) ++Landings;
            if (Actor->IsA<ACameraActor>() && Actor->ActorHasTag(TEXT("EG.BoardCamera"))) ++Cameras;
            if (Actor->ActorHasTag(TEXT("EG.BoardGround"))) ++Surfaces;
        }
        TestEqual(TEXT("Exactly one original landing for the title"),Landings,1);
        TestEqual(TEXT("Board count per map"),Boards,1);
        TestEqual(TEXT("Tagged camera count"),Cameras,1);
        TestEqual(TEXT("Tagged ground count"),Surfaces,1);
    }
    return true;
}
#endif
