#if WITH_DEV_AUTOMATION_TESTS

#include "EGHeroDataAsset.h"
#include "Engine/AssetManager.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture.h"
#include "Materials/MaterialInterface.h"
#include "MeshDescription.h"
#include "Misc/AutomationTest.h"
#include "StaticMeshAttributes.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGGlassBow, "ElyGambit.Contract.Presentation.GlassBow",
                                EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGGlassBow::RunTest(const FString&)
{
	const auto Hero = UAssetManager::Get().GetPrimaryAssetPath(FPrimaryAssetId(TEXT("Hero"), TEXT("DA_Hero_Human")));
	const auto* Owner = Cast<UEGHeroDataAsset>(Hero.TryLoad());
	if (!TestNotNull(TEXT("Charge profile"), Owner)) return false;

	USkeletalMesh* Mesh = nullptr;
	UMaterialInterface* Surface = nullptr;
	int32 Cycles = 0;
	for (const auto& Motion : Owner->PresentationProfile.Motions)
	{
		for (const auto& Track : Motion.Tracks)
		{
			if (Track.Part != TEXT("IceBow")) continue;
			if (!TestEqual(TEXT("One bow override"), Track.Materials.Num(), 1)) return false;
			auto* Part = Track.Mesh.LoadSynchronous();
			auto* Material = Track.Materials[0].Material.LoadSynchronous();
			if (!TestNotNull(TEXT("Skinned bow"), Part) || !TestNotNull(TEXT("Bow material"), Material)) return false;
			if (Cycles > 0) TestTrue(TEXT("Both draws share surface and charts"), Part == Mesh && Material == Surface);
			Mesh = Part;
			Surface = Material;
			++Cycles;
		}
	}
	if (!TestEqual(TEXT("First and repeat"), Cycles, 2) || !Mesh || !Surface) return false;
	UTexture* Field = nullptr;
	Surface->GetTextureParameterValue(FHashedMaterialParameterInfo(FName(TEXT("TidalField"))), Field);
	if (!TestNotNull(TEXT("Bound geometric field"), Field)) return false;
	const FMeshDescription* Shape = Mesh->GetMeshDescription(0);
	if (!TestNotNull(TEXT("Bow geometry"), Shape)) return false;
	const auto UV = FStaticMeshConstAttributes(*Shape).GetVertexInstanceUVs();
	if (!TestTrue(TEXT("Colour and glass charts"), UV.IsValid() && UV.GetNumChannels() >= 2)) return false;
	const int32 Width = Field->Source.GetSizeX(), Height = Field->Source.GetSizeY();
	TArray64<uint8> Bytes;
	if (!TestTrue(TEXT("Linear BGRA geometry data"), !Field->SRGB && Field->Source.GetFormat() == TSF_BGRA8 &&
		Field->Source.GetMipData(Bytes, 0) && Width == 512 && Height == 512 && Bytes.Num() == Width * Height * 4))
	{
		return false;
	}

	// A material can compile while sampling the wrong or vertically inverted chart.
	// A small number of string triangles lie outside the limb distance field by design.
	int32 Inside[2] = {};
	int32 Faces = 0;
	for (const auto Id : Shape->Triangles().GetElementIDs())
	{
		for (int32 Chart = 0; Chart < 2; ++Chart)
		{
			FVector2f P(0.f);
			for (const auto Corner : Shape->GetTriangleVertexInstances(Id)) P += UV.Get(Corner, Chart);
			int32 X = FMath::Clamp(FMath::RoundToInt(P.X * (Width - 1) / 3.f), 0, Width - 1);
			int32 Y = FMath::Clamp(FMath::RoundToInt(P.Y * (Height - 1) / 3.f), 0, Height - 1);
			if (Bytes[(Y * Width + X) * 4 + 2] > 120) ++Inside[Chart];
		}
		++Faces;
	}
	AddInfo(FString::Printf(TEXT("IceBow triangles=%d UV0=%d UV1=%d"), Faces, Inside[0], Inside[1]));
	return TestTrue(TEXT("At least 95% in UV1 and distinct from colour chart"),
	                Faces > 2000 && Inside[1] >= .95f * Faces && Inside[0] < .4f * Faces);
}

#endif
