#include "Presentation/EGAvatarRig.h"

#include "AbilitySystemComponent.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Curves/CurveFloat.h"
#include "EGHeroDataAsset.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Presentation/EGCombatAnimInstance.h"

namespace
{
void ConfigureSurface(USkeletalMeshComponent& Mesh)
{
    Mesh.SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh.SetGenerateOverlapEvents(false);
    Mesh.SetCanEverAffectNavigation(false);
    Mesh.VisibilityBasedAnimTickOption=EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    Mesh.bEnableUpdateRateOptimizations=false;
}

bool Shown(UCurveFloat* Curve,float Local) {return !Curve || Curve->GetFloatValue(Local)>.5f;}
}

bool FEGAvatarRig::Bind(USkeletalMeshComponent& InBody,const UEGHeroDataAsset& Definition,UActorComponent* Follow)
{
    Release();
    const auto& Profile=Definition.PresentationProfile;
    auto* Mesh=Profile.Mesh.Get();
    auto* Class=Profile.AnimationClass.Get();
    if (!Mesh || !Class || !Class->IsChildOf(UEGCombatAnimInstance::StaticClass())) return false;
    ConfigureSurface(InBody);
    if (InBody.GetSkeletalMeshAsset()!=Mesh)
    {
        InBody.SetAnimInstanceClass(nullptr);
        InBody.SetSkeletalMesh(Mesh,true);
    }
    InBody.SetAnimInstanceClass(Class);
    auto* Graph=Cast<UEGCombatAnimInstance>(InBody.GetAnimInstance());
    if (!Graph) return false;
    Graph->Configure(Definition);
    for (FName Bone:Profile.HiddenPresentationBones)
        if (InBody.GetBoneIndex(Bone)!=INDEX_NONE) InBody.HideBoneByName(Bone,EPhysBodyOp::PBO_None);
    Main.Surface=&InBody;
    Prerequisite=Follow;
    return true;
}

void FEGAvatarRig::Clear(FLayer& Layer)
{
    if (!Layer.Previous) return;
    Layer.Previous=nullptr;
    if (auto* Mesh=Layer.Surface.Get())
    {
        Mesh->EmptyOverrideMaterials();
        if (auto* Asset=Mesh->GetSkeletalMeshAsset())
            for (int32 Lod=0;Lod<Asset->GetLODNum();++Lod) Mesh->ShowAllMaterialSections(Lod);
    }
}

void FEGAvatarRig::Release()
{
    Clear(Main);
    if (auto* Mesh=Main.Surface.Get()) Mesh->SetVisibility(true);
    Main={};
    for (auto& Pair:Parts)
        if (auto* Component=Pair.Value.Surface.Get())
        {
            Component->SetLeaderPoseComponent(nullptr);
            Component->DestroyComponent();
        }
    Parts.Reset();
    Prerequisite.Reset();
}

const FEGAvatarMotion* FEGAvatarRig::Find(const FEGUnitPresentationProfile& Rig,EEGAvatarPose Pose,UAnimMontage* Action,
    const UAbilitySystemComponent* Abilities)
{
    const FEGAvatarMotion* Common=nullptr;
    for (const auto& Motion:Rig.Motions)
    {
        if (Motion.Pose!=Pose || (Pose==EEGAvatarPose::Action && (!Action || Motion.Action.Get()!=Action))) continue;
        if (!Motion.RequiredState.IsValid()) Common=&Motion;
        else if (Abilities && Abilities->HasMatchingGameplayTag(Motion.RequiredState)) return &Motion;
    }
    return Common;
}

USkeletalMeshComponent* FEGAvatarRig::Resolve(FLayer& Layer,const FEGPartTrack& Track)
{
    if (Track.Driver==EEGPartDriver::Main) return Main.Surface.Get();
    auto* Root=Main.Surface.Get();
    auto* Asset=Track.Mesh.Get();
    if (!Root || !Asset || !Root->GetOwner()) return nullptr;
    auto* Component=Layer.Surface.Get();
    if (!Component)
    {
        auto* Owner=Root->GetOwner();
        Component=NewObject<USkeletalMeshComponent>(Owner,NAME_None,RF_Transient);
        Owner->AddInstanceComponent(Component);
        ConfigureSurface(*Component);
        Component->SetupAttachment(Root,Track.Socket);
        if (Track.Driver==EEGPartDriver::Socket) Component->SetAbsolute(false,false,true);
        Component->SetVisibility(false);
        Component->SetSkeletalMeshAsset(Asset);
        Component->SetRelativeTransform(Track.Offset);
        Component->AddTickPrerequisiteComponent(Root);
        if (Prerequisite.IsValid()) Component->AddTickPrerequisiteComponent(Prerequisite.Get());
        Component->RegisterComponent();
        Layer.Surface=Component;
    }
    if (Layer.Previous!=&Track)
    {
        Clear(Layer);
        Component->SetLeaderPoseComponent(nullptr);
        if (Component->GetSkeletalMeshAsset()!=Asset)
        {
            Component->SetAnimInstanceClass(nullptr);
            Component->SetSkeletalMesh(Asset,true);
        }
        if (Component->GetAttachSocketName()!=Track.Socket)
            Component->AttachToComponent(Root,FAttachmentTransformRules::SnapToTargetIncludingScale,Track.Socket);
        // A socket contributes translation and rotation. Its imported bone scale can contain
        // the centimetre conversion a second time. Size the part in the body component's space.
        const bool bSocket=Track.Driver==EEGPartDriver::Socket;
        Component->SetAbsolute(false,false,bSocket);
        FTransform Relative=Track.Offset;
        if (bSocket) Relative.SetScale3D(Track.Offset.GetScale3D()*Root->GetComponentScale());
        Component->SetRelativeTransform(Relative);
        Component->SetAnimInstanceClass(Track.AnimClass.Get());
        if (Track.Driver==EEGPartDriver::Follower) Component->SetLeaderPoseComponent(Root);
    }
    return Component;
}

void FEGAvatarRig::Sample(FLayer& Layer,const FEGPartTrack& Track,float Local,bool bVisible)
{
    auto* Mesh=Resolve(Layer,Track);
    if (!Mesh) return;
    if (Layer.Previous!=&Track)
    {
        Clear(Layer);
        Layer.Previous=&Track;
        for (const auto& Slot:Track.Materials)
            if (Slot.Material.IsValid() && Slot.Slot>=0 && Slot.Slot<Mesh->GetNumMaterials())
                Mesh->SetMaterial(Slot.Slot,Slot.Material.Get());
        if (!Track.Scalars.IsEmpty())
            for (int32 I=0;I<Mesh->GetNumMaterials();++I) Mesh->CreateDynamicMaterialInstance(I);
    }
    Layer.Frame=Counter;
    const bool bShow=bVisible && Track.bVisible && Shown(Track.Visibility.Get(),Local);
    Mesh->SetVisibility(bShow);
    if (&Layer!=&Main) Mesh->SetComponentTickEnabled(bShow && Track.Driver==EEGPartDriver::Graph);
    if (!bShow) return;
    if (auto* Anim=Cast<UEGCombatPartAnimInstance>(Mesh->GetAnimInstance()))
    {
        auto* Clip=Track.Sequence.Get();
        Anim->SamplePart(Clip,Clip?FMath::Min(Local,Clip->GetPlayLength()):0.f);
    }
    for (const auto& Slot:Track.Materials)
    {
        if (!Slot.Visibility.IsValid() || Slot.Slot<0 || Slot.Slot>=Mesh->GetNumMaterials()) continue;
        const bool bSlot=Shown(Slot.Visibility.Get(),Local);
        for (int32 Lod=0;Lod<Mesh->GetSkeletalMeshAsset()->GetLODNum();++Lod)
            if (Mesh->IsMaterialSectionShown(Slot.Slot,Lod)!=bSlot)
                Mesh->ShowMaterialSection(Slot.Slot,Slot.Slot,bSlot,Lod);
    }
    for (const auto& Value:Track.Scalars)
        if (auto* Curve=Value.Value.Get())
            for (int32 I=0;I<Mesh->GetNumMaterials();++I)
                if (auto* MID=Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(I)))
                    MID->SetScalarParameterValue(Value.Key,Curve->GetFloatValue(Local));
}

void FEGAvatarRig::Evaluate(const FEGAvatarMotion* Motion,float Time,bool bVisible)
{
    auto* Mesh=Main.Surface.Get();
    if (!Mesh) return;
    ++Counter;
    if (Motion)
    {
        for (const auto& Track:Motion->Tracks)
        {
            if (Time<Track.Start) continue;
            float Local=Time-Track.Start;
            if (Track.Duration>0.f)
            {
                if (Track.bLoop) Local=FMath::Fmod(Local,Track.Duration);
                else if (Local>Track.Duration)
                {
                    // A compound montage may have several non-overlapping intervals for a single part.
                    if (Motion->Tracks.ContainsByPredicate([&](const auto& Later)
                        {return Later.Part==Track.Part && Later.Start>Track.Start && Time>=Later.Start;})) continue;
                    Local=Track.Duration;
                }
            }
            auto& Layer=Track.Driver==EEGPartDriver::Main?Main:Parts.FindOrAdd(Track.Part);
            Sample(Layer,Track,Local,bVisible);
        }
    }
    if (Main.Frame!=Counter)
    {
        Clear(Main);
        Mesh->SetVisibility(bVisible);
    }
    for (auto& Pair:Parts) if (Pair.Value.Frame!=Counter)
        if (auto* Part=Pair.Value.Surface.Get();Part && Part->IsVisible())
        {
            Part->SetVisibility(false);
            Part->SetComponentTickEnabled(false);
        }
}

int32 FEGAvatarRig::NumVisibleParts() const
{
    int32 Count=0;
    for (const auto& Pair:Parts) if (Pair.Value.Surface.IsValid() && Pair.Value.Surface->IsVisible()) ++Count;
    return Count;
}
