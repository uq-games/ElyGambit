#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Animation/AnimMontage.h"
#include "Data/EGElysiaHerrscherSkillDefinition.h"
#include "Data/EGHeroDefinition.h"
#include "Presentation/EGSkillNotify.h"
#include "Skills/EGElysiaHerrscherSkillBehavior.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGHumanActionTimingPolicy,
 "ElyGambit.ElysiaHerrscher.ActionTimingPolicy",
 EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FEGHumanActionTimingPolicy::RunTest(const FString&)
{
 TStrongObjectPtr<UAnimMontage> Montage(NewObject<UAnimMontage>());
 const auto AddNotify=[&](FName Name,float Time)
 {
  auto& Event=Montage->Notifies.AddDefaulted_GetRef();
  auto* Notify=NewObject<UEGSkillNotify>(Montage.Get());Notify->Event=Name;Event.Notify=Notify;
  Event.SetTime(Time);
 };
 AddNotify(TEXT("Hit"),1.f);AddNotify(TEXT("Finish"),2.f);
 Montage->RateScale=1.f;
 TestEqual(TEXT("Bow cycle uses authored finish time"),UEGElysiaHerrscherSkillBehavior::BasicTimingScale(nullptr,false,Montage.Get()),2.f);
 FEGHumanBowRetimePlan Plan;
 if(TestTrue(TEXT("Ordered notifies yield a retiming plan"),UEGElysiaHerrscherSkillBehavior::PlanBowRetime(Montage.Get(),2.f,1.f,Plan)))
 {
  TestTrue(TEXT("Preparation ends before contact"),Plan.SwitchPosition>0.f&&Plan.SwitchPosition<Plan.HitPosition);
  TestTrue(TEXT("Preparation runs faster than aiming"),Plan.PrepareRate>Plan.AimRate);
  TestTrue(TEXT("Aim retains the requested effective attack speed"),FMath::IsNearlyEqual(Plan.AimRate*Montage->RateScale,1.f));
  const float ActualHit=Plan.SwitchPosition/Plan.PrepareRate+(Plan.HitPosition-Plan.SwitchPosition)/Plan.AimRate;
  TestTrue(TEXT("Retimed contact preserves the prior hit budget"),FMath::IsNearlyEqual(ActualHit,.5f,.001f));
 }
 Montage->RateScale=2.f;
 if(TestTrue(TEXT("Source montage rate is respected"),UEGElysiaHerrscherSkillBehavior::PlanBowRetime(Montage.Get(),2.f,2.f,Plan)))
 {
  TestTrue(TEXT("Source-scaled aiming matches attack speed"),FMath::IsNearlyEqual(Plan.AimRate*Montage->RateScale,2.f));
  const float ActualHit=Plan.SwitchPosition/(Plan.PrepareRate*Montage->RateScale)+(Plan.HitPosition-Plan.SwitchPosition)/(Plan.AimRate*Montage->RateScale);
  TestTrue(TEXT("Source-scaled contact preserves the prior hit budget"),FMath::IsNearlyEqual(ActualHit,.25f,.001f));
 }
 Montage->Notifies.RemoveAt(1);
 Plan.SwitchPosition=123.f;
 TestFalse(TEXT("Missing finish falls back to ordinary playback"),UEGElysiaHerrscherSkillBehavior::PlanBowRetime(Montage.Get(),2.f,1.f,Plan));
 TestEqual(TEXT("Rejected plan does not mutate output"),Plan.SwitchPosition,123.f);
 TestEqual(TEXT("Missing finish uses default cycle"),UEGElysiaHerrscherSkillBehavior::BasicTimingScale(nullptr,false,Montage.Get()),1.f);
 AddNotify(TEXT("Finish"),.5f);
 TestFalse(TEXT("Finish before contact cannot retime"),UEGElysiaHerrscherSkillBehavior::PlanBowRetime(Montage.Get(),2.f,1.f,Plan));
 TStrongObjectPtr<UEGHeroDefinition> Definition(NewObject<UEGHeroDefinition>());
 auto* Rules=NewObject<UEGElysiaHerrscherSkillDefinition>(Definition.Get());Definition->SkillDefinition=Rules;
 Rules->OriginActionPlaybackRate=1.7f;
 TestEqual(TEXT("Origin uses its configured authored rate"),UEGElysiaHerrscherSkillBehavior::BasicTimingScale(Definition.Get(),true,Montage.Get()),1.7f);
 Rules->OriginActionPlaybackRate=0.f;
 TestEqual(TEXT("Invalid origin rate safely falls back"),UEGElysiaHerrscherSkillBehavior::BasicTimingScale(Definition.Get(),true,Montage.Get()),1.f);
 return true;
}
#endif
