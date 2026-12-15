#include "Presentation/EGPresentationAuthoringServiceImpl.h"
#include "Validation/EGAuthoringScope.h"
#include "Presentation/EGSecondaryMotion.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "Animation/AnimationAsset.h"
#include "Animation/Skeleton.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimData/IAnimationDataModel.h"
#include "Animation/AnimData/IAnimationDataController.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "SkeletalMeshAttributes.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "NiagaraSystem.h"
#include "NiagaraEmitter.h"
#include "NiagaraRendererProperties.h"
#include "NiagaraScriptSourceBase.h"
#include "UObject/UnrealType.h"
#include "Editor.h"
#include "EditorViewportClient.h"

void FEGPresentationAuthoringService::TickPreview(USkeletalMeshComponent* Mesh, float DeltaSeconds)
{
	if (!Mesh || !FMath::IsFinite(DeltaSeconds) || DeltaSeconds <= 0.f) return;
	Mesh->TickAnimation(FMath::Min(DeltaSeconds, .15f), false);
	Mesh->RefreshBoneTransforms(); Mesh->UpdateBounds(); Mesh->MarkRenderTransformDirty(); Mesh->MarkRenderDynamicDataDirty();
}

FString FEGPresentationAuthoringService::AuditMesh(USkeletalMesh* Mesh, bool bIncludeVertices)
{
	if (!Mesh) return TEXT("{}");
	auto Result = MakeShared<FJsonObject>();
	Result->SetStringField(TEXT("mesh"), Mesh->GetPathName());
	Result->SetStringField(TEXT("skeleton"), GetPathNameSafe(Mesh->GetSkeleton()));
	Result->SetStringField(TEXT("physics_asset"), GetPathNameSafe(Mesh->GetPhysicsAsset()));
	Result->SetStringField(TEXT("post_process"), GetPathNameSafe(Mesh->GetPostProcessAnimBlueprint()));
	Result->SetNumberField(TEXT("clothing_assets"), Mesh->GetMeshClothingAssets().Num());
	Result->SetNumberField(TEXT("morph_targets"), Mesh->GetMorphTargets().Num());
	Result->SetNumberField(TEXT("lod_count"), Mesh->GetLODNum());
	const auto& Ref = Mesh->GetRefSkeleton();
	TArray<FTransform> Component;
	TArray<TSharedPtr<FJsonValue>> Bones, Vertices;
	TArray<int32> Counts; Counts.Init(0, Ref.GetNum());
	const auto Vec = [](const FVector& V) { return TArray<TSharedPtr<FJsonValue>>{MakeShared<FJsonValueNumber>(V.X), MakeShared<FJsonValueNumber>(V.Y), MakeShared<FJsonValueNumber>(V.Z)}; };
	if (const FMeshDescription* MD = Mesh->GetMeshDescription(0))
	{
		FSkeletalMeshConstAttributes Attr(*MD);
		const auto Positions = Attr.GetVertexPositions();
		const auto Weights = Attr.GetVertexSkinWeights();
		for (const FVertexID V : MD->Vertices().GetElementIDs())
		{
			TArray<TSharedPtr<FJsonValue>> Influence;
			for (const auto Weight : Weights.Get(V))
			{
				if (Weight.GetWeight() <= 0.f) continue;
				if (Counts.IsValidIndex(Weight.GetBoneIndex())) ++Counts[Weight.GetBoneIndex()];
				if (bIncludeVertices) Influence.Add(MakeShared<FJsonValueArray>(TArray<TSharedPtr<FJsonValue>>{MakeShared<FJsonValueNumber>(Weight.GetBoneIndex()), MakeShared<FJsonValueNumber>(Weight.GetWeight())}));
			}
			if (bIncludeVertices)
			{
				auto Entry = MakeShared<FJsonObject>(); Entry->SetNumberField(TEXT("id"), V.GetValue());
				Entry->SetArrayField(TEXT("position"), Vec(FVector(Positions[V])));
				Entry->SetArrayField(TEXT("weights"), Influence); Vertices.Add(MakeShared<FJsonValueObject>(Entry));
			}
		}
		Result->SetNumberField(TEXT("vertices"), MD->Vertices().Num());
	}
	for (int32 I = 0; I < Ref.GetNum(); ++I)
	{
		const int32 Parent = Ref.GetParentIndex(I);
		Component.Add(Parent == INDEX_NONE ? Ref.GetRefBonePose()[I] : Ref.GetRefBonePose()[I] * Component[Parent]);
		auto Entry = MakeShared<FJsonObject>(); Entry->SetStringField(TEXT("name"), Ref.GetBoneName(I).ToString());
		Entry->SetNumberField(TEXT("parent"), Parent); Entry->SetNumberField(TEXT("weighted_vertices"), Counts[I]);
		Entry->SetArrayField(TEXT("position"), Vec(Component[I].GetTranslation())); Bones.Add(MakeShared<FJsonValueObject>(Entry));
	}
	Result->SetArrayField(TEXT("bones"), Bones);
	if (bIncludeVertices) Result->SetArrayField(TEXT("vertex_data"), Vertices);
	FString Json; auto Writer = TJsonWriterFactory<>::Create(&Json); FJsonSerializer::Serialize(Result, Writer); return Json;
}

bool FEGPresentationAuthoringService::AssignDerivedSkeleton(UObject* Asset, USkeleton* Skeleton)
{
	USkeleton* Previous = nullptr;
	if (auto* Mesh = Cast<USkeletalMesh>(Asset)) Previous = Mesh->GetSkeleton();
	if (auto* Animation = Cast<UAnimationAsset>(Asset)) Previous = Animation->GetSkeleton();
	if (!Previous || !Skeleton) return false;
	const auto& OldRef = Previous->GetReferenceSkeleton();
	const auto& NewRef = Skeleton->GetReferenceSkeleton();
	for (int32 I = 0; I < OldRef.GetNum(); ++I)
	{
		const int32 J = NewRef.FindBoneIndex(OldRef.GetBoneName(I));
		if (J == INDEX_NONE || !OldRef.GetRefBonePose()[I].Equals(NewRef.GetRefBonePose()[J], .001f)) return false;
		const int32 P = OldRef.GetParentIndex(I), Q = NewRef.GetParentIndex(J);
		if ((P == INDEX_NONE) != (Q == INDEX_NONE) || (P != INDEX_NONE && OldRef.GetBoneName(P) != NewRef.GetBoneName(Q))) return false;
	}
	if (auto* Mesh = Cast<USkeletalMesh>(Asset)) Mesh->SetSkeleton(Skeleton);
	if (auto* Animation = Cast<UAnimationAsset>(Asset)) Animation->SetSkeleton(Skeleton);
	Asset->MarkPackageDirty(); return true;
}

bool FEGPresentationAuthoringService::CopyBoneAnimation(UAnimSequence* Source, UAnimSequence* Destination)
{
	if (!Source || !Destination || Source == Destination || !Source->GetDataModel()) return false;
	const auto* Model = Source->GetDataModel();
	if (!Source->Notifies.IsEmpty() || Model->GetNumberOfFloatCurves() || Model->GetNumberOfTransformCurves()) return false;
	// Same original hierarchy and rest poses are mandatory; no retargeting is performed here.
	const auto& From = Source->GetSkeleton()->GetReferenceSkeleton();
	const auto& To = Destination->GetSkeleton()->GetReferenceSkeleton();
	for (int32 I = 0; I < From.GetNum(); ++I)
	{
		const int32 J = To.FindBoneIndex(From.GetBoneName(I));
		if (J == INDEX_NONE || !From.GetRefBonePose()[I].Equals(To.GetRefBonePose()[J], .001f)) return false;
	}
	auto& Controller = Destination->GetController();
	Controller.OpenBracket(FText::FromString(TEXT("Copy original prototype bone keys")), false);
	Controller.RemoveAllBoneTracks(false);
	Controller.SetFrameRate(Model->GetFrameRate(), false);
	Controller.SetNumberOfFrames(FFrameNumber(Model->GetNumberOfFrames()), false);
	TArray<FName> Names; Model->GetBoneTrackNames(Names); bool bOk = true;
	for (const FName Name : Names)
	{
		TArray<FTransform> Keys; Model->GetBoneTrackTransforms(Name, Keys);
		TArray<FVector> Pos, Scale; TArray<FQuat> Rot;
		for (const auto& K : Keys) { Pos.Add(K.GetTranslation()); Rot.Add(K.GetRotation()); Scale.Add(K.GetScale3D()); }
		bOk &= Controller.AddBoneCurve(Name, false) && Controller.SetBoneTrackKeys(Name, Pos, Rot, Scale, false);
	}
	Controller.NotifyPopulated(); Controller.CloseBracket(false);
	Destination->MarkPackageDirty(); return bOk;
}

FString FEGPresentationAuthoringService::ValidateMotion(USkeletalMesh* Mesh, UAnimationAsset* Animation, int32 FPS)
{
	if (!Mesh || FPS < 1 || (Animation && Animation->GetSkeleton() != Mesh->GetSkeleton())) return TEXT("{\"error\":\"invalid_input\"}");
	const auto Values = UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(false)
		.CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false).CreateFXSystem(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
	AActor* Actor = World->SpawnActor<AActor>();
	auto MakeComponent = [&](const TCHAR* Name)
	{
		auto* C = NewObject<USkeletalMeshComponent>(Actor, Name);
		Actor->AddInstanceComponent(C); C->SetSkeletalMeshAsset(Mesh);
		C->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		C->bEnableUpdateRateOptimizations = false; C->RegisterComponentWithWorld(World);
		C->PlayAnimation(Animation, true); return C;
	};
	auto* Enabled = MakeComponent(TEXT("Enabled")); auto* Disabled = MakeComponent(TEXT("Disabled"));
	auto Result = MakeShared<FJsonObject>();
	const bool Active = UEGSecondaryMotionLibrary::SetSecondaryMotion(Enabled, true) && UEGSecondaryMotionLibrary::SetSecondaryMotion(Disabled, false);
	Result->SetBoolField(TEXT("post_process_active"), Active); Result->SetNumberField(TEXT("fps"), FPS);
	const auto& Ref = Mesh->GetRefSkeleton();
	TArray<double> Peaks, Settled; Peaks.Init(0., Ref.GetNum()); Settled.Init(0., Ref.GetNum());
	double MainMax = 0., ElapsedMs = 0., OffMs = 0.; bool Finite = true;
	TArray<TSharedPtr<FJsonValue>> Samples;
	for (int32 F = 0; F < FPS * 5; ++F)
	{
		const float T = float(F) / FPS, Dt = 1.f / FPS;
		const float Phase = FMath::Min(T, 1.5f);
		const FVector Location(25.f * FMath::Sin(Phase * 4.f), 0., 2.f * FMath::Sin(Phase * 8.f));
		const FRotator Rotation(0., 18.f * FMath::Sin(Phase * 4.f), 0.);
		for (auto* C : {Enabled, Disabled})
		{
			C->SetWorldLocationAndRotation(Location, Rotation);
			if (F == FPS * 2) { C->SetWorldLocation(FVector(1500, 0, 0), false, nullptr, ETeleportType::TeleportPhysics); UEGSecondaryMotionLibrary::ResetSecondaryMotion(C); }
			const double Start = FPlatformTime::Seconds();
			C->TickAnimation(F == FPS * 3 ? .15f : Dt, false); C->RefreshBoneTransforms();
			const double Ms = (FPlatformTime::Seconds() - Start) * 1000.;
			if (C == Enabled) ElapsedMs += Ms; else OffMs += Ms;
		}
		const auto& A = Enabled->GetComponentSpaceTransforms(); const auto& B = Disabled->GetComponentSpaceTransforms();
		if (A.Num() != Ref.GetNum() || B.Num() != Ref.GetNum()) { Finite = false; break; }
		auto Frame = MakeShared<FJsonObject>(); Frame->SetNumberField(TEXT("time"), T);
		for (int32 I = 0; I < Ref.GetNum(); ++I)
		{
			Finite &= !A[I].ContainsNaN() && !B[I].ContainsNaN();
			const double Angle = FMath::RadiansToDegrees(A[I].GetRotation().AngularDistance(B[I].GetRotation()));
			Peaks[I] = FMath::Max(Peaks[I], Angle); if (T > 4.5f) Settled[I] = FMath::Max(Settled[I], Angle);
			const FString Name = Ref.GetBoneName(I).ToString();
			if (Name.StartsWith(TEXT("Bip001"))) MainMax = FMath::Max(MainMax, Angle);
			if (F % FMath::Max(1, FPS / 30) == 0 && (Name.Contains(TEXT("Breast")) || Name.Contains(TEXT("EG_Glute")) || Name.Contains(TEXT("Skirt_B_"))))
				Frame->SetNumberField(Name, Angle);
		}
		if (F % FMath::Max(1, FPS / 30) == 0) Samples.Add(MakeShared<FJsonValueObject>(Frame));
	}
	TArray<TSharedPtr<FJsonValue>> Bones;
	for (int32 I = 0; I < Ref.GetNum(); ++I)
	{
		auto Entry = MakeShared<FJsonObject>(); Entry->SetStringField(TEXT("name"), Ref.GetBoneName(I).ToString());
		Entry->SetNumberField(TEXT("peak_degrees"), Peaks[I]); Entry->SetNumberField(TEXT("settled_degrees"), Settled[I]); Bones.Add(MakeShared<FJsonValueObject>(Entry));
	}
	Result->SetBoolField(TEXT("finite"), Finite); Result->SetNumberField(TEXT("main_bone_max_degrees"), MainMax);
	Result->SetNumberField(TEXT("enabled_mean_ms"), ElapsedMs / (FPS * 5)); Result->SetNumberField(TEXT("disabled_mean_ms"), OffMs / (FPS * 5));
	Result->SetArrayField(TEXT("bones"), Bones); Result->SetArrayField(TEXT("samples"), Samples);
	World->DestroyWorld(false);
	FString Json; auto Writer = TJsonWriterFactory<>::Create(&Json); FJsonSerializer::Serialize(Result, Writer); return Json;
}

FString FEGPresentationAuthoringService::AuditPrivateSystem(UNiagaraSystem* System)
{
 TSharedRef<FJsonObject> Root=MakeShared<FJsonObject>();TArray<TSharedPtr<FJsonValue>> Rows;
 bool Good=IsValid(System)&&System->GetOutermost()->GetName().StartsWith(EGAuthoringScope::Get(TEXT("FXsCharacters")));
 if(Good)for(const auto& Handle:System->GetEmitterHandles())
 {
  auto* Instance=Handle.GetInstance().Emitter.Get();auto* Data=Handle.GetEmitterData();
  TSharedRef<FJsonObject> Row=MakeShared<FJsonObject>();Row->SetStringField(TEXT("id"),Handle.GetId().ToString());
  Row->SetStringField(TEXT("name"),Handle.GetName().ToString());
  bool Private=Instance&&Instance->IsIn(System)&&Instance->GetOutermost()==System->GetOutermost()&&Data;
  Row->SetStringField(TEXT("emitter"),Instance?Instance->GetPathName():TEXT(""));
  TArray<TSharedPtr<FJsonValue>> Renderers;
  if(Data)
  {
   for(const auto* Renderer:Data->GetRenderers())
   {
    Private=Private&&Renderer&&Renderer->IsIn(System)&&Renderer->GetOutermost()==System->GetOutermost();
    Renderers.Add(MakeShared<FJsonValueString>(Renderer?Renderer->GetPathName():TEXT("")));
   }
   const auto* Graph=Data->GraphSource.Get();
   Private=Private&&Graph&&Graph->IsIn(System)&&Graph->GetOutermost()==System->GetOutermost();
   Row->SetStringField(TEXT("graph"),Graph?Graph->GetPathName():TEXT(""));
   const auto* GraphProperty=Graph?FindFProperty<FObjectPropertyBase>(Graph->GetClass(),TEXT("NodeGraph")):nullptr;
   const UObject* NodeGraph=GraphProperty?GraphProperty->GetObjectPropertyValue_InContainer(Graph):nullptr;
   Private=Private&&NodeGraph&&NodeGraph->IsIn(System)&&NodeGraph->GetOutermost()==System->GetOutermost();
   Row->SetStringField(TEXT("node_graph"),NodeGraph?NodeGraph->GetPathName():TEXT(""));
   if(const auto* Nodes=NodeGraph?FindFProperty<FArrayProperty>(NodeGraph->GetClass(),TEXT("Nodes")):nullptr)
   {
    const auto* Inner=CastField<FObjectPropertyBase>(Nodes->Inner);FScriptArrayHelper Array(Nodes,Nodes->ContainerPtrToValuePtr<void>(NodeGraph));
    Private=Private&&Inner;
    if(Inner)for(int32 I=0;I<Array.Num();++I)
    {const UObject* Node=Inner->GetObjectPropertyValue(Array.GetRawPtr(I));Private=Private&&Node&&Node->IsIn(System)&&Node->GetOutermost()==System->GetOutermost();}
   }
   else Private=false;
  }
  Row->SetArrayField(TEXT("renderers"),Renderers);Row->SetBoolField(TEXT("private"),Private);Good=Good&&Private;
  Rows.Add(MakeShared<FJsonValueObject>(Row));
 }
 Root->SetStringField(TEXT("status"),Good?TEXT("PASS"):TEXT("FAIL"));Root->SetArrayField(TEXT("emitters"),Rows);
 FString Result;auto Writer=TJsonWriterFactory<>::Create(&Result);FJsonSerializer::Serialize(Root,Writer);return Result;
}
bool FEGPresentationAuthoringService::GetPreviewView(FVector& Location, FRotator& Rotation) const
{
 if (!GEditor || !GEditor->GetActiveViewport()) return false;
 auto* Client = static_cast<FEditorViewportClient*>(GEditor->GetActiveViewport()->GetClient());
 if (!Client) return false;
 Location = Client->GetViewLocation();
 Rotation = Client->GetViewRotation();
 return true;
}
