#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "UObject/StrongObjectPtr.h"
#include "Actor/EGArtPiece.h"
#include "Character/EGChessUnit.h"
#include "Character/EGVillVEmplacement.h"
#include "Data/EGHeroDefinition.h"
#include "Data/EGHeroConfig.h"
#include "Placement/EGPlacementVisuals.h"
#include "Presentation/EGCombatVisualOwnerAdapter.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGCombatVisualOwnerAdapterTest,
 "ElyGambit.Presentation.CombatVisualOwnerAdapter",
 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGCombatVisualOwnerAdapterTest::RunTest(const FString&)
{
 TStrongObjectPtr<UGameInstance> GameInstance(NewObject<UGameInstance>(GEngine));
 GameInstance->InitializeStandalone();
 UWorld* World = GameInstance->GetWorld();
 ON_SCOPE_EXIT
 {
  if (World) { World->BeginTearingDown(); World->EndPlay(EEndPlayReason::Quit); }
  GameInstance->Shutdown();
  if (World) { World->DestroyWorld(false); GEngine->DestroyWorldContext(World); }
 };
 if (!TestNotNull(TEXT("Standalone world"), World)) return false;
 World->InitializeActorsForPlay(FURL());
 World->BeginPlay();

 auto* Definition = NewObject<UEGHeroDefinition>(GameInstance.Get());
 Definition->PresentationDefinition = NewObject<UEGHeroPresentationDefinition>(Definition);
 auto* Presentation = Definition->PresentationDefinition.Get();
 auto* Piece = World->SpawnActor<AEGArtPiece>();
 auto* Deployment = World->SpawnActor<AEGDeployedPiece>();
 auto* Device = World->SpawnActor<AEGVillVEmplacement>();
 auto* Unit = World->SpawnActor<AEGChessUnit>();
 if (!TestNotNull(TEXT("Piece"), Piece) || !TestNotNull(TEXT("Deployment"), Deployment)
  || !TestNotNull(TEXT("Device"), Device) || !TestNotNull(TEXT("Unit"), Unit)) return false;

 using namespace EGCombatVisualOwnerAdapter;
 TestFalse(TEXT("No owner leaves ordinary source tracks enabled"), SuppressSourceEffectTracks(nullptr));
 TestFalse(TEXT("A generic piece leaves source tracks enabled"), SuppressSourceEffectTracks(Piece));
 Piece->HeroVisualDefinition = Definition;
 Definition->HeroKind = EEGHeroKind::VillV;
 TestTrue(TEXT("Vill-V piece suppresses source tracks"), SuppressSourceEffectTracks(Piece));
 Definition->HeroKind = EEGHeroKind::Generic;
 Definition->HeroId = TEXT("VillV_Gatling");
 TestTrue(TEXT("Gatling presentation identity suppresses tracks"), SuppressSourceEffectTracks(Piece));
 Definition->HeroId = TEXT("VillV_Cannon");
 TestTrue(TEXT("Cannon presentation identity suppresses tracks"), SuppressSourceEffectTracks(Piece));
 Definition->HeroId = TEXT("Generic");
 TestFalse(TEXT("Ordinary hero deployment keeps tracks"), SuppressSourceEffectTracks(Deployment));
 Deployment->PartRole = EEGDeploymentPart::Gatling;
 TestTrue(TEXT("Deployment device role suppresses tracks"), SuppressSourceEffectTracks(Deployment));
 TestTrue(TEXT("Emplacement owner suppresses tracks even without a definition"), SuppressSourceEffectTracks(Device));

 if (!TestTrue(TEXT("Unit initialized"), Unit->InitializeUnit(Definition, FGuid::NewGuid(), EEGFaction::Player))) return false;
 Definition->HeroKind = EEGHeroKind::VillV;
 TestTrue(TEXT("Vill-V unit suppresses tracks"), SuppressSourceEffectTracks(Unit));
 Definition->HeroKind = EEGHeroKind::Generic;
 TestFalse(TEXT("Other unit retains tracks"), SuppressSourceEffectTracks(Unit));

 Presentation->HoverHeight = 20.f;
 Presentation->HoverAmplitude = 5.f;
 Presentation->HoverFrequency = 1.f;
 const float ExpectedHover = 20.f + 5.f * FMath::Sin(World->GetTimeSeconds() * 2.f * PI);
 TestTrue(TEXT("Live hover uses presentation settings and world time"), FMath::IsNearlyEqual(BodyHoverOffset(Unit, World), ExpectedHover));
 Presentation->HoverHeight = 35.f;
 Presentation->HoverAmplitude = 0.f;
 TestEqual(TEXT("Changed definition is sampled immediately"), BodyHoverOffset(Unit, World), 35.f);
 TestEqual(TEXT("Non-combat piece does not acquire unit hover"), BodyHoverOffset(Piece, World), 0.f);
 Unit->SetRuntimeState(EEGUnitState::Dead);
 TestEqual(TEXT("Dead unit no longer hovers"), BodyHoverOffset(Unit, World), 0.f);

 Presentation->DeathVisualHideDelay = 1.f;
 TestFalse(TEXT("Death body remains visible before configured threshold"), HideDeathBody(Unit, true, 3, .99f));
 TestTrue(TEXT("Death body hides at configured threshold"), HideDeathBody(Unit, true, 3, 1.f));
 TestFalse(TEXT("An action-driven body does not use the idle death policy"), HideDeathBody(Unit, false, 3, 2.f));
 TestFalse(TEXT("Other body states do not use death policy"), HideDeathBody(Unit, true, 0, 2.f));
 Presentation->DeathVisualHideDelay = -1.f;
 TestFalse(TEXT("Disabled hide delay leaves the body visible"), HideDeathBody(Unit, true, 3, 2.f));
 return true;
}
#endif
