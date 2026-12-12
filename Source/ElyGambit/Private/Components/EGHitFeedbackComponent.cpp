#include "Components/EGHitFeedbackComponent.h"
#include "Character/EGChessUnit.h"
#include "Character/EGVillVEmplacement.h"
#include "Data/EGHeroDefinition.h"
#include "Data/EGMonsterAttackDefinition.h"
#include "Components/EGHeroSkillComponent.h"
#include "Components/EGCombatComponent.h"
#include "Components/EGBattleContextComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Camera/PlayerCameraManager.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
constexpr int32 FeedbackSlots=4;
constexpr float ShieldContactLifetime=.36f;
constexpr float ShieldBreakLifetime=.45f;
const FSoftObjectPath ShieldContactPath(TEXT("/Game/Assets/FXs/Shared/BoardPolish20261109/ShieldImpact20261210/NS_PersonalShieldImpact.NS_PersonalShieldImpact"));
const FSoftObjectPath ShieldBreakPath(TEXT("/Game/Assets/FXs/Shared/BoardPolish20261109/ShieldImpact20261210/NS_PersonalShieldBreak.NS_PersonalShieldBreak"));
}

UEGHitFeedbackComponent::UEGHitFeedbackComponent()
{PrimaryComponentTick.bCanEverTick=true;PrimaryComponentTick.bStartWithTickEnabled=false;}
TArray<FSoftObjectPath> UEGHitFeedbackComponent::GetShieldPreloadPaths()
{return {ShieldContactPath,ShieldBreakPath};}
void UEGHitFeedbackComponent::BeginPlay()
{
 Super::BeginPlay();Unit=Cast<AEGChessUnit>(GetOwner());
 if(Unit.IsValid()){Unit->OnCombatResolved.AddUniqueDynamic(this,&ThisClass::OnResolved);Unit->OnCombatStateChanged.AddUniqueDynamic(this,&ThisClass::OnState);}
}
void UEGHitFeedbackComponent::EndPlay(const EEndPlayReason::Type Reason)
{
 if(Unit.IsValid()){Unit->OnCombatResolved.RemoveDynamic(this,&ThisClass::OnResolved);Unit->OnCombatStateChanged.RemoveDynamic(this,&ThisClass::OnState);}
 ClearFeedback();
 for(const auto& Part:Parts)if(IsValid(Part))Part->DestroyComponent();
 for(const auto& Part:ShieldParts)if(IsValid(Part))Part->DestroyComponent();
 Parts.Reset();Materials.Reset();ShieldParts.Reset();Data=nullptr;Unit.Reset();Super::EndPlay(Reason);
}
bool UEGHitFeedbackComponent::BuildPool()
{
 if(!Unit.IsValid()||Profile.IsNull())return false;
 // These characters and Vill-V's devices do not show incoming-hit visuals.
 if(Unit->IsA<AEGVillVEmplacement>())return false;
 if(const auto* Definition=Unit->GetDefinition();Definition&&(Definition->HeroKind==EEGHeroKind::Hua||Definition->HeroKind==EEGHeroKind::Sakura||Definition->HeroKind==EEGHeroKind::VillV))return false;
 if(!Data)Data=Profile.LoadSynchronous();
 if(!Data||Data->Layers.IsEmpty()||Data->Layers.Num()>4||!FMath::IsFinite(Data->Duration)||Data->Duration<=0)return false;
 if(!Parts.IsEmpty())return true;
 auto* Plane=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Plane"));if(!Plane)return false;
 TArray<TStrongObjectPtr<UMaterialInterface>,TInlineAllocator<4>> Layers;
 for(const auto& Layer:Data->Layers)
 {
  auto* Material=Layer.LoadSynchronous();
  if(!Material)return false;
  Layers.Emplace(Material);
 }
 Ages.Init(-1.f,FeedbackSlots);Points.Init(FVector::ZeroVector,FeedbackSlots);Directions.Init(FVector::ForwardVector,FeedbackSlots);Variants.Init(0,FeedbackSlots);
 ImpactScales.Init(1.f,FeedbackSlots);ImpactDurations.Init(Data->Duration,FeedbackSlots);ImpactTints.Init(Data->Tint,FeedbackSlots);
 ShieldParts.Init(nullptr,FeedbackSlots);ShieldDurations.Init(0.f,FeedbackSlots);
 for(int32 Pool=0;Pool<FeedbackSlots;++Pool)for(const auto& Layer:Layers)
 {
  auto* Part=NewObject<UStaticMeshComponent>(GetOwner());GetOwner()->AddInstanceComponent(Part);
  Part->SetStaticMesh(Plane);Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);Part->SetCastShadow(false);
  Part->SetMaterial(0,Layer.Get());Part->SetVisibility(false);Part->RegisterComponent();
  Part->AttachToComponent(GetOwner()->GetRootComponent(),FAttachmentTransformRules::KeepWorldTransform);
  Part->SetAbsolute(true,true,true);Parts.Add(Part);Materials.Add(Part->CreateDynamicMaterialInstance(0));
 }
 return true;
}
bool UEGHitFeedbackComponent::PlayShieldEffect(int32 Slot,FVector Point,float Scale,const FEGCombatResolution& Receipt)
{
 const auto& Path=Receipt.bPersonalShieldDepleted?ShieldBreakPath:ShieldContactPath;
 auto* System=TSoftObjectPtr<UNiagaraSystem>(Path).LoadSynchronous();
 auto* Target=Unit.Get();
 if(!IsValid(System)||!Target||!Target->GetRootComponent())return false;
 auto* Particle=ShieldParts[Slot].Get();
 if(!IsValid(Particle))
 {
  Particle=NewObject<UNiagaraComponent>(Target,NAME_None,RF_Transient);
  Target->AddInstanceComponent(Particle);
  Particle->SetupAttachment(Target->GetRootComponent());
  Particle->SetAbsolute(true,true,true);
  Particle->SetAutoActivate(false);
  Particle->SetAutoDestroy(false);
  Particle->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  Particle->RegisterComponent();
  ShieldParts[Slot]=Particle;
 }
 if(Particle->GetAsset()!=System)Particle->SetAsset(System);
 Particle->SetWorldLocation(Point);
 Particle->SetVariableFloat(TEXT("User.BoardScale"),Scale);
 if(Receipt.bPersonalShieldDepleted)
  Particle->SetVariableInt(TEXT("User.BreakthroughCount"),Receipt.HealthDelta<0.f?1:0);
 Particle->SetPaused(false);
 Particle->Activate(true);
 return true;
}
void UEGHitFeedbackComponent::OnResolved(const FEGCombatResolution& Receipt)
{
 const bool bHealthHit=Receipt.HealthDelta<0.f;
 const bool bShieldHit=Receipt.ShieldAbsorbed>Receipt.PhaseShieldAbsorbed;
 if(!Unit.IsValid()||!GetWorld()||GetWorld()->GetNetMode()==NM_DedicatedServer||Receipt.TargetId!=Unit->GetInstanceId()||
    Receipt.bHealing||(!bHealthHit&&!bShieldHit))return;
 const AEGChessUnit* Attacker=nullptr;
 if(const auto* Battle=Unit->GetHeroSkill()->Battle.Get())for(const auto* Source:Battle->Units())
  if(IsValid(Source)&&Source->GetInstanceId()==Receipt.SourceId){Attacker=Source;break;}
 const auto* AttackerDefinition=Attacker?Attacker->GetDefinition():nullptr;
 if(AttackerDefinition&&AttackerDefinition->HeroKind==EEGHeroKind::VillV)return;
 if(!BuildPool())return;
 // Do not deduplicate by ActionId: a single combo action can have two real hits.
 const int32 Slot=Cursor;
 Cursor=(Cursor+1)%FeedbackSlots;
 Ages[Slot]=0;
 ShieldDurations[Slot]=0.f;
 if(auto* OldShield=ShieldParts[Slot].Get();IsValid(OldShield)&&OldShield->IsActive())OldShield->DeactivateImmediate();
 ImpactScales[Slot]=1.f;ImpactDurations[Slot]=Data->Duration;ImpactTints[Slot]=Data->Tint;
 const float Height=Unit->GetDefinition()?Unit->GetDefinition()->GetPresentationHeight():160.f;
 FVector Incoming=Unit->GetActorForwardVector();int32 Variant=0;
 if(Attacker)
  Incoming=(Unit->GetActorLocation()-Attacker->GetActorLocation()).GetSafeNormal2D();
 if(AttackerDefinition&&(AttackerDefinition->HeroKind==EEGHeroKind::Elysia||AttackerDefinition->HeroKind==EEGHeroKind::ElysiaHerrscher))
 {
  // Keep the sharper Elysia body contact driven by this receipt.
  ImpactScales[Slot]=1.4f;ImpactDurations[Slot]=FMath::Min(Data->Duration,.18f);
  ImpactTints[Slot]=FLinearColor(1.6f,.85f,1.35f,1.f);
 }
 if(AttackerDefinition&&(AttackerDefinition->HeroKind==EEGHeroKind::Can||
    (AttackerDefinition->MonsterAttack&&AttackerDefinition->MonsterAttack->AttackType==EEGMonsterAttackType::Melee)))Variant=1;
 if(Incoming.IsNearlyZero())Incoming=FVector::ForwardVector;
 const FVector Torso=Unit->GetActorLocation()+FVector(0,0,FMath::Max(60.f,Height*.48f)-Unit->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
 auto* Camera=UGameplayStatics::GetPlayerCameraManager(this,0);
 const FVector View=Camera?(Camera->GetCameraLocation()-Torso).GetSafeNormal():FVector(0,-.7f,.7f).GetSafeNormal();
 const float BodyRadius=UEGCombatComponent::BodyRadius(Unit.Get());
 if(bShieldHit)
 {
  if(PlayShieldEffect(Slot,Torso+View*FMath::Max(55.f,BodyRadius),FMath::Clamp(Height/160.f,.78f,1.35f),Receipt))
  {
   ShieldDurations[Slot]=Receipt.bPersonalShieldDepleted?ShieldBreakLifetime:ShieldContactLifetime;
   if(!bHealthHit)ImpactDurations[Slot]=0.f;
  }
 }
 // Surface-biased contact, also lifted towards the view so it is not buried inside the mesh.
 Points[Slot]=Data->bAnimatedAtlas?Torso+(View-Incoming)*BodyRadius*.55f:Torso;
 Directions[Slot]=Incoming;Variants[Slot]=FMath::Min(Variant,Data->Layers.Num()-1);
 LastImpactPoint=Points[Slot];LastVariant=Variants[Slot];
 ++PlayedCount;SetComponentTickEnabled(true);TickComponent(0,LEVELTICK_All,nullptr);
}
void UEGHitFeedbackComponent::OnState(EEGUnitState State)
{if(State==EEGUnitState::Idle)ClearFeedback();}
void UEGHitFeedbackComponent::ClearFeedback()
{
 for(const auto& Part:Parts)if(IsValid(Part))Part->SetVisibility(false);
 for(const auto& Part:ShieldParts)if(IsValid(Part)&&Part->IsActive())Part->DeactivateImmediate();
 for(float& Age:Ages)Age=-1;
 SetComponentTickEnabled(false);
}
int32 UEGHitFeedbackComponent::GetActiveBurstCount() const
{int32 Count=0;for(float Age:Ages)if(Age>=0)++Count;return Count;}
int32 UEGHitFeedbackComponent::GetVisiblePartCount() const
{int32 Count=0;for(const auto& Part:Parts)if(IsValid(Part)&&Part->IsVisible())++Count;return Count;}
void UEGHitFeedbackComponent::TickComponent(float Delta,ELevelTick Tick,FActorComponentTickFunction* Function)
{
 Super::TickComponent(Delta,Tick,Function);if(!Data||!Unit.IsValid()){ClearFeedback();return;}
 const auto* Battle=Unit->GetHeroSkill()->Battle.Get();
 const bool bPaused=Battle&&Battle->IsBattleActive()&&!Battle->IsCombatRunning();
 if(bPaused)Delta=0.f;
 const float Height=Unit->GetDefinition()?Unit->GetDefinition()->GetPresentationHeight():160.f;
 const float Diameter=FMath::Clamp(Height*Data->SizeInBodyHeights,35.f,190.f);
 auto* Camera=UGameplayStatics::GetPlayerCameraManager(this,0);
 for(int32 Slot=0;Slot<Ages.Num();++Slot)
 {
  if(Ages[Slot]>=0)
  {
   Ages[Slot]+=Delta;
   if(Ages[Slot]>=FMath::Max(ImpactDurations[Slot],ShieldDurations[Slot]))Ages[Slot]=-1;
  }
  if(auto* Shield=ShieldParts[Slot].Get();IsValid(Shield)&&Shield->IsActive())
  {
   if(Ages[Slot]<0.f||Ages[Slot]>=ShieldDurations[Slot])Shield->DeactivateImmediate();
   else if(Shield->IsPaused()!=bPaused)Shield->SetPaused(bPaused);
  }
  const bool bBodyHitActive=Ages[Slot]>=0.f&&Ages[Slot]<ImpactDurations[Slot];
  for(int32 Layer=0;Layer<Data->Layers.Num();++Layer)
  {
   const int32 I=Slot*Data->Layers.Num()+Layer;const bool Active=bBodyHitActive&&(!Data->bAnimatedAtlas||Layer==Variants[Slot]);
   Parts[I]->SetVisibility(Active);if(!Active)continue;
   const float T=Ages[Slot]/ImpactDurations[Slot];
   const FVector Normal=Camera?(Camera->GetCameraLocation()-Points[Slot]).GetSafeNormal():FVector(0,-.7f,.7f).GetSafeNormal();
   const FQuat Facing=FRotationMatrix::MakeFromZ(Normal).ToQuat();
   const FVector Right=Facing.GetAxisX(),Up=Facing.GetAxisY();
   const float DirectionAngle=FMath::Atan2(FVector::DotProduct(Directions[Slot],Up),FVector::DotProduct(Directions[Slot],Right));
   const FQuat Roll(Normal,Data->bAnimatedAtlas?DirectionAngle+FMath::DegreesToRadians((Slot%2==0?1.f:-1.f)*12.f):FMath::DegreesToRadians(Layer==1?45.f+(Slot%2)*60.f:0.f));
   // Source flipbooks own the expansion and breakup. Do not scale that motion twice.
   const float Scale=Diameter/100.f*ImpactScales[Slot]*(Data->bAnimatedAtlas?(Layer==1?1.08f:1.f):(Layer==2?.45f+T:.8f+.35f*T));
   Parts[I]->SetWorldTransform(FTransform(Roll*Facing,Points[Slot]+Normal*Layer*.5f,FVector(Scale)));
   if(Materials[I])
   {
    Materials[I]->SetVectorParameterValue(TEXT("Tint"),ImpactTints[Slot]);
    Materials[I]->SetScalarParameterValue(TEXT("FrameProgress"),T);
    Materials[I]->SetScalarParameterValue(TEXT("Opacity"),Data->bAnimatedAtlas?1.f-FMath::SmoothStep(.75f,1.f,T):FMath::Square(1-T));
   }
  }
 }
 if(GetActiveBurstCount()==0)SetComponentTickEnabled(false);
}
