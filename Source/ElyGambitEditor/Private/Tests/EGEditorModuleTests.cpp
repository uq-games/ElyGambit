#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Features/IModularFeatures.h"
#include "UObject/SoftObjectPath.h"
#include "UI/EGWidgetAuthoringService.h"
#include "UI/EGEditorProbeService.h"
#include "Presentation/EGPresentationAuthoringService.h"
#include "Presentation/EGSecondaryMotion.h"
#include "Presentation/EGChessNiagaraBurst.h"
#include "Misc/ScopeExit.h"
#include "UI/EGWidgetEditorLibrary.h"
#include "Presentation/EGAnimationAuthoringLibrary.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/Skeleton.h"
#include "UObject/Package.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGEditorServicesTest,"ElyGambit.Editor.AuthoringBridge",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FEGEditorServicesTest::RunTest(const FString&)
{
 TestTrue(TEXT("Editor service registered"),IModularFeatures::Get().IsModularFeatureAvailable(IEGWidgetAuthoringService::FeatureName()));
 TestTrue(TEXT("PIE probe service registered in editor"),IModularFeatures::Get().IsModularFeatureAvailable(IEGEditorProbeService::FeatureName()));
 TestTrue(TEXT("Presentation authoring service registered in editor"),IEGPresentationAuthoringService::Get()!=nullptr);
 TestEqual(TEXT("Original UI reflection path retained"),UEGWidgetEditorLibrary::StaticClass()->GetPathName(),FString(TEXT("/Script/ElyGambit.EGWidgetEditorLibrary")));
 TestEqual(TEXT("Authoring class moved into editor module"),UEGAnimationAuthoringLibrary::StaticClass()->GetPathName(),FString(TEXT("/Script/ElyGambitEditor.EGAnimationAuthoringLibrary")));
 for(const TCHAR* Name:{TEXT("EGAnimationAuthoringLibrary"),TEXT("EGAnimationEditLibrary"),TEXT("EGAnimationRetargetLibrary"),TEXT("EGCombatAuthoringLibrary"),TEXT("EGContentMaintenanceLibrary"),TEXT("EGElysiaNativeAuthoringLibrary"),TEXT("EGSourceMeshColorLibrary")})
 {
  const FString CurrentPath=FString(TEXT("/Script/ElyGambitEditor."))+Name;
  FSoftObjectPath EditorPath(CurrentPath);
  auto* EditorClass=Cast<UClass>(EditorPath.TryLoad());
  if(TestNotNull(FString(TEXT("Current editor authoring class loads: "))+Name,EditorClass))
   TestEqual(TEXT("Authoring class uses its current module"),EditorClass->GetPathName(),CurrentPath);
 }
 TestNotNull(TEXT("Stable UI authoring reflection entry"),UEGWidgetEditorLibrary::StaticClass()->FindFunctionByName(TEXT("BuildWidgetAssets")));
 TestNotNull(TEXT("Stable animation authoring reflection entry"),UEGAnimationAuthoringLibrary::StaticClass()->FindFunctionByName(TEXT("CreateSourceAnimation")));
 TestFalse(TEXT("Empty migration rejected by editor service"),UEGWidgetEditorLibrary::RenamePlannedAssets({},{}));
 return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGEditorProbeUnavailableTest,"ElyGambit.Editor.ProbeServiceUnavailable",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FEGEditorProbeUnavailableTest::RunTest(const FString&)
{
 // A packaged runtime has no provider. Exercise that boundary without launching PIE,
 // writing a screenshot, or changing a live world. Restore providers even on failure.
 auto& Features = IModularFeatures::Get();
 const auto Providers = Features.GetModularFeatureImplementations<IEGEditorProbeService>(IEGEditorProbeService::FeatureName());
 for (auto* Provider : Providers) Features.UnregisterModularFeature(IEGEditorProbeService::FeatureName(), Provider);
 ON_SCOPE_EXIT
 {
  for (auto* Provider : Providers) Features.RegisterModularFeature(IEGEditorProbeService::FeatureName(), Provider);
 };
 TestFalse(TEXT("PIE request fails safely without editor service"), UEGWidgetEditorLibrary::StartPIEWindow());
 TestFalse(TEXT("Capture does not write without editor service"), UEGWidgetEditorLibrary::CapturePIE(TEXT("UnavailableProbe.png")));
 TestFalse(TEXT("Input is not injected without editor service"), UEGWidgetEditorLibrary::TestKey(TEXT("Enter")));
 TestFalse(TEXT("Combat attributes are not mutated without editor service"), UEGWidgetEditorLibrary::SetCombatProbeAttributes(nullptr, 1.f, 1.f, 0.f));
 TestEqual(TEXT("Render size has an inert fallback"), UEGWidgetEditorLibrary::GetProbeRenderSize(), FVector2D::ZeroVector);
 TestNull(TEXT("Combat probe has an inert fallback"), UEGWidgetEditorLibrary::SpawnCombatProbeDuplicate(nullptr, FVector::ZeroVector));
 return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGPresentationAuthoringBoundaryTest,"ElyGambit.Editor.PresentationAuthoringBoundary",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FEGPresentationAuthoringBoundaryTest::RunTest(const FString&)
{
 TestEqual(TEXT("Secondary motion reflection path remains stable"),UEGSecondaryMotionLibrary::StaticClass()->GetPathName(),FString(TEXT("/Script/ElyGambit.EGSecondaryMotionLibrary")));
 TestNotNull(TEXT("Saved Niagara audit reflection entry remains available"),AEGChessNiagaraBurst::StaticClass()->FindFunctionByName(TEXT("AuditPrivateSystem")));
 TestEqual(TEXT("Available authoring rejects null mesh with original result"),UEGSecondaryMotionLibrary::AuditMesh(nullptr),FString(TEXT("{}")));
 TestEqual(TEXT("Available motion validator retains input validation"),UEGSecondaryMotionLibrary::ValidateMotion(nullptr,nullptr),FString(TEXT("{\"error\":\"invalid_input\"}")));
 TestFalse(TEXT("Null animation copy is rejected"),UEGSecondaryMotionLibrary::CopyBoneAnimation(nullptr,nullptr));
 auto& Features=IModularFeatures::Get();
 const auto Providers=Features.GetModularFeatureImplementations<IEGPresentationAuthoringService>(IEGPresentationAuthoringService::FeatureName());
 for(auto* Provider:Providers)Features.UnregisterModularFeature(IEGPresentationAuthoringService::FeatureName(),Provider);
 ON_SCOPE_EXIT
 {
  for(auto* Provider:Providers)Features.RegisterModularFeature(IEGPresentationAuthoringService::FeatureName(),Provider);
 };
 TestNull(TEXT("Runtime can operate without an authoring provider"),IEGPresentationAuthoringService::Get());
 TestEqual(TEXT("Mesh audit has original packaged fallback"),UEGSecondaryMotionLibrary::AuditMesh(nullptr),FString(TEXT("{\"error\":\"editor_only\"}")));
 TestEqual(TEXT("Niagara audit has original packaged fallback"),AEGChessNiagaraBurst::AuditPrivateSystem(nullptr),FString(TEXT("{\"status\":\"UNAVAILABLE_OUTSIDE_EDITOR\"}")));
 TestFalse(TEXT("Skeleton changes are rejected without provider"),UEGSecondaryMotionLibrary::AssignDerivedSkeleton(nullptr,nullptr));
 UEGSecondaryMotionLibrary::TickPreview(nullptr,.1f);
 return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGPresentationAuthoringMeshTest,"ElyGambit.Editor.PresentationAuthoringMeshReadOnly",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FEGPresentationAuthoringMeshTest::RunTest(const FString&)
{
 auto* Mesh=LoadObject<USkeletalMesh>(nullptr,TEXT("/Game/Assets/Characters/Elysia/Reimport20261101/Meshes/SK_C1_Body.SK_C1_Body"));
 if(!TestNotNull(TEXT("Production mesh loads for editor authoring audit"),Mesh))return false;
 const bool WasDirty=Mesh->GetOutermost()->IsDirty();
 TSharedPtr<FJsonObject> Audit;
 const FString Json=UEGSecondaryMotionLibrary::AuditMesh(Mesh,false);
 if(!TestTrue(TEXT("Editor provider returns structured audit for actual mesh"),FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json),Audit)&&Audit.IsValid()))return false;
 TestEqual(TEXT("Audit identifies requested mesh"),Audit->GetStringField(TEXT("mesh")),Mesh->GetPathName());
 TestEqual(TEXT("Audit retains real skeleton binding"),Audit->GetStringField(TEXT("skeleton")),GetPathNameSafe(Mesh->GetSkeleton()));
 TestEqual(TEXT("Audit traverses every reference bone"),Audit->GetArrayField(TEXT("bones")).Num(),Mesh->GetRefSkeleton().GetNum());
 TestEqual(TEXT("Audit reports real LOD count"),static_cast<int32>(Audit->GetNumberField(TEXT("lod_count"))),Mesh->GetLODNum());
 TestFalse(TEXT("Non-vertex audit does not emit full vertex payload"),Audit->HasField(TEXT("vertex_data")));
 TestEqual(TEXT("Read-only authoring audit preserves package dirty state"),Mesh->GetOutermost()->IsDirty(),WasDirty);
 return true;
}
#endif
