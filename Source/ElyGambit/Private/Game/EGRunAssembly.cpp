#include "Game/EGRunAssembly.h"
#include "Data/EGSevenStageDefinition.h"

bool EGRunAssembly::Resolve(EEGRunAssemblyMode Mode, UObject* Outer, UEGRunDefinition* Seed,
 const FString& LevelName, UEGRunDefinition*& OutRun, FString& OutError)
{
 OutRun=nullptr;
 OutError.Reset();
 if(!Seed)
 {
  OutError=TEXT("Run definition is missing.");
  return false;
 }
 bool bBuild=false;
 switch(Mode)
 {
 case EEGRunAssemblyMode::LegacyAuto:
  bBuild=Seed->GetPathName()==TEXT("/Game/Blueprints/Game/Board7x7/MonsterSkills20261026/DA_TwoStageRun_Monsters.DA_TwoStageRun_Monsters")&&
   LevelName==TEXT("L_ElysianBoard_7x7");
  break;
 case EEGRunAssemblyMode::UseAuthoredDefinition:
  break;
 case EEGRunAssemblyMode::BuildSevenStageFromSeed:
  bBuild=true;
  break;
 default:
  OutError=TEXT("Invalid run assembly mode.");
  return false;
 }
 if(!bBuild){OutRun=Seed;return true;}
 OutRun=EGSevenStage::Build(Outer,Seed);
 if(!OutRun)
 {
  OutError=FString::Printf(TEXT("Unable to build seven-stage run from %s."),*Seed->GetPathName());
  return false;
 }
 return true;
}
