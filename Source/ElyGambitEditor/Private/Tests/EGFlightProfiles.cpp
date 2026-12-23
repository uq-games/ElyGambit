#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "AbilitySystemGlobals.h"
#include "Engine/StaticMesh.h"
#include "GameplayCueManager.h"
#include "GameplayCueSet.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#include "Presentation/EGCombatCue.h"

namespace
{
	// Equal framing, no material or particles. Uniform scaling is intentional:
	// widening just the wings changes the profile, changing the unit scale does not.
	constexpr int32 Width = 192;

	struct FFlightMask
	{
		FString Name;
		TArray<uint8> Pixels;

		explicit FFlightMask(FString InName) : Name(MoveTemp(InName))
		{
			Pixels.SetNumZeroed(Width * Width);
		}

		void AddTriangle(FVector2f A, FVector2f B, FVector2f C)
		{
			auto Side = [](const FVector2f& U, const FVector2f& V, const FVector2f& P)
			{
				return (V.X - U.X) * (P.Y - U.Y) - (P.X - U.X) * (V.Y - U.Y);
			};
			const float SignedArea = Side(A, B, C);
			if (FMath::Abs(SignedArea) < UE_SMALL_NUMBER) return;
			if (SignedArea < 0.f) Swap(B, C);
			const auto Low = [](float I) { return FMath::Max(0, FMath::FloorToInt(I)); };
			const auto High = [](float I) { return FMath::Min(Width - 1, FMath::CeilToInt(I)); };
			const int32 Left = Low(FMath::Min3(A.X, B.X, C.X)), Right = High(FMath::Max3(A.X, B.X, C.X));
			const int32 Top = Low(FMath::Min3(A.Y, B.Y, C.Y)), Bottom = High(FMath::Max3(A.Y, B.Y, C.Y));
			for (int32 Y = Top; Y <= Bottom; ++Y)
			{
				for (int32 X = Left; X <= Right; ++X)
				{
					const FVector2f P(X + .5f, Y + .5f);
					if (Side(A, B, P) >= 0.f && Side(B, C, P) >= 0.f && Side(C, A, P) >= 0.f)
					{
						Pixels[Y * Width + X] = 1;
					}
				}
			}
		}

		float Similarity(const FFlightMask& Other) const
		{
			int32 Common = 0, Total = 0;
			for (int32 I = 0; I < Pixels.Num(); ++I)
			{
				Common += Pixels[I] & Other.Pixels[I];
				Total += Pixels[I] | Other.Pixels[I];
			}
			return Total ? float(Common) / Total : 1.f;
		}
	};

	bool ReadProfile(const UStaticMesh& Body, FFlightMask& Mask, int32& Faces)
	{
		const FMeshDescription* Geometry = Body.GetMeshDescription(0);
		if (!Geometry) return false;
		const auto UVs = FStaticMeshConstAttributes(*Geometry).GetVertexInstanceUVs();
		const auto Size = Body.GetBounds().BoxExtent;
		const float Extent = static_cast<float>(FMath::Max(Size.X, Size.Y));
		if (Extent < 1.f || !UVs.IsValid() || UVs.GetNumChannels() == 0) return false;

		const FVector3f Origin(Body.GetBounds().Origin);
		auto Project = [&](FVertexID Vertex)
		{
			const FVector3f P = Geometry->GetVertexPosition(Vertex) - Origin;
			return FVector2f(P.X, P.Y) * ((Width * .5f - 2.f) / Extent) + FVector2f(Width * .5f, Width * .5f);
		};
		TSet<int32> Cuts;
		for (const FTriangleID Id : Geometry->Triangles().GetElementIDs())
		{
			// UV0 encodes one radiance/palette pair for the entire face. Any
			// interpolation across a bin creates stripes on moving edges.
			int32 Previous = INDEX_NONE;
			for (const auto Instance : Geometry->GetTriangleVertexInstances(Id))
			{
				const FVector2f UV = UVs.Get(Instance, 0);
				if (UV.ContainsNaN() || UV.X < 0.f || UV.X >= 1.f || UV.Y < 0.f || UV.Y >= 1.f) return false;
				const int32 Code = FMath::FloorToInt(UV.X * 512.f) + 512 * FMath::FloorToInt(UV.Y * 256.f);
				if (Previous != INDEX_NONE && Code != Previous) return false;
				Cuts.Add(Code);
				Previous = Code;
			}
			const auto Vertices = Geometry->GetTriangleVertices(Id);
			Mask.AddTriangle(Project(Vertices[0]), Project(Vertices[1]), Project(Vertices[2]));
		}
		const int32 Count = Geometry->Triangles().Num();
		Faces += Count;
		return Count >= 40 && Count <= 1500 && Cuts.Num() >= 6 && Mask.Pixels.Contains(1);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGFlightProfiles, "ElyGambit.Contract.Presentation.FlightProfiles",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGFlightProfiles::RunTest(const FString&)
{
	auto* Manager = UAbilitySystemGlobals::Get().GetGameplayCueManager();
	const auto* Cues = Manager ? Manager->GetRuntimeCueSet() : nullptr;
	if (!TestNotNull(TEXT("Gameplay cue set"), Cues)) return false;

	TArray<FFlightMask> Shapes;
	int32 Faces = 0;
	for (const auto& Cue : Cues->GameplayCueData)
	{
		if (!Cue.GameplayCueNotifyObj.GetAssetFName().ToString().StartsWith(TEXT("GCN_"))) continue;
		auto* Class = Cast<UClass>(Cue.GameplayCueNotifyObj.TryLoad());
		const auto* Burst = Class ? Cast<UEGCombatBurst>(Class->GetDefaultObject()) : nullptr;
		if (!Burst || Burst->Appearance.Origin != EEGEffectOrigin::Flight) continue;
		const auto* Body = Burst->Appearance.FlightMesh.Get();
		if (!TestNotNull(*Cue.GameplayCueTag.ToString(), Body)) continue;
		auto& Shape = Shapes.Emplace_GetRef(Body->GetName());
		TestTrue(*(Shape.Name + TEXT(" LOD0, palette and geometry budget")), ReadProfile(*Body, Shape, Faces));
	}

	float MaxIoU = 0.f;
	int32 Pairs = 0;
	TestTrue(TEXT("All sixteen distinct silhouettes"), Shapes.Num() >= 16);
	for (int32 I = 0; I < Shapes.Num(); ++I)
	{
		const FFlightMask& A = Shapes[I];
		TestEqual(*(A.Name + TEXT(" detects an identical outline")), A.Similarity(A), 1.f);
		for (int32 J = 0; J < I; ++J)
		{
			const FFlightMask& B = Shapes[J];
			const float Score = A.Similarity(B);
			MaxIoU = FMath::Max(MaxIoU, Score);
			++Pairs;
			if (Score > .65f)
			{
				AddError(FString::Printf(TEXT("Similar flight shapes %s / %s: %.4f"), *A.Name, *B.Name, Score));
			}
		}
	}
	AddInfo(FString::Printf(TEXT("Flight shapes=%d pairs=%d largestIoU=%.4f triangles=%d"),
						Shapes.Num(), Pairs, MaxIoU, Faces));
	return !HasAnyErrors();
}

#endif
