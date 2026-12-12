#include "EGNativeMeshPassComponent.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshResources.h"
#include "Materials/Material.h"
#include "Misc/ScopeExit.h"
#include "UObject/StrongObjectPtr.h"
#include "RenderingThread.h"
#include "EGNativeRendererInternal.h"
#include "EGNativeRendererLibrary.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGNativeRendererLifecycleTest,"ElyGambit.ElysiaNative.NativePassOwnershipAndRestore",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FEGNativeRendererLifecycleTest::RunTest(const FString&)
{
    // The renderer module cannot depend on the game module's hero types. Use
    // the fresh production body directly as a fixture for this generic pass.
    auto* Asset=LoadObject<USkeletalMesh>(nullptr,TEXT("/Game/Assets/Characters/Elysia/Reimport20261101/Meshes/SK_C1_Body.SK_C1_Body"));
    if (!TestNotNull(TEXT("Reimported production body"),Asset)) return false;
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GEngine));
    Instance->InitializeStandalone(); UWorld* World=Instance->GetWorld();
    ON_SCOPE_EXIT { Instance->Shutdown(); World->DestroyWorld(false); GEngine->DestroyWorldContext(World); };
    World->InitializeActorsForPlay(FURL()); World->BeginPlay();
    auto* Owner=World->SpawnActor<AActor>();
    auto* Other=World->SpawnActor<AActor>();
    auto* Mesh=NewObject<USkeletalMeshComponent>(Owner);
    Owner->AddInstanceComponent(Mesh);Owner->SetRootComponent(Mesh);Mesh->SetSkeletalMesh(Asset);Mesh->RegisterComponent();
    Mesh->SetRenderInMainPass(true);Mesh->SetRenderInDepthPass(false);
    auto* Material=Mesh->GetMaterial(0);
    auto* Native=NewObject<UEGNativeMeshPassComponent>(Owner);
    Owner->AddInstanceComponent(Native);Native->RegisterComponent();
    FEGNativeMeshPass Pass;Pass.Material=Material;
    FlushRenderingCommands();const uint64 Before=GEGNativeRegistrationCount.load();
    TestTrue(TEXT("Native pass accepts same-owner actual skeletal component"),Native->Configure(Mesh,{Pass},true));
    FlushRenderingCommands();
    TestEqual(TEXT("Registration exists without retaining a render-thread UObject"),GEGNativeRegistrationCount.load(),Before+1);
    TestFalse(TEXT("Native replacement removes ordinary main draw"),Mesh->bRenderInMainPass);
    TestFalse(TEXT("Native replacement removes ordinary depth draw"),Mesh->bRenderInDepthPass);
    TestTrue(TEXT("No duplicated body or changed material"),Mesh->GetOwner()==Owner && Mesh->GetMaterial(0)==Material);
    auto* Foreign=NewObject<USkeletalMeshComponent>(Other);Other->AddInstanceComponent(Foreign);
    Foreign->SetSkeletalMesh(Asset);Foreign->RegisterComponent();
    TestFalse(TEXT("Foreign actor ownership rejected without releasing valid registration"),Native->Configure(Foreign,{Pass},true));
    TestFalse(TEXT("Invalid fixed-function state rejected without mutating body"),[&]
        { FEGNativeMeshPass Invalid=Pass;Invalid.State.Cull=19;return Native->Configure(Mesh,{Invalid},true); }());
    Native->DestroyComponent();FlushRenderingCommands();
    TestEqual(TEXT("Unregister removes queued render registration"),GEGNativeRegistrationCount.load(),Before);
    TestTrue(TEXT("Unregister restores original main flag"),Mesh->bRenderInMainPass);
    TestFalse(TEXT("Unregister restores original depth flag"),Mesh->bRenderInDepthPass);
    TestTrue(TEXT("Existing posed component survives native attachment removal"),IsValid(Mesh) && Mesh->GetOwner()==Owner);
    Owner->Destroy();Other->Destroy();return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGNativeStaticLifecycleTest,"ElyGambit.ElysiaNative.StaticPassOwnershipAndRestore",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FEGNativeStaticLifecycleTest::RunTest(const FString&)
{
    // An engine plane is a lifecycle fixture only; it is never character art.
    auto* Asset=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Plane.Plane"));
    if (!TestNotNull(TEXT("Static component test fixture"),Asset)) return false;
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GEngine));
    Instance->InitializeStandalone();UWorld* World=Instance->GetWorld();
    ON_SCOPE_EXIT {Instance->Shutdown();World->DestroyWorld(false);GEngine->DestroyWorldContext(World);};
    World->InitializeActorsForPlay(FURL());World->BeginPlay();
    auto* Owner=World->SpawnActor<AActor>();auto* Other=World->SpawnActor<AActor>();
    auto* Mesh=NewObject<UStaticMeshComponent>(Owner);Owner->AddInstanceComponent(Mesh);Owner->SetRootComponent(Mesh);
    Mesh->SetStaticMesh(Asset);Mesh->RegisterComponent();Mesh->SetRenderInDepthPass(false);
    auto* Native=NewObject<UEGNativeMeshPassComponent>(Owner);Owner->AddInstanceComponent(Native);Native->RegisterComponent();
    auto* Definition=NewObject<UEGNativeMeshPassDefinition>(Owner);FEGNativeMeshPass Pass;Pass.Material=Mesh->GetMaterial(0);Definition->Passes.Add(Pass);
    FlushRenderingCommands();const uint64 Before=GEGNativeRegistrationCount.load();
    TestTrue(TEXT("Existing static component accepts source pass definition"),Native->ApplyDefinition(Mesh,Definition,Owner));
    FlushRenderingCommands();TestEqual(TEXT("One static render registration"),GEGNativeRegistrationCount.load(),Before+1);
    TestTrue(TEXT("Static target keeps actual Actor ownership"),Native->GetTarget()==Mesh && Mesh->GetOwner()==Owner);
    TestFalse(TEXT("Ordinary static main draw replaced"),Mesh->bRenderInMainPass);
    TestTrue(TEXT("Repeated sample reuses one registration"),Native->ApplyDefinition(Mesh,Definition,Owner));
    FlushRenderingCommands();TestEqual(TEXT("No sample registration accumulation"),GEGNativeRegistrationCount.load(),Before+1);
    auto* Foreign=NewObject<UStaticMeshComponent>(Other);Other->AddInstanceComponent(Foreign);Foreign->SetStaticMesh(Asset);Foreign->RegisterComponent();
    TestFalse(TEXT("Cross Actor static borrowing rejected"),Native->Configure(Foreign,{Pass},true));
    Native->DestroyComponent();FlushRenderingCommands();
    TestEqual(TEXT("Static cleanup removes render registration"),GEGNativeRegistrationCount.load(),Before);
    TestTrue(TEXT("Original static main flag restored"),Mesh->bRenderInMainPass);
    TestFalse(TEXT("Original static depth flag restored"),Mesh->bRenderInDepthPass);
    Owner->Destroy();Other->Destroy();return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGNativeMeshSwapLifecycleTest,"ElyGambit.ElysiaNative.MeshSwapSuspendsAndRecovers",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FEGNativeMeshSwapLifecycleTest::RunTest(const FString&)
{
    auto* Plane=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Plane.Plane"));
    if (!TestNotNull(TEXT("Engine plane fixture"),Plane) || !TestNotNull(TEXT("Plane render data"),Plane->GetRenderData())) return false;
    // A private transient duplicate gives us a real render section on material
    // slot 1. Never change the engine asset or shared render data in the test.
    TStrongObjectPtr<UStaticMesh> Alternate(DuplicateObject<UStaticMesh>(Plane,GetTransientPackage()));
    if (!TestNotNull(TEXT("Private mesh fixture"),Alternate.Get()) ||
        !TestNotNull(TEXT("Private mesh render data"),Alternate->GetRenderData()) ||
        !TestTrue(TEXT("Fixture owns distinct render data"),Alternate->GetRenderData()!=Plane->GetRenderData())) return false;
    auto* Material=Plane->GetMaterial(0);
    if (!TestNotNull(TEXT("Plane material"),Material)) return false;
    Alternate->GetStaticMaterials().Add(FStaticMaterial(Material,TEXT("AlternateSlot")));
    int32 ChangedSections=0;
    for (auto& LOD:Alternate->GetRenderData()->LODResources)
        for (auto& Section:LOD.Sections) { Section.MaterialIndex=1; ++ChangedSections; }
    if (!TestTrue(TEXT("Fixture has render sections"),ChangedSections>0)) return false;

    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GEngine));
    Instance->InitializeStandalone(); UWorld* World=Instance->GetWorld();
    ON_SCOPE_EXIT { if(World){World->BeginTearingDown();World->EndPlay(EEndPlayReason::Quit);} Instance->Shutdown();
        if(World){World->DestroyWorld(false);GEngine->DestroyWorldContext(World);} };
    if (!TestNotNull(TEXT("Standalone world"),World)) return false;
    World->InitializeActorsForPlay(FURL()); World->BeginPlay();
    auto* Owner=World->SpawnActor<AActor>(); auto* Lease=World->SpawnActor<AActor>();
    auto* Mesh=NewObject<UStaticMeshComponent>(Owner); Owner->AddInstanceComponent(Mesh); Owner->SetRootComponent(Mesh);
    Mesh->SetStaticMesh(Plane); Mesh->RegisterComponent(); Mesh->SetRenderInMainPass(true); Mesh->SetRenderInDepthPass(false);
    auto* Definition=NewObject<UEGNativeMeshPassDefinition>(Owner); FEGNativeMeshPass Pass; Pass.Material=Material; Definition->Passes.Add(Pass);
    FlushRenderingCommands(); const uint64 Before=GEGNativeRegistrationCount.load();
    auto* Native=UEGNativeRendererLibrary::ApplySourceDefinition(Mesh,Definition,Lease);
    if (!TestNotNull(TEXT("Initial native binding"),Native)) return false;
    FlushRenderingCommands(); TestEqual(TEXT("Initial registration"),GEGNativeRegistrationCount.load(),Before+1);

    Mesh->SetStaticMesh(Alternate.Get());
    TestTrue(TEXT("No-section mesh retains the same lifetime lease"),UEGNativeRendererLibrary::ApplySourceDefinition(Mesh,Definition,Lease)==Native);
    FlushRenderingCommands(); TestEqual(TEXT("No section removes the old registration"),GEGNativeRegistrationCount.load(),Before);
    TestFalse(TEXT("Unavailable replacement never falls back to ordinary main pass"),Mesh->bRenderInMainPass);
    TestFalse(TEXT("Unavailable replacement never falls back to ordinary depth pass"),Mesh->bRenderInDepthPass);
    for(int32 Index=0;Index<3;++Index)
        TestTrue(TEXT("Repeated invalid samples retain one component"),UEGNativeRendererLibrary::ApplySourceDefinition(Mesh,Definition,Lease)==Native);
    TInlineComponentArray<UEGNativeMeshPassComponent*> Components(Owner);
    TestEqual(TEXT("No component recreation while suspended"),Components.Num(),1);

    Mesh->SetStaticMesh(Plane);
    TestTrue(TEXT("Returning valid mesh resumes the same binding"),UEGNativeRendererLibrary::ApplySourceDefinition(Mesh,Definition,Lease)==Native);
    FlushRenderingCommands(); TestEqual(TEXT("One registration restored"),GEGNativeRegistrationCount.load(),Before+1);

    // The private fixture also lets slot 1 be valid before switching to the
    // engine plane, which has no such slot or material.
    Mesh->SetStaticMesh(Alternate.Get());
    auto* SlotOne=NewObject<UEGNativeMeshPassDefinition>(Owner); Pass.MaterialSlot=1; SlotOne->Passes.Add(Pass);
    TestTrue(TEXT("Slot-one definition configures on matching mesh"),UEGNativeRendererLibrary::ApplySourceDefinition(Mesh,SlotOne,Lease)==Native);
    FlushRenderingCommands(); TestEqual(TEXT("Slot-one registration exists"),GEGNativeRegistrationCount.load(),Before+1);
    Mesh->SetStaticMesh(Plane);
    TestTrue(TEXT("Missing slot keeps its existing component"),UEGNativeRendererLibrary::ApplySourceDefinition(Mesh,SlotOne,Lease)==Native);
    FlushRenderingCommands(); TestEqual(TEXT("Missing material slot removes old registration"),GEGNativeRegistrationCount.load(),Before);
    TestFalse(TEXT("Missing slot does not draw replacement as an ordinary pass"),Mesh->bRenderInMainPass);
    Mesh->SetStaticMesh(Alternate.Get()); Native->TickComponent(0.f,LEVELTICK_All,nullptr);
    FlushRenderingCommands(); TestEqual(TEXT("Valid material slot resumes without reconfiguration"),GEGNativeRegistrationCount.load(),Before+1);

    Mesh->SetStaticMesh(nullptr);
    Native->TickComponent(0.f,LEVELTICK_All,nullptr);
    FlushRenderingCommands(); TestEqual(TEXT("Missing mesh also removes registration"),GEGNativeRegistrationCount.load(),Before);
    Mesh->SetStaticMesh(Alternate.Get()); Native->TickComponent(0.f,LEVELTICK_All,nullptr);
    FlushRenderingCommands(); TestEqual(TEXT("Component tick alone resumes registration"),GEGNativeRegistrationCount.load(),Before+1);

    Lease->Destroy(); Native->TickComponent(0.f,LEVELTICK_All,nullptr);
    FlushRenderingCommands(); TestEqual(TEXT("Owner destruction removes registration"),GEGNativeRegistrationCount.load(),Before);
    TestTrue(TEXT("Lease termination restores original main flag"),Mesh->bRenderInMainPass);
    TestFalse(TEXT("Lease termination restores original depth flag"),Mesh->bRenderInDepthPass);
    Owner->Destroy(); return true;
}
#endif
