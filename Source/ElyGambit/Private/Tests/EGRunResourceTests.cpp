#include "Tests/EGCatalogFixture.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/WorldSettings.h"
#include "UObject/UObjectGlobals.h"
#include "Components/EGRunResourceComponent.h"
#include "Data/EGHeroDefinition.h"
#include "Data/EGRunDefinition.h"
#include "Data/EGCardDefinition.h"
#include "Presentation/EGSourceCharacterPreview.h"
#include "Presentation/EGSourceEffect.h"
#include "Materials/MaterialInterface.h"
#include "Placement/EGPlacementVisuals.h"
#include "Sound/SoundBase.h"
#include "Tests/EGProductionTestAssets.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGResourceGraphTest,"ElyGambit.Resources.NestedSoftGraph",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FEGResourceGraphTest::RunTest(const FString&)
{
 TStrongObjectPtr<UEGHeroDefinition> Root(NewObject<UEGHeroDefinition>());
 auto* Form=NewObject<UEGHeroDefinition>(Root.Get());Root->EnhancedDefinition=Form;
 auto* Summon=NewObject<UEGHeroDefinition>(Root.Get());Form->SummonDefinition=Summon;
 const FSoftObjectPath Future(TEXT("/Game/ResourceTest/Future.Future"));
 EGFixture::Rig(Summon).Mesh=TSoftObjectPtr<USkeletalMesh>(Future);
 auto* P=NewObject<UEGHeroPresentationDefinition>(Root.Get());Root->PresentationDefinition=P;
 auto* Assembly=NewObject<UEGSourcePreviewDefinition>(Root.Get());P->SkillAssembly=Assembly;
 auto* FX=NewObject<UEGSourceEffectDefinition>(Root.Get());
 FEGSourcePreviewMotion Motion;FEGSourcePreviewEffect Binding;Binding.Effect=FX;Motion.Effects.Add(Binding);Assembly->Motions.Add(Motion);
 FEGSourceEffectTrack Track;const FSoftObjectPath EffectMesh(TEXT("/Game/ResourceTest/Effect.Effect"));
 Track.Mesh=TSoftObjectPtr<UStaticMesh>(EffectMesh);FX->Tracks.Add(Track);
 TSet<FSoftObjectPath> Paths;TSet<const UEGHeroDefinition*> Definitions;
 UEGRunResourceComponent::GatherLoadedGraph(Root.Get(),Paths,&Definitions);
 TestTrue(TEXT("Enhanced summon mesh discovered"),Paths.Contains(Future));
 TestTrue(TEXT("Nested assembly effect mesh discovered"),Paths.Contains(EffectMesh));
 TestEqual(TEXT("All three hero forms traversed"),Definitions.Num(),3);
 TestNull(TEXT("Discovery does not load missing assets"),Future.ResolveObject());
 return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGResourceOwnershipTest,"ElyGambit.Resources.SharedResidencyRelease",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FEGResourceOwnershipTest::RunTest(const FString&)
{
 TStrongObjectPtr<UGameInstance> GI(NewObject<UGameInstance>(GEngine));GI->InitializeStandalone();auto* W=GI->GetWorld();
 ON_SCOPE_EXIT{W->BeginTearingDown();W->EndPlay(EEndPlayReason::Quit);GI->Shutdown();W->DestroyWorld(false);GEngine->DestroyWorldContext(W);};
 auto* Owner=W->SpawnActor<AActor>();auto* Loader=NewObject<UEGRunResourceComponent>(Owner);Owner->AddInstanceComponent(Loader);Loader->RegisterComponent();
 auto* A=NewObject<UEGHeroDefinition>(Owner);A->HeroId=TEXT("A");
 auto* B=NewObject<UEGHeroDefinition>(Owner);B->HeroId=TEXT("B");
 const FSoftObjectPath Shared(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
 EGFixture::Rig(A).AttackMaterial=TSoftObjectPtr<UMaterialInterface>(Shared);EGFixture::Rig(B).AttackMaterial=EGFixture::Rig(A).AttackMaterial;
 Loader->SetRequiredHeroes({A,B});Loader->Poll();
 TestTrue(TEXT("Headless scoped load ready"),Loader->IsReady());
 TestEqual(TEXT("Shared dependency has one handle"),Loader->GetHeldResourcePaths().Num(),1);
 Loader->SetRequiredHeroes({B});Loader->Poll();
 TestTrue(TEXT("Removing one owner retains shared dependency"),Loader->IsReady()&&Loader->GetHeldResourcePaths().Contains(Shared.ToString()));
 TestFalse(TEXT("Removed hero no longer ready"),Loader->IsHeroReady(A));
 Loader->SetRequiredHeroes({});Loader->Poll();
 TestTrue(TEXT("Zero owners release all holds"),Loader->IsReady()&&Loader->GetHeldResourcePaths().IsEmpty());
 Loader->SetRequiredHeroes({A});Loader->Poll();
 TestTrue(TEXT("Cached path graph can be reacquired"),Loader->IsHeroReady(A));
 Loader->ResetResources();TestTrue(TEXT("Exit cancels and clears requests"),Loader->GetHeldResourcePaths().IsEmpty()&&Loader->GetRequiredHeroPaths().IsEmpty());
 return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGResourceRosterTest,"ElyGambit.Resources.ProductionRosterDependencies",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FEGResourceRosterTest::RunTest(const FString&)
{
 TStrongObjectPtr<UGameInstance> GI(NewObject<UGameInstance>(GEngine));GI->InitializeStandalone();auto* W=GI->GetWorld();
 ON_SCOPE_EXIT{W->BeginTearingDown();W->EndPlay(EEndPlayReason::Quit);GI->Shutdown();W->DestroyWorld(false);GEngine->DestroyWorldContext(W);};
 auto* Owner=W->SpawnActor<AActor>();auto* Loader=NewObject<UEGRunResourceComponent>(Owner);Owner->AddInstanceComponent(Loader);Loader->RegisterComponent();
 TStrongObjectPtr<UEGRunDefinition> ProductionRun(EGProductionTestAssets::ResolveRun(*this));
 auto* Run=ProductionRun.Get();
 if(!TestNotNull(TEXT("Production run"),Run))return false;
 TArray<UEGHeroDefinition*> Heroes;
 for(const auto& Card:Run->CardPool)if(Card)Heroes.AddUnique(Card->HeroDefinition);
 for(const auto& Stage:Run->Stages)for(const auto& Enemy:Stage.Enemies)Heroes.AddUnique(Enemy.Definition);
 for(auto* Hero:Heroes)
 {
  Loader->SetRequiredHeroes({Hero});Loader->Poll();
  TestTrue(Hero->GetName()+TEXT(" full dependency graph: ")+Loader->GetError(),Loader->IsHeroReady(Hero));
  const auto Held=Loader->GetHeldResourcePaths();TSet<FString> Unique(Held);
  TestEqual(Hero->GetName()+TEXT(" requests are deduplicated"),Held.Num(),Unique.Num());
 }
 Loader->ResetResources();return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGRunPinnedResidencyTest,"ElyGambit.Resources.PinnedRunSurvivesIntentAndGC",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FEGRunPinnedResidencyTest::RunTest(const FString&)
{
 TStrongObjectPtr<UGameInstance> GI(NewObject<UGameInstance>(GEngine));GI->InitializeStandalone();auto* W=GI->GetWorld();
 ON_SCOPE_EXIT{W->BeginTearingDown();W->EndPlay(EEndPlayReason::Quit);GI->Shutdown();W->DestroyWorld(false);GEngine->DestroyWorldContext(W);};
 auto* Owner=W->SpawnActor<AActor>();auto* Loader=NewObject<UEGRunResourceComponent>(Owner);Owner->AddInstanceComponent(Loader);Loader->RegisterComponent();
 auto* A=NewObject<UEGHeroDefinition>(Owner);A->HeroId=TEXT("A");
 auto* B=NewObject<UEGHeroDefinition>(Owner);B->HeroId=TEXT("B");
 const FSoftObjectPath Shared(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
 EGFixture::Rig(A).AttackMaterial=TSoftObjectPtr<UMaterialInterface>(Shared);EGFixture::Rig(B).AttackMaterial=EGFixture::Rig(A).AttackMaterial;
 Loader->SetRunHeroes({A,B});Loader->Poll();
 TestTrue(TEXT("All run heroes ready in headless residency test"),Loader->IsHeroReady(A)&&Loader->IsHeroReady(B));
 TestTrue(TEXT("Scene initialization does not load full skill/effect graphs"),Loader->GetHeldResourcePaths().IsEmpty());
 LoadObject<UMaterialInterface>(nullptr,*Shared.ToString());
 Loader->RequestHeroResources(A);Loader->RequestHeroResources(B);Loader->Poll();
 TestTrue(TEXT("Background requests cannot disable presentation readiness"),Loader->IsReady());
 const auto Held=Loader->GetHeldResourcePaths();
 for(const TArray<UEGHeroDefinition*>& Intent:TArray<TArray<UEGHeroDefinition*>>{{A},{B},{}})
 {Loader->SetRequiredHeroes(Intent);Loader->Poll();TestTrue(TEXT("Intent changes cannot evict run dependencies"),Held==Loader->GetHeldResourcePaths());}
 CollectGarbage(RF_NoFlags);
 TestTrue(TEXT("World owner and handles retain both heroes through GC"),Loader->IsHeroReady(A)&&Loader->IsHeroReady(B)&&Shared.ResolveObject());
 Loader->ResetResources();
 TestTrue(TEXT("Explicit reset clears run state"),!Loader->IsReady()&&Loader->GetHeldResourcePaths().IsEmpty()&&Loader->GetPreviewCount()==0);
 return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGDeferredCosmeticsTest,"ElyGambit.Resources.BackgroundDoesNotGateEntry",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FEGDeferredCosmeticsTest::RunTest(const FString&)
{
 TStrongObjectPtr<UGameInstance> GI(NewObject<UGameInstance>(GEngine));GI->InitializeStandalone();auto* W=GI->GetWorld();
 ON_SCOPE_EXIT{W->BeginTearingDown();W->EndPlay(EEndPlayReason::Quit);GI->Shutdown();W->DestroyWorld(false);GEngine->DestroyWorldContext(W);};
 auto* Owner=W->SpawnActor<AActor>();auto* Loader=NewObject<UEGRunResourceComponent>(Owner);Owner->AddInstanceComponent(Loader);Loader->RegisterComponent();
 auto* Hero=NewObject<UEGHeroDefinition>(Owner);Hero->HeroId=TEXT("DeferredCosmeticFixture");
 EGFixture::Rig(Hero).AttackMaterial=TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/DeferredFixture/NotRequested.NotRequested")));
 Loader->SetRunHeroes({Hero});
 TestTrue(TEXT("Scene usable without resolving a cosmetic dependency"),Loader->IsReady()&&Loader->IsHeroReady(Hero));
 TestTrue(TEXT("No whole-run loading handles during scene setup"),Loader->GetHeldResourcePaths().IsEmpty());
 TestEqual(TEXT("Compatibility state is already ready"),Loader->GetStartupPhase(),EEGRunStartupPhase::Ready);
 Loader->ResetResources();return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGFormalRunGraphTest,"ElyGambit.Resources.FormalRunGraphAndResidency",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FEGFormalRunGraphTest::RunTest(const FString&)
{
 TStrongObjectPtr<UGameInstance> GI(NewObject<UGameInstance>(GEngine));GI->InitializeStandalone();auto* W=GI->GetWorld();
 ON_SCOPE_EXIT{W->BeginTearingDown();W->EndPlay(EEndPlayReason::Quit);GI->Shutdown();W->DestroyWorld(false);GEngine->DestroyWorldContext(W);};
 auto* Owner=W->SpawnActor<AActor>();auto* Loader=NewObject<UEGRunResourceComponent>(Owner);Owner->AddInstanceComponent(Loader);Loader->RegisterComponent();
 auto* Run=NewObject<UEGRunDefinition>(Owner);
 auto* Card=NewObject<UEGCardDefinition>(Run);auto* Hero=NewObject<UEGHeroDefinition>(Card);Hero->HeroId=TEXT("LaterStage");Card->HeroDefinition=Hero;Run->CardPool.Add(Card);
 auto* Form=NewObject<UEGHeroDefinition>(Hero);Hero->EnhancedDefinition=Form;
 const FSoftObjectPath Material(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
 EGFixture::Rig(Form).AttackMaterial=TSoftObjectPtr<UMaterialInterface>(Material);
 Loader->SetRunHeroesDeferred({},Run);
 TestFalse(TEXT("Formal entry cannot be ready before discovery"),Loader->HasCompletedStartupPreload());
 for(int32 I=0;I<8&&!Loader->HasCompletedStartupPreload();++I){Loader->Poll();FlushAsyncLoading();}
 TestTrue(TEXT("Run root discovers off-lineup form resources"),Loader->GetHeldResourcePaths().Contains(Material.ToString()));
 TestTrue(TEXT("Resolved run enters ready state"),Loader->HasCompletedStartupPreload()&&Loader->GetError().IsEmpty());
 CollectGarbage(RF_NoFlags);
 TestNotNull(TEXT("Resources survive GC until world release"),Material.ResolveObject());
 Loader->ResetResources();
 TestTrue(TEXT("Reset removes holds and readiness"),Loader->GetHeldResourcePaths().IsEmpty()&&!Loader->HasCompletedStartupPreload());
 return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGFormalRunFailureTest,"ElyGambit.Resources.FormalFailureAndRetry",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FEGFormalRunFailureTest::RunTest(const FString&)
{
 TStrongObjectPtr<UGameInstance> GI(NewObject<UGameInstance>(GEngine));GI->InitializeStandalone();auto* W=GI->GetWorld();
 ON_SCOPE_EXIT{W->BeginTearingDown();W->EndPlay(EEndPlayReason::Quit);GI->Shutdown();W->DestroyWorld(false);GEngine->DestroyWorldContext(W);};
 auto* Owner=W->SpawnActor<AActor>();auto* Loader=NewObject<UEGRunResourceComponent>(Owner);Owner->AddInstanceComponent(Loader);Loader->RegisterComponent();
 auto* Hero=NewObject<UEGHeroDefinition>(Owner);Hero->HeroId=TEXT("RequiredEffectFixture");
 const FSoftObjectPath Missing(TEXT("/Game/ResourceLoadingTest/MissingEffect.MissingEffect"));
 EGFixture::Rig(Hero).AttackMaterial=TSoftObjectPtr<UMaterialInterface>(Missing);
 // Expected missing-package diagnostics are confined to this deliberately nonexistent fixture.
 AddExpectedError(TEXT("/Game/ResourceLoadingTest/MissingEffect"),EAutomationExpectedErrorFlags::Contains,0);
 Loader->SetRunHeroesDeferred({Hero});
 for(int32 I=0;I<8;++I){Loader->Poll();FlushAsyncLoading();}
 TestTrue(TEXT("A missing configured effect is not optional during opening"),Loader->GetError().Contains(Missing.ToString()));
 TestFalse(TEXT("Failed preload cannot enter gameplay"),Loader->HasCompletedStartupPreload());
 TestEqual(TEXT("Failure exposed to UI"),Loader->GetStartupPhase(),EEGRunStartupPhase::Failed);
 EGFixture::Rig(Hero).AttackMaterial=TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")));
 Loader->SetRunHeroesDeferred({Hero});
 for(int32 I=0;I<8&&!Loader->HasCompletedStartupPreload();++I){Loader->Poll();FlushAsyncLoading();}
 TestTrue(TEXT("Retry clears failure and reacquires resources"),Loader->GetError().IsEmpty()&&Loader->HasCompletedStartupPreload());
 return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGResourceFailureScopeTest,"ElyGambit.Resources.StartupAndBackgroundFailureScopes",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FEGResourceFailureScopeTest::RunTest(const FString&)
{
 TStrongObjectPtr<UGameInstance> GI(NewObject<UGameInstance>(GEngine));GI->InitializeStandalone();auto* W=GI->GetWorld();
 ON_SCOPE_EXIT
 {
  if(W){W->BeginTearingDown();W->EndPlay(EEndPlayReason::Quit);}
  GI->Shutdown();
  if(W){W->DestroyWorld(false);GEngine->DestroyWorldContext(W);}
 };
 if(!TestNotNull(TEXT("Standalone world"),W))return false;
 auto* Owner=W->SpawnActor<AActor>();auto* Loader=NewObject<UEGRunResourceComponent>(Owner);Owner->AddInstanceComponent(Loader);Loader->RegisterComponent();
 auto* Hero=NewObject<UEGHeroDefinition>(Owner);Hero->HeroId=TEXT("FailureScopeFixture");
 const FSoftObjectPath Missing(TEXT("/Game/ResourceLoadingTest/FailureScopeMissing.FailureScopeMissing"));
 const FSoftObjectPath Stable(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
 AddExpectedError(TEXT("/Game/ResourceLoadingTest/FailureScopeMissing"),EAutomationExpectedErrorFlags::Contains,0);

 // The direct-entry sandbox is ready before optional background graphs are requested.
 EGFixture::Rig(Hero).AttackMaterial=TSoftObjectPtr<UMaterialInterface>(Missing);
 Loader->SetRunHeroes({Hero});Loader->RequestRuntimeAsset(Stable);
 for(int32 I=0;I<8&&!Loader->IsBackgroundReady();++I){Loader->Poll();FlushAsyncLoading();}
 TestTrue(TEXT("Valid background dependency is retained"),Loader->GetHeldResourcePaths().Contains(Stable.ToString()));
 Loader->RequestHeroResources(Hero);
 for(int32 I=0;I<8&&Loader->GetError().IsEmpty();++I){Loader->Poll();FlushAsyncLoading();}
 TestTrue(TEXT("Background failure keeps its exact diagnostic"),Loader->GetError().Contains(Missing.ToString()));
 TestTrue(TEXT("Background failure preserves sandbox and hero readiness"),Loader->IsReady()&&Loader->IsHeroReady(Hero));
 TestTrue(TEXT("Background failure preserves completed startup"),Loader->HasCompletedStartupPreload());
 TestEqual(TEXT("Background failure does not report startup failure"),Loader->GetStartupPhase(),EEGRunStartupPhase::Ready);
 TestTrue(TEXT("Prior valid dependency remains held"),Loader->GetHeldResourcePaths().Contains(Stable.ToString()));

 // A completed resource graph is not yet a completed formal opening: a later
 // failure during camera handoff must still block and allow a full retry.
 EGFixture::Rig(Hero).AttackMaterial=TSoftObjectPtr<UMaterialInterface>(Stable);
 Loader->SetRunHeroesDeferred({Hero});
 for(int32 I=0;I<8&&!Loader->HasCompletedStartupPreload();++I){Loader->Poll();FlushAsyncLoading();}
 if(!TestTrue(TEXT("Formal preload completes before handoff"),Loader->HasCompletedStartupPreload()&&Loader->GetError().IsEmpty()))return false;
 Loader->RequestRuntimeAsset(Missing);
 for(int32 I=0;I<8&&Loader->GetError().IsEmpty();++I){Loader->Poll();FlushAsyncLoading();}
 TestTrue(TEXT("Formal handoff failure reports the path"),Loader->GetError().Contains(Missing.ToString()));
 TestFalse(TEXT("Formal handoff failure revokes readiness"),Loader->IsReady());
 TestFalse(TEXT("Formal handoff failure requires a fresh preload"),Loader->HasCompletedStartupPreload());
 TestEqual(TEXT("Formal handoff is in failed startup state"),Loader->GetStartupPhase(),EEGRunStartupPhase::Failed);
 Loader->SetRunHeroesDeferred({Hero});
 for(int32 I=0;I<8&&!Loader->HasCompletedStartupPreload();++I){Loader->Poll();FlushAsyncLoading();}
 if(!TestTrue(TEXT("Formal retry clears error and completes"),Loader->HasCompletedStartupPreload()&&Loader->GetError().IsEmpty()))return false;

 // Once the opening has actually handed over, the same failure is diagnostic.
 Loader->FinishOpeningPreload();Loader->RequestRuntimeAsset(Missing);
 for(int32 I=0;I<8&&Loader->GetError().IsEmpty();++I){Loader->Poll();FlushAsyncLoading();}
 TestTrue(TEXT("Post-handoff failure reports the path"),Loader->GetError().Contains(Missing.ToString()));
 TestTrue(TEXT("Post-handoff run remains ready"),Loader->IsReady()&&Loader->HasCompletedStartupPreload());
 TestEqual(TEXT("Post-handoff failure does not revert startup phase"),Loader->GetStartupPhase(),EEGRunStartupPhase::Ready);
 TestTrue(TEXT("Post-handoff retained resource is still held"),Loader->GetHeldResourcePaths().Contains(Stable.ToString()));
 Loader->ResetResources();
 TestTrue(TEXT("Reset clears diagnostic and held paths"),Loader->GetError().IsEmpty()&&Loader->GetHeldResourcePaths().IsEmpty());
 return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGResourceOptionalEdgesTest,"ElyGambit.Resources.RequiredEdgeOverridesOptional",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FEGResourceOptionalEdgesTest::RunTest(const FString&)
{
 TStrongObjectPtr<UGameInstance> GI(NewObject<UGameInstance>(GEngine));GI->InitializeStandalone();auto* W=GI->GetWorld();
 ON_SCOPE_EXIT
 {
  if(W){W->BeginTearingDown();W->EndPlay(EEndPlayReason::Quit);}
  GI->Shutdown();
  if(W){W->DestroyWorld(false);GEngine->DestroyWorldContext(W);}
 };
 if(!TestNotNull(TEXT("Standalone world"),W))return false;
 auto* Owner=W->SpawnActor<AActor>();auto* Loader=NewObject<UEGRunResourceComponent>(Owner);Owner->AddInstanceComponent(Loader);Loader->RegisterComponent();
 auto* Hero=NewObject<UEGHeroDefinition>(Owner);Hero->HeroId=TEXT("SharedAudioFixture");
 auto* Presentation=NewObject<UEGHeroPresentationDefinition>(Hero);Hero->PresentationDefinition=Presentation;
 const FSoftObjectPath Missing(TEXT("/Game/ResourceLoadingTest/MissingSharedAudio.MissingSharedAudio"));
 Presentation->AttackSound=TSoftObjectPtr<USoundBase>(Missing);

 TSet<FSoftObjectPath> Paths,Optional;
 UEGRunResourceComponent::GatherLoadedGraph(Hero,Paths,nullptr,&Optional);
 TestTrue(TEXT("Legacy audio edge is discovered"),Paths.Contains(Missing));
 TestTrue(TEXT("Legacy audio alone remains optional"),Optional.Contains(Missing));
 AddExpectedError(TEXT("/Game/ResourceLoadingTest/MissingSharedAudio"),EAutomationExpectedErrorFlags::Contains,0);
 Loader->SetRunHeroesDeferred({Hero});
 for(int32 I=0;I<8&&!Loader->HasCompletedStartupPreload();++I){Loader->Poll();FlushAsyncLoading();}
 TestTrue(TEXT("Missing legacy-only audio permits opening"),Loader->HasCompletedStartupPreload()&&Loader->GetError().IsEmpty());

 FEGCombatAudioEvent Event;Event.Sounds.Add(TSoftObjectPtr<USoundBase>(Missing));Presentation->AudioEvents.Add(Event);
 Paths.Reset();Optional.Reset();
 UEGRunResourceComponent::GatherLoadedGraph(Hero,Paths,nullptr,&Optional);
 TestTrue(TEXT("Shared path remains discovered"),Paths.Contains(Missing));
 TestFalse(TEXT("Event audio makes a shared legacy path required"),Optional.Contains(Missing));
 Loader->SetRunHeroesDeferred({Hero});
 for(int32 I=0;I<8;++I){Loader->Poll();FlushAsyncLoading();}
 TestFalse(TEXT("Missing required shared audio prevents opening"),Loader->HasCompletedStartupPreload());
 TestTrue(TEXT("Failure identifies the required path"),Loader->GetError().Contains(Missing.ToString()));
 Loader->ResetResources();

 // Legacy scoped residency processes roots independently; a later optional edge
 // must not downgrade an earlier required edge to the same path.
 auto* OptionalHero=NewObject<UEGHeroDefinition>(Owner);OptionalHero->HeroId=TEXT("OptionalAudioFixture");
 EGFixture::Rig(OptionalHero).AttackSound=TSoftObjectPtr<USoundBase>(Missing);
 Loader->SetRequiredHeroes({Hero,OptionalHero});Loader->Poll();
 TestFalse(TEXT("A required edge in another root still fails scoped loading"),Loader->IsReady());
 TestTrue(TEXT("Scoped failure identifies the shared path"),Loader->GetError().Contains(Missing.ToString()));
 Loader->ResetResources();
 return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGDeploymentPreviewPoolTest,"ElyGambit.Resources.PreviewPoolLifetime",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FEGDeploymentPreviewPoolTest::RunTest(const FString&)
{
 TStrongObjectPtr<UGameInstance> GI(NewObject<UGameInstance>(GEngine));GI->InitializeStandalone();auto* W=GI->GetWorld();
 ON_SCOPE_EXIT
 {
  if(W){W->BeginTearingDown();W->EndPlay(EEndPlayReason::Quit);}
  GI->Shutdown();
  if(W){W->DestroyWorld(false);GEngine->DestroyWorldContext(W);}
 };
 if(!TestNotNull(TEXT("Standalone world"),W))return false;
 W->GetWorldSettings()->DefaultGameMode=AGameModeBase::StaticClass();
 FURL URL;W->SetGameMode(URL);W->InitializeActorsForPlay(URL);W->BeginPlay();
 auto* Owner=W->SpawnActor<AActor>();auto* Loader=NewObject<UEGRunResourceComponent>(Owner);Owner->AddInstanceComponent(Loader);Loader->RegisterComponent();
 if(!TestTrue(TEXT("Resource component entered play"),Loader->HasBegunPlay()))return false;
 auto* Hero=NewObject<UEGHeroDefinition>(Owner);Hero->HeroId=TEXT("PreviewPoolFixture");
 TestNull(TEXT("Hero with no mesh cannot create preview"),Loader->AcquirePreview(Hero));
 TestEqual(TEXT("Rejected preview is not stored"),Loader->GetPreviewCount(),0);
 EGFixture::Rig(Hero).Mesh=TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(TEXT("/Engine/EngineMeshes/SkeletalCube.SkeletalCube")));
 auto* First=Loader->AcquirePreview(Hero);
 if(!TestNotNull(TEXT("First preview spawned"),First))return false;
 TestTrue(TEXT("Pool reuses actor for the same hero"),Loader->AcquirePreview(Hero)==First&&Loader->GetPooledPreview(Hero)==First);
 TestTrue(TEXT("New preview starts hidden and unreplicated"),First->IsHidden()&&!First->GetIsReplicated());
 TestEqual(TEXT("One hero produces one preview"),Loader->GetPreviewCount(),1);
 TWeakObjectPtr<UEGHeroDefinition> WeakHero(Hero);TWeakObjectPtr<AEGPlacementPreview> WeakFirst(First);
 CollectGarbage(RF_NoFlags);
 if(!TestTrue(TEXT("Component retains definition and pool preview through GC"),WeakHero.IsValid()&&WeakFirst.IsValid()))return false;
 Hero=WeakHero.Get();First=WeakFirst.Get();
 First->Destroy();
 TestNull(TEXT("Destroyed preview is never returned"),Loader->GetPooledPreview(Hero));
 auto* Replacement=Loader->AcquirePreview(Hero);
 if(!TestNotNull(TEXT("Destroyed preview is recreated"),Replacement))return false;
 TestTrue(TEXT("Replacement has a distinct actor"),Replacement!=First);
 TestEqual(TEXT("Replacing a stale entry does not duplicate it"),Loader->GetPreviewCount(),1);
 TWeakObjectPtr<AEGPlacementPreview> WeakReplacement(Replacement);
 Loader->ResetResources();
 TestEqual(TEXT("Reset removes pool entries"),Loader->GetPreviewCount(),0);
 TestFalse(TEXT("Reset destroys the preview"),WeakReplacement.IsValid());
 auto* AfterReset=Loader->AcquirePreview(Hero);
 if(!TestNotNull(TEXT("Pool can be reused after reset"),AfterReset))return false;
 TWeakObjectPtr<AEGPlacementPreview> WeakAfterReset(AfterReset);
 Loader->DestroyComponent();
 TestFalse(TEXT("Component EndPlay destroys its preview"),WeakAfterReset.IsValid());
 return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGExplicitRequiredUpgradeTest,"ElyGambit.Resources.ExplicitRequiredUpgrade",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FEGExplicitRequiredUpgradeTest::RunTest(const FString&)
{
 TStrongObjectPtr<UGameInstance> GI(NewObject<UGameInstance>(GEngine));GI->InitializeStandalone();auto* W=GI->GetWorld();
 ON_SCOPE_EXIT
 {
  if(W){W->BeginTearingDown();W->EndPlay(EEndPlayReason::Quit);}
  GI->Shutdown();
  if(W){W->DestroyWorld(false);GEngine->DestroyWorldContext(W);}
 };
 if(!TestNotNull(TEXT("Standalone world"),W))return false;
 auto* Owner=W->SpawnActor<AActor>();auto* Loader=NewObject<UEGRunResourceComponent>(Owner);Owner->AddInstanceComponent(Loader);Loader->RegisterComponent();
 auto* Hero=NewObject<UEGHeroDefinition>(Owner);Hero->HeroId=TEXT("ExplicitResourceFixture");
 const FSoftObjectPath MissingDone(TEXT("/Game/ResourceLoadingTest/MissingOptionalDone.MissingOptionalDone"));
 const FSoftObjectPath MissingPending(TEXT("/Game/ResourceLoadingTest/MissingOptionalPending.MissingOptionalPending"));
 const FSoftObjectPath Stable(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
 AddExpectedError(TEXT("/Game/ResourceLoadingTest/MissingOptionalDone"),EAutomationExpectedErrorFlags::Contains,0);
 AddExpectedError(TEXT("/Game/ResourceLoadingTest/MissingOptionalPending"),EAutomationExpectedErrorFlags::Contains,0);

 // An optional legacy audio request can already have completed unsuccessfully.
 EGFixture::Rig(Hero).AttackSound=TSoftObjectPtr<USoundBase>(MissingDone);
 Loader->SetRunHeroesDeferred({Hero});
 for(int32 I=0;I<8&&!Loader->HasCompletedStartupPreload();++I){Loader->Poll();FlushAsyncLoading();}
 TestTrue(TEXT("Missing optional-only path does not block opening"),Loader->HasCompletedStartupPreload()&&Loader->GetError().IsEmpty());
 TestTrue(TEXT("Optional path has an existing handle"),Loader->GetHeldResourcePaths().Contains(MissingDone.ToString()));
 Loader->RequestRuntimeAsset(MissingDone);
 for(int32 I=0;I<8&&Loader->GetError().IsEmpty();++I){Loader->Poll();FlushAsyncLoading();}
 TestTrue(TEXT("Completed optional failure is diagnosed when explicitly required"),Loader->GetError().Contains(MissingDone.ToString()));
 TestFalse(TEXT("Explicit requirement blocks the formal opening"),Loader->HasCompletedStartupPreload());

 // Hold the optional request at a deterministic in-flight boundary before
 // promoting it. The loader must retain the explicit requirement while waiting.
 EGFixture::Rig(Hero).AttackSound=TSoftObjectPtr<USoundBase>(MissingPending);
 Loader->SetRunHeroesDeferred({Hero});Loader->Poll();
 auto* Existing=Loader->Handles.Find(MissingPending);
 if(!TestNotNull(TEXT("Optional request handle exists"),Existing))return false;
 if(*Existing)(*Existing)->CancelHandle();
 auto Stalled=UAssetManager::GetStreamableManager().RequestAsyncLoad(MissingPending,FStreamableDelegate(),0,false,true);
 if(!TestTrue(TEXT("Controllable request created"),Stalled.IsValid()))return false;
 *Existing=Stalled;
 TestFalse(TEXT("Optional handle is still loading"),Stalled->HasLoadCompleted());
 Loader->RequestRuntimeAsset(MissingPending);Loader->Poll();
 TestFalse(TEXT("Explicitly required in-flight request keeps loading pending"),Loader->IsBackgroundReady());
 TestTrue(TEXT("No missing-resource error before request finishes"),Loader->GetError().IsEmpty());
 Stalled->StartStalledHandle();
 for(int32 I=0;I<8&&Loader->GetError().IsEmpty();++I){FlushAsyncLoading();Loader->Poll();}
 TestTrue(TEXT("In-flight optional failure is diagnosed once required"),Loader->GetError().Contains(MissingPending.ToString()));
 TestFalse(TEXT("In-flight required failure blocks opening"),Loader->HasCompletedStartupPreload());

 // A successful held request continues to be reused without restarting loading.
 EGFixture::Rig(Hero).AttackSound.Reset();Loader->SetRunHeroes({Hero});Loader->RequestRuntimeAsset(Stable);
 for(int32 I=0;I<8&&!Loader->IsBackgroundReady();++I){Loader->Poll();FlushAsyncLoading();}
 TestNotNull(TEXT("Stable asset is loaded"),Stable.ResolveObject());
 const int32 HeldBefore=Loader->GetHeldResourcePaths().Num();
 Loader->RequestRuntimeAsset(Stable);
 TestTrue(TEXT("Repeated successful requirement remains ready"),Loader->IsBackgroundReady()&&Loader->GetError().IsEmpty());
 TestEqual(TEXT("Repeated successful requirement reuses its handle"),Loader->GetHeldResourcePaths().Num(),HeldBefore);
 Loader->ResetResources();

 // A pending unrelated request must not delay the next hero's first batch.
 Loader->SetRunHeroes({Hero});
 auto Other=UAssetManager::GetStreamableManager().RequestAsyncLoad(Stable,FStreamableDelegate(),0,false,true);
 if(!TestTrue(TEXT("Unrelated load is stalled"),Other.IsValid()&&!Other->HasLoadCompleted()))return false;
 Loader->Handles.Add(Stable,Other);
 const FSoftObjectPath Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
 EGFixture::Rig(Hero).ProjectileMesh=TSoftObjectPtr<UStaticMesh>(Cube);
 Loader->RequestHeroResources(Hero);
 TestTrue(TEXT("New hero submitted before unrelated load completed"),Loader->Handles.Contains(Cube)&&!Other->HasLoadCompleted());
 const uint64 Traversals=Loader->GetBackgroundGraphTraversalCount();
 Loader->RequestHeroResources(Hero);Loader->Poll();
 TestEqual(TEXT("No repeat traversal while unrelated load stalls"),Loader->GetBackgroundGraphTraversalCount(),Traversals);
 Other->StartStalledHandle();
 for(int32 I=0;I<8&&!Loader->IsBackgroundReady();++I){FlushAsyncLoading();Loader->Poll();}
 TestTrue(TEXT("Early request still completes normal validation"),Loader->IsBackgroundReady()&&Loader->GetError().IsEmpty()&&Cube.ResolveObject());

 // During formal entry an in-flight cue must not delay discovery of the
 // lineup. Conversely, a loaded lineup must not bypass the pending cue.
 Loader->SetRunHeroesDeferred({Hero});
 auto Cue=UAssetManager::GetStreamableManager().RequestAsyncLoad(Stable,FStreamableDelegate(),0,false,true);
 if(!TestTrue(TEXT("Opening cue can be stalled"),Cue.IsValid()&&!Cue->HasLoadCompleted()))return false;
 Loader->Handles.Add(Stable,Cue);
 Loader->RequestRuntimeAsset(Stable);
 Loader->Poll();
 TestTrue(TEXT("Lineup submitted alongside opening cue"),Loader->Handles.Contains(Cube));
 TestFalse(TEXT("Stalled cue blocks opening"),Loader->HasCompletedStartupPreload());
 const uint64 FirstWalk=Loader->GetBackgroundGraphTraversalCount();
 for(int32 Poll=0;Poll<4;++Poll)Loader->Poll();
 TestEqual(TEXT("A stalled cue does not repeat discovery"),Loader->GetBackgroundGraphTraversalCount(),FirstWalk);
 TestFalse(TEXT("Partial discovery is never startup completion"),Loader->HasCompletedStartupPreload());
 Cue->StartStalledHandle();
 for(int32 I=0;I<8&&!Loader->HasCompletedStartupPreload();++I){FlushAsyncLoading();Loader->Poll();}
 TestTrue(TEXT("Opening commits only after both loads"),Loader->HasCompletedStartupPreload()&&Loader->GetError().IsEmpty());

 // Use the production queue and verify a restart cannot leak pending work.
 Loader->SetRunHeroesDeferred({Hero});
 for(int32 I=0;I<65;++I)Loader->OpeningRequests.Add(I%2?Stable:Cube);
 Loader->Poll();
 TestTrue(TEXT("Opening defers a large batch"),!Loader->OpeningRequests.IsEmpty()&&!Loader->HasCompletedStartupPreload());
 TestEqual(TEXT("Repeated queued paths share handles"),Loader->Handles.Num(),2);
 Loader->ResetResources();
 TestTrue(TEXT("Canceled opening drops all queued paths"),Loader->OpeningRequests.IsEmpty()&&Loader->Handles.IsEmpty());
 TestEqual(TEXT("Discovery state is private to one opening"),Loader->LastOpeningDiscoveryCount,0);
 return true;
}
#endif
