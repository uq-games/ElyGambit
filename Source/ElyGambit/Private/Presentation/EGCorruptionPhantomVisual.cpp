#include "Presentation/EGCorruptionPhantomVisual.h"
#include "Character/EGChessUnit.h"
#include "Components/EGBattleContextComponent.h"
#include "Components/EGCorruptionCombatComponent.h"
#include "Components/EGGameAudioComponent.h"
#include "Components/AudioComponent.h"
#include "Components/EGHeroSkillComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Data/EGHeroDefinition.h"
#include "Data/EGHeroConfig.h"
#include "Presentation/EGCombatVisual.h"
#include "Presentation/EGCorruptionManifestation.h"
#include "Presentation/EGCombatAnimInstance.h"
#include "Presentation/EGBoardModelSizing.h"
#include "Presentation/EGSourceCharacterPreview.h"
#include "Presentation/EGMonsterSkillVisual.h"
#include "Skills/EGMonsterSkillBehavior.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Game/EGChessGameMode.h"
#include "Actor/EGBoard.h"
#include "Placement/EGDeploymentBoard.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Animation/AnimSequence.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
const FSoftObjectPath TracePath(TEXT("/Game/Assets/FXs/Characters/ElysiaCorruption/EliteBoss20261107/MimicImpact20261210/NS_CorruptionMimicTrace.NS_CorruptionMimicTrace"));
const FSoftObjectPath AreaPath(TEXT("/Game/Assets/FXs/Characters/ElysiaCorruption/EliteBoss20261107/MimicImpact20261210/NS_CorruptionMimicArea.NS_CorruptionMimicArea"));
const FSoftObjectPath VictimPath(TEXT("/Game/Assets/FXs/Characters/ElysiaCorruption/EliteBoss20261107/MimicImpact20261210/NS_CorruptionMimicVictim.NS_CorruptionMimicVictim"));
const FSoftObjectPath WardPath(TEXT("/Game/Assets/FXs/Characters/ElysiaCorruption/EliteBoss20261107/MimicImpact20261210/NS_CorruptionMimicWard.NS_CorruptionMimicWard"));
}

TArray<FSoftObjectPath> AEGCorruptionPhantomVisual::GetImpactPreloadPaths()
{
 return {TracePath, AreaPath, VictimPath, WardPath};
}

AEGCorruptionPhantomVisual::AEGCorruptionPhantomVisual()
{
 PrimaryActorTick.bCanEverTick=true;bReplicates=false;
 SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));SetActorEnableCollision(false);
 Body=CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("PhantomBody"));Body->SetupAttachment(GetRootComponent());
 Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);Body->SetGenerateOverlapEvents(false);
 Body->SetCanEverAffectNavigation(false);Body->SetCastShadow(false);
 static ConstructorHelpers::FObjectFinder<UMaterialInterface> Ghost(TEXT("/Game/Assets/FXs/Characters/ElysiaCorruption/EliteBoss20261107/Materials/M_CorruptionPhantom"));
 PhantomMaterial=Ghost.Object;
 static ConstructorHelpers::FObjectFinderOptional<USoundBase> ImpactSound(TEXT("/Game/Assets/FXs/UltraFXWarrior/Demo/Resource/Sounds/SoundWave/SW_impact_star.SW_impact_star"));
 static ConstructorHelpers::FObjectFinderOptional<USoundBase> ShieldSound(TEXT("/Game/Assets/FXs/UltraFXWarrior/Demo/Resource/Sounds/SoundCue/SC_Block.SC_Block"));
 MimicImpactSound=ImpactSound.Get();MimicShieldSound=ShieldSound.Get();
}
AEGCorruptionPhantomVisual* AEGCorruptionPhantomVisual::Spawn(AEGChessUnit* Boss,const UEGHeroDefinition* BaseDefinition,FVector Location,FRotator Facing,float WindupDuration,FGuid ActionId)
{
 if(!IsValid(Boss)||!IsValid(BaseDefinition)||!Boss->GetWorld()||Boss->GetNetMode()==NM_DedicatedServer||
    Location.ContainsNaN()||Facing.ContainsNaN()||!FMath::IsFinite(WindupDuration)||WindupDuration<=0.f||!ActionId.IsValid())return nullptr;
 auto* Context=Boss->GetHeroSkill()?Boss->GetHeroSkill()->Battle.Get():nullptr;
 auto* Component=Boss->FindComponentByClass<UEGCorruptionCombatComponent>();
 if(!IsValid(Context)||!Context->IsCombatRunning()||!IsValid(Component)||
    Component->GetBossCastKind()!=EEGCorruptionBossCast::Mimic||Component->GetBossCastActionId()!=ActionId)return nullptr;
 // Offset in the board's actual basis toward the player side, keeping the
 // cosmetic actor inside its footprint. This does not claim a combat cell.
 if(const auto* Mode=Boss->GetWorld()->GetAuthGameMode<AEGChessGameMode>())
  if(const auto* Board=Mode->GetBoard()?Mode->GetBoard()->LayoutSource.Get():nullptr)
  {
   const FTransform Basis=Board->GetActorTransform();
   FVector Local=Basis.InverseTransformPosition(Boss->GetActorLocation());
   const float HalfX=FMath::Max(0.f,Board->Columns*Board->CellWidth*.5f-Board->CellWidth*.2f);
   const float HalfY=FMath::Max(0.f,Board->Rows*Board->CellDepth*.5f-Board->CellDepth*.2f);
   Local.X=FMath::Clamp(Local.X+(Local.X>0.f?-1.f:1.f)*Board->CellWidth*.9f,-HalfX,HalfX);
   Local.Y=FMath::Clamp(Local.Y-Board->CellDepth*.25f,-HalfY,HalfY);
   const float OriginalZ=Boss->GetActorLocation().Z;
   Location=Basis.TransformPosition(Local);Location.Z=OriginalZ;
  }
 USkeletalMesh* Mesh=BaseDefinition->GetMesh().LoadSynchronous();if(!IsValid(Mesh))return nullptr;
 auto* Visual=Boss->GetWorld()->SpawnActor<AEGCorruptionPhantomVisual>(Location,Facing);if(!Visual)return nullptr;
 Visual->SetOwner(Boss);Visual->Source=Boss;Visual->Battle=Context;Visual->Round=Context->GetRoundId();
 Visual->Corruption=Component;Visual->CastAction=ActionId;
 Visual->CastDelegate=Component->OnBossCastEvent.AddUObject(Visual,&ThisClass::HandleBossCast);
 if(!Context->IsCombatRunning()||Context->GetRoundId()!=Visual->Round||
    Component->GetBossCastKind()!=EEGCorruptionBossCast::Mimic||Component->GetBossCastActionId()!=ActionId)
 {Visual->Destroy();return nullptr;}
 const float BoardScale=FEGBoardModelSizing::Resolve(BaseDefinition,Visual);
 Visual->Body->SetSkeletalMesh(Mesh);Visual->Body->SetRelativeScale3D(BaseDefinition->GetMeshScale()*BoardScale);
 Visual->Body->VisibilityBasedAnimTickOption=EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
 Visual->Body->bSuppressNotifyEventDispatch=true;
 Visual->Body->SetRelativeRotation(BaseDefinition->GetPresentationRotation());
 Visual->Body->SetRelativeLocation(FVector(0,0,-88.f+BaseDefinition->GetPresentationGroundOffset()*BoardScale));
 Visual->ManifestationScale=FEGCorruptionManifestation::Radius(*BaseDefinition)/100.f;
 if(Visual->PhantomMaterial)
 {
  Visual->PhantomMID=UMaterialInstanceDynamic::Create(Visual->PhantomMaterial,Visual);
  if(Visual->PhantomMID)
  {
   Visual->PhantomMID->SetVectorParameterValue(TEXT("Tint"),FLinearColor(1.f,.16f,1.7f,1.f));
   Visual->PhantomMID->SetScalarParameterValue(TEXT("Opacity"),.82f);
   Visual->PhantomMID->SetScalarParameterValue(TEXT("Glow"),2.1f);
   for(int32 Slot=0;Slot<Mesh->GetMaterials().Num();++Slot)Visual->Body->SetMaterial(Slot,Visual->PhantomMID);
  }
 }
 Visual->PlayManifestation(false);
 if(auto* Animation=BaseDefinition->GetSkillAnimation().LoadSynchronous())Visual->Body->PlayAnimation(Animation,false);
 // Use the existing authored source rig, which carries body, attachments,
 // weapons and their timing. Never bind or mutate the live player's body.
 if(const auto* Presentation=BaseDefinition->PresentationDefinition.Get())
 {
  UEGSourcePreviewDefinition* SourceDefinition=Presentation->SkillAssembly.LoadSynchronous();
  if(!SourceDefinition&&!Presentation->UltimateAssemblies.IsEmpty())SourceDefinition=Presentation->UltimateAssemblies[0].LoadSynchronous();
  if(!SourceDefinition&&!Presentation->AttackAssemblies.IsEmpty())SourceDefinition=Presentation->AttackAssemblies[0].LoadSynchronous();
  if(SourceDefinition&&!SourceDefinition->Motions.IsEmpty()&&SourceDefinition->Motions[0].Duration>0.f)
  {
   // Mimic borrows the selected hero's body and weapon motion, but the boss
   // resolves a simplified, separate effect. Never play the hero's original
   // damage-looking effect tracks on top of that authoritative result.
   // The duplicate is transient and leaves the shared source definition intact.
   auto* GhostDefinition=DuplicateObject<UEGSourcePreviewDefinition>(SourceDefinition,Visual);
   if(!GhostDefinition)
   {
    UE_LOG(LogTemp,Warning,TEXT("Corruption mimic could not copy the motion definition; using its notify-suppressed body fallback"));
    Visual->Tick(0.f);return Visual;
   }
   for(auto& Motion:GhostDefinition->Motions)Motion.Effects.Reset();
   const FTransform Transform(Facing+BaseDefinition->GetPresentationRotation(),
       Location+FVector(0,0,-88.f+BaseDefinition->GetPresentationGroundOffset()),BaseDefinition->GetMeshScale());
   auto* Rig=Boss->GetWorld()->SpawnActorDeferred<AEGCombatVisual>(AEGCombatVisual::StaticClass(),Transform,Visual,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
   if(Rig)
   {
    Rig->Definition=GhostDefinition;Rig->bAutoPlay=false;Rig->bLoop=false;
    Rig->FinishSpawning(Transform);Rig->SetActorTickEnabled(false);
    Rig->SetBoardModelScale(BoardScale,BaseDefinition->GetPresentationGroundOffset());Rig->SetSourceTime(0.f);
    // The authored body graph is a combat graph, not a cosmetic-part graph.
    // Bind our own body so source sampling reaches its sequence evaluator.
    Visual->Body->SetAnimInstanceClass(BaseDefinition->GetAnimationClass().LoadSynchronous());
    if(auto* Instance=Cast<UEGCombatAnimInstance>(Visual->Body->GetAnimInstance()))
    {
     Instance->Configure(BaseDefinition);Rig->BindBody(Visual->Body,true);
     Visual->Body->SetComponentTickEnabled(false);
    }
    Visual->Assembly=Rig;
    Visual->MotionDuration=GhostDefinition->Motions[0].Duration;
   }
  }
 }
 Visual->Tick(0.f);return Visual;
}
void AEGCorruptionPhantomVisual::HandleBossCast(EEGCorruptionBossCast Cast,EEGCorruptionBossCastEvent Event,FGuid Action,float Duration)
{
 if(Cast==EEGCorruptionBossCast::Mimic&&Action==CastAction&&Event==EEGCorruptionBossCastEvent::Cancelled)Destroy();
}
void AEGCorruptionPhantomVisual::PlayManifestation(bool bDissolve)
{
 UWorld* World=GetWorld();
 if(!World)return;
 auto* System=bDissolve?FEGCorruptionManifestation::LoadDissolveSystem():FEGCorruptionManifestation::LoadRevealSystem();
 const FVector Point=FEGCorruptionManifestation::GroundPoint(*World,GetActorLocation());
 SpawnFootprint(System,*GetRootComponent(),Point,ManifestationScale);
}
UNiagaraComponent* AEGCorruptionPhantomVisual::CreateCue(UNiagaraSystem* System,USceneComponent& Anchor,FVector Point)
{
 if(!IsValid(System)||!GetWorld()||GetNetMode()==NM_DedicatedServer||Point.ContainsNaN())return nullptr;
 auto* Accent=NewObject<UNiagaraComponent>(this,NAME_None,RF_Transient|RF_DuplicateTransient|RF_TextExportTransient);
 AddInstanceComponent(Accent);
 Accent->SetupAttachment(&Anchor);
 Accent->SetRelativeLocation(Anchor.GetComponentTransform().InverseTransformPosition(Point));
 Accent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
 Accent->SetAsset(System);
 Accent->SetAutoActivate(false);
 Accent->SetAutoDestroy(false);
 Accent->RegisterComponent();
 PhantomAccents.Add(Accent);
 return Accent;
}
void AEGCorruptionPhantomVisual::SpawnFootprint(UNiagaraSystem* System,USceneComponent& Anchor,FVector Point,float Scale)
{
 if(!FMath::IsFinite(Scale)||Scale<=0.f)return;
 if(auto* Accent=CreateCue(System,Anchor,Point))
 {
  Accent->SetWorldScale3D(FVector::OneVector);
  Accent->SetVariableFloat(TEXT("User.BoardScale"),Scale);
  Accent->Activate(true);
 }
}
void AEGCorruptionPhantomVisual::SpawnTrace(FVector TargetLocation)
{
 const FVector Start=GetActorLocation()+FVector(0,0,76.f);
 const FVector Delta=TargetLocation-Start;
 if(Delta.SizeSquared()<=FMath::Square(10.f))return;
 if(auto* Trace=CreateCue(TSoftObjectPtr<UNiagaraSystem>(TracePath).LoadSynchronous(),*GetRootComponent(),Start))
 {
  // The beam module rotates its relative endpoint through the component basis.
  Trace->SetWorldRotation(FRotator::ZeroRotator);
  Trace->SetVariableVec3(TEXT("User.TraceOffset"),Delta);
  Trace->Activate(true);
 }
}
void AEGCorruptionPhantomVisual::NotifyCast(FVector TargetLocation,float Radius,EEGCorruptionMimicCue Cue,
 bool bShieldApplied,TConstArrayView<FVector> HitPoints)
{
 if(CastAge>=0.f||TargetLocation.ContainsNaN()||!FMath::IsFinite(Radius)||Radius<0.f||!Source.IsValid()||!Battle.IsValid()||!Battle->IsCombatRunning()||Battle->GetRoundId()!=Round||
    !Corruption.IsValid()||Corruption->GetBossCastKind()!=EEGCorruptionBossCast::Mimic||Corruption->GetBossCastActionId()!=CastAction)return;
 CastAge=0.f;
 if(Cue==EEGCorruptionMimicCue::SelfShield&&!bShieldApplied)return;
 // NotifyCast is accepted only once for this Round/Action. The short local
 // voice is owned by this visual and stopped on cancellation or teardown.
 USoundBase* Sound=Cue==EEGCorruptionMimicCue::SelfShield?MimicShieldSound.Get():MimicImpactSound.Get();
 if(IsValid(Sound))
 {
  const auto* Settings=UEGGameAudioComponent::FindFor(this);const float Volume=Settings?Settings->GetUISoundVolume():1.f;
  const FVector SoundPoint=Cue==EEGCorruptionMimicCue::AllTargets?GetActorLocation():TargetLocation;
  CastAudio=UGameplayStatics::SpawnSoundAtLocation(this,Sound,SoundPoint,FRotator::ZeroRotator,.16f*Volume);
 }
 switch(Cue)
 {
 case EEGCorruptionMimicCue::SelfShield:
 {
  auto* Ward=TSoftObjectPtr<UNiagaraSystem>(WardPath).LoadSynchronous();
  AEGMonsterEffectCueVisual::Spawn(Source.Get(),Source.Get(),Battle.Get(),Round,EEGMonsterEffectCue::Shield,Ward);
  break;
 }
 case EEGCorruptionMimicCue::AllTargets:
 {
  auto* Burst=TSoftObjectPtr<UNiagaraSystem>(VictimPath).LoadSynchronous();
  for(const FVector& Point:HitPoints)
   SpawnFootprint(Burst,*GetRootComponent(),FEGCorruptionManifestation::GroundPoint(*GetWorld(),Point),1.f);
  break;
 }
 case EEGCorruptionMimicCue::Area:
  if(Radius>0.f)
  {
   SpawnTrace(TargetLocation);
   auto* Area=TSoftObjectPtr<UNiagaraSystem>(AreaPath).LoadSynchronous();
   SpawnFootprint(Area,*GetRootComponent(),FEGCorruptionManifestation::GroundPoint(*GetWorld(),TargetLocation),Radius/100.f);
  }
  break;
 }
}
void AEGCorruptionPhantomVisual::Tick(float DeltaSeconds)
{
 Super::Tick(DeltaSeconds);
 if(!Source.IsValid()||!Battle.IsValid()||!Battle->IsBattleActive()||Battle->GetRoundId()!=Round||
    !IEGCombatant::Execute_IsAlive(Source.Get())){Destroy();return;}
 const bool bRunning=Battle->IsCombatRunning();
 if(CastAudio.IsValid())CastAudio->SetPaused(!bRunning);
 for(const auto& Accent:PhantomAccents)if(IsValid(Accent)&&Accent->IsPaused()==bRunning)Accent->SetPaused(!bRunning);
 if(!bRunning)return;
 auto* Component=Corruption.Get();
 if(!Component||(CastAge<0.f&&(Component->GetBossCastKind()!=EEGCorruptionBossCast::Mimic||Component->GetBossCastActionId()!=CastAction))){Destroy();return;}
 Age+=FMath::Max(0.f,DeltaSeconds);
 if(CastAge>=0.f)CastAge+=FMath::Max(0.f,DeltaSeconds);
 constexpr float DissolveDuration=.85f;
 if(CastAge>=DissolveDuration){Destroy();return;}
 if(!bDissolveAccentStarted&&CastAge>=.55f)
 {bDissolveAccentStarted=true;PlayManifestation(true);}
 // Both source assemblies and the fallback body share the same reveal and fade.
 const float Reveal=FMath::Clamp(Age/.16f,0.f,1.f);
 const float Fade=CastAge<0.f?1.f:FMath::Clamp((DissolveDuration-CastAge)/.25f,0.f,1.f);
 if(PhantomMID){PhantomMID->SetScalarParameterValue(TEXT("Opacity"),.82f*Reveal*Fade);PhantomMID->SetScalarParameterValue(TEXT("Glow"),2.1f+Reveal*Fade*.4f);}
 if(IsValid(Assembly))
 {
  // Finish the authored follow-through after the authoritative hit rather
  // than jumping straight to a static terminal pose. This never delays damage.
  const float Progress=CastAge>=0.f?.7f+.3f*FMath::Clamp(CastAge/.65f,0.f,1.f):.7f*Component->GetBossCastProgress();
  const float Sample=FMath::Clamp(Progress,0.f,1.f)*MotionDuration;
  Assembly->SetSourceTime(Sample);
  if(Assembly->BodyMesh==Body)
  {
   Body->TickAnimation(FMath::Clamp(DeltaSeconds,0.f,.1f),false);
   Body->RefreshBoneTransforms();Body->UpdateBounds();
   Body->MarkRenderTransformDirty();Body->MarkRenderDynamicDataDirty();
   Assembly->SetSourceTime(Sample);
  }
  // The source rig can change meshes/material bindings while seeking. Apply
  // the ghost appearance afterwards to every generated body and weapon part.
  if(PhantomMID)
  {
   TArray<USkeletalMeshComponent*> Parts;Assembly->GetComponents<USkeletalMeshComponent>(Parts);
   for(auto* Part:Parts)if(IsValid(Part))
    for(int32 Slot=0;Slot<Part->GetNumMaterials();++Slot)Part->SetMaterial(Slot,PhantomMID);
  }
 }
}
void AEGCorruptionPhantomVisual::EndPlay(const EEndPlayReason::Type Reason)
{
 if(Corruption.IsValid())Corruption->OnBossCastEvent.Remove(CastDelegate);
 if(CastAudio.IsValid())CastAudio->Stop();CastAudio.Reset();
 CastDelegate.Reset();
 for(const auto& Accent:PhantomAccents)if(IsValid(Accent)){Accent->DeactivateImmediate();Accent->DestroyComponent();}
 PhantomAccents.Reset();
 if(IsValid(Assembly))Assembly->Destroy();
 Assembly=nullptr;
 FEGBoardModelSizing::Forget(this);
 Source.Reset();Battle.Reset();Corruption.Reset();CastAction.Invalidate();Round.Invalidate();Super::EndPlay(Reason);
}
