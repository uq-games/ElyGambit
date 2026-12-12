#pragma once
#include "CoreMinimal.h"
#include "Skills/EGElysiaHerrscherSkillBehavior.h"
#include "Components/EGHeroSkillComponent.h"
#include "Components/EGBattleContextComponent.h"
#include "Character/EGChessUnit.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/EGAttributeSet.h"
#include "EGActionReentrancyProbe.generated.h"

/** The production human behavior with observable end calls and an injected opening failure. */
UCLASS(Transient,NotBlueprintable)
class UEGActionReentrancyHumanBehavior : public UEGElysiaHerrscherSkillBehavior
{
 GENERATED_BODY()
public:
 inline static bool bDestroyDuringBattleConfigure=false;
 int32 Ended=0;
 virtual void ActionEnded(bool bCompleted) override {++Ended;Super::ActionEnded(bCompleted);}
 virtual void OnBattleConfigured() override
 {
  Super::OnBattleConfigured();
  if(bDestroyDuringBattleConfigure&&Battle.IsValid()&&Battle->IsBattleActive()&&Unit.IsValid())Unit->Destroy();
 }
};

/** Injects a synchronous lifecycle change into an otherwise normal spawn. */
UCLASS(Transient,NotBlueprintable)
class UEGSpawnTransactionProbeBehavior : public UEGHeroSkillBehavior
{
 GENERATED_BODY()
public:
 // 1: destroy source, 2: stop/start round, 3: destroy spawned unit.
 inline static int32 Injection=0;
 inline static bool bDuringBattleConfigure=false;
 inline static bool bRestartAccepted=false;
 inline static int32 Fired=0;
 inline static TWeakObjectPtr<AEGChessUnit> Source;
 inline static TWeakObjectPtr<UEGBattleContextComponent> Context;
 virtual void OnBattleConfigured() override
 {
  if(Injection==0||bDuringBattleConfigure!=Battle.IsValid())return;
  const int32 Requested=Injection;Injection=0;++Fired;
  if(Requested==1&&Source.IsValid())Source->Destroy();
  else if(Requested==2&&Context.IsValid())
  {Context->Stop();bRestartAccepted=Context->Start({});}
  else if(Requested==3&&Unit.IsValid())Unit->Destroy();
 }
};

UENUM()
enum class EEGActionReentrancyProbeMode:uint8 {None,Cancel,Stop,Destroy,RejectRestart};

UCLASS(Transient,NotBlueprintable)
class UEGActionReentrancyProbe : public UObject
{
 GENERATED_BODY()
public:
 TWeakObjectPtr<UEGHeroSkillComponent> Skill;
 TWeakObjectPtr<UEGBattleContextComponent> Battle;
 TWeakObjectPtr<AEGChessUnit> Unit;
 EEGActionReentrancyProbeMode Mode=EEGActionReentrancyProbeMode::None;
 int32 OriginCallbacks=0,OriginPublications=0,ManaIncreases=0;
 bool bArmed=false,bConfigureAccepted=false,bStartAccepted=false;
 UFUNCTION() void StatusChanged()
 {
  if(!bArmed||!Skill.IsValid())return;
  auto* Human=Cast<UEGElysiaHerrscherSkillBehavior>(Skill->GetBehavior());
  if(!Human||!Human->IsOriginActive())return;
  bArmed=false;++OriginCallbacks;
  switch(Mode)
  {
   case EEGActionReentrancyProbeMode::Cancel:Skill->CancelAction();break;
   case EEGActionReentrancyProbeMode::Stop:if(Battle.IsValid())Battle->Stop();break;
   case EEGActionReentrancyProbeMode::Destroy:if(Unit.IsValid())Unit->Destroy();break;
   case EEGActionReentrancyProbeMode::RejectRestart:
    if(Battle.IsValid())
    {
     bConfigureAccepted=Skill->Configure(Battle.Get(),Skill->GetLevel(),false);
     bStartAccepted=Battle->Start({});
    }
    Skill->CancelAction();break;
   default:break;
  }
 }
 UFUNCTION() void AttributeChanged(FName Attribute,float OldValue,float NewValue)
 {
  if(Attribute!=TEXT("Mana")||NewValue<=OldValue)return;
  ++ManaIncreases;
  if(!bArmed||!Skill.IsValid()||!Unit.IsValid())return;
  bArmed=false;
  // Create room below the cap, so a duplicate refund would be observable.
  Unit->GetAbilitySystemComponent()->SetNumericAttributeBase(UEGAttributeSet::GetManaAttribute(),NewValue*.5f);
  // Both calls happen within the first refund's synchronous ASC notification.
  Skill->RefundUncommittedUltimate();Skill->CancelAction();
 }
 void PresentationChanged(EEGElysiaHerrscherPresentationPhase Phase,FGuid,FGuid)
 {if(Phase==EEGElysiaHerrscherPresentationPhase::Origin)++OriginPublications;}
};
