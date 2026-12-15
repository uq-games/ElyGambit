#include "Modules/ModuleManager.h"
#include "Features/IModularFeatures.h"
#include "Presentation/EGSourceAnimationDataModel.h"
#include "UI/EGEditorProbeServiceImpl.h"
#include "Presentation/EGPresentationAuthoringServiceImpl.h"

class FElyGambitEditorModule final : public IModuleInterface
{
 FEGEditorProbeService EditorProbes;
 FEGPresentationAuthoringService PresentationAuthoring;
public:
 virtual void StartupModule() override
 {
  EGSourceAnimationDataModel::Register();
  IModularFeatures::Get().RegisterModularFeature(IEGPresentationAuthoringService::FeatureName(), &PresentationAuthoring);
  IModularFeatures::Get().RegisterModularFeature(IEGEditorProbeService::FeatureName(), &EditorProbes);
 }
 virtual void ShutdownModule() override
 {
  IModularFeatures::Get().UnregisterModularFeature(IEGEditorProbeService::FeatureName(), &EditorProbes);
  IModularFeatures::Get().UnregisterModularFeature(IEGPresentationAuthoringService::FeatureName(), &PresentationAuthoring);
  EGSourceAnimationDataModel::Unregister();
 }
};
IMPLEMENT_MODULE(FElyGambitEditorModule,ElyGambitEditor);
