#include "UI/EGInspectionSelection.h"

#include "Character/EGChessUnit.h"
#include "Components/EGHeroSkillComponent.h"
#include "Game/EGHeroRoster.h"
#include "UI/EGUnitInspectionView.h"
#include "UI/WidgetController/EGOverlayWidgetController.h"

void UEGInspectionSelection::SetController(UEGOverlayWidgetController* InController)
{
 Controller=InController;
}

void UEGInspectionSelection::BindUnit(AEGChessUnit* InUnit)
{
 if(Unit.Get()==InUnit)return;
 if(auto* Old=Unit.Get())
 {
  Old->OnAttributeChanged.RemoveDynamic(this,&ThisClass::AttributeChanged);
  if(auto* Skill=Old->GetHeroSkill())Skill->OnStatusChanged.RemoveDynamic(this,&ThisClass::StatusChanged);
  Old->OnDestroyed.RemoveDynamic(this,&ThisClass::ActorDestroyed);
 }
 Unit=InUnit;
 if(InUnit)
 {
  InUnit->OnAttributeChanged.AddUniqueDynamic(this,&ThisClass::AttributeChanged);
  if(auto* Skill=InUnit->GetHeroSkill())Skill->OnStatusChanged.AddUniqueDynamic(this,&ThisClass::StatusChanged);
  InUnit->OnDestroyed.AddUniqueDynamic(this,&ThisClass::ActorDestroyed);
 }
}

void UEGInspectionSelection::Clear()
{
 BindUnit(nullptr);
 if(Roster.IsValid())Roster->OnHeroChanged.RemoveDynamic(this,&ThisClass::HeroChanged);
 Roster.Reset();HeroId.Invalidate();
}

void UEGInspectionSelection::BeginDestroy()
{
 Clear();Controller.Reset();
 Super::BeginDestroy();
}

void UEGInspectionSelection::SelectUnit(AEGChessUnit* InUnit, UEGHeroRoster* CandidateRoster)
{
 if(!InUnit){Clear();OnChanged.Broadcast();return;}
 if(Unit.Get()==InUnit){OnChanged.Broadcast();return;}
 Clear();BindUnit(InUnit);
 FEGHeroInstance Hero;
 if(CandidateRoster&&CandidateRoster->GetHero(InUnit->GetInstanceId(),Hero))
 {
  Roster=CandidateRoster;HeroId=Hero.InstanceId;
  CandidateRoster->OnHeroChanged.AddUniqueDynamic(this,&ThisClass::HeroChanged);
 }
 OnChanged.Broadcast();
}

void UEGInspectionSelection::SelectHero(UEGHeroRoster* InRoster, FGuid InHero)
{
 if(Roster.Get()==InRoster&&HeroId==InHero){Rebind();return;}
 Clear();Roster=InRoster;HeroId=InHero;
 if(InRoster)InRoster->OnHeroChanged.AddUniqueDynamic(this,&ThisClass::HeroChanged);
 Rebind();
}

void UEGInspectionSelection::Rebind()
{
 if(Roster.IsValid())
 {
  FEGHeroInstance Hero;
  if(!Roster->GetHero(HeroId,Hero))
  {
   Clear();OnSelectionInvalidated.Broadcast();OnChanged.Broadcast();return;
  }
  BindUnit(Controller.IsValid()?Controller->FindInspectedCombatUnit(HeroId):nullptr);
 }
 OnChanged.Broadcast();
}

void UEGInspectionSelection::ActorDestroyed(AActor* Actor)
{
 (void)Actor;
 OnActorDestroyed.Broadcast();
 BindUnit(nullptr);
 if(Roster.IsValid())Rebind();
 else {Clear();OnSelectionInvalidated.Broadcast();OnChanged.Broadcast();}
}

void UEGInspectionSelection::AttributeChanged(FName Attribute,float OldValue,float NewValue)
{ (void)Attribute;(void)OldValue;(void)NewValue;OnChanged.Broadcast(); }
void UEGInspectionSelection::StatusChanged(){OnChanged.Broadcast();}
void UEGInspectionSelection::HeroChanged(FGuid ChangedHero)
{if(!ChangedHero.IsValid()||ChangedHero==HeroId)Rebind();}

FEGUnitInspectionView UEGInspectionSelection::CaptureView() const
{
 if(Controller.IsValid())return Controller->GetInspectionView(Unit.Get(),Roster.Get(),HeroId);
 return FEGUnitInspectionView::Capture(Unit.Get(),Roster.Get(),HeroId);
}
