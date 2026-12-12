#pragma once

#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

namespace EGPIECueCapture
{
inline bool SaveCueViewport(FAutomationTestBase& Test,FViewport& Viewport,const FString& Path)
{
 const FIntPoint Size=Viewport.GetSizeXY();
 TArray<FColor> Pixels;
 if(!Viewport.ReadPixels(Pixels)||Pixels.Num()!=Size.X*Size.Y)return Test.TestTrue(TEXT("Read board viewport"),false);
 TArray64<uint8> Png;
 FImageUtils::PNGCompressImageArray(Size.X,Size.Y,Pixels,Png);
 IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path),true);
 Test.AddInfo(Path);
 return Test.TestTrue(TEXT("Save board cue screenshot"),FFileHelper::SaveArrayToFile(Png,*Path));
}
}
