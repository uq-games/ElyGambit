#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Game/EGStigmataOfferPolicy.h"
#include "Data/EGStigmataDefinition.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGStigmataOfferPolicyTest,
 "ElyGambit.SevenStage.StigmataOfferPolicy",
 EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FEGStigmataOfferPolicyTest::RunTest(const FString&)
{
 FEGStigmataOfferContext Context;
 for(const auto& Entry:UEGStigmataCatalog::GetDefinitions())Context.CatalogIds.Add(Entry.Id);
 // These outputs were calculated independently from the pre-extraction
 // algorithm and UE 5.8 FRandomStream, including every draw and shuffle.
 Context.Stage=2;
 FRandomStream FirstRandom(12345);
 const auto First=EGStigmataOfferPolicy::Generate(Context,FirstRandom);
 TestTrue(TEXT("Empty roster keeps fixed-seed offer order"),
  First==TArray<FName>({TEXT("Setsuna"),TEXT("Helix"),TEXT("Decimation")}));
 TestEqual(TEXT("Empty roster preserves random tail"),FirstRandom.GetUnsignedInt(),uint32(2548247335u));

 Context.Stage=4;
 Context.Held={EEGHeroKind::Griseo,EEGHeroKind::Hua,EEGHeroKind::VillV,EEGHeroKind::Mobius,
  EEGHeroKind::Aponia,EEGHeroKind::Eden,EEGHeroKind::Elysia};
 Context.Deployed={EEGHeroKind::Griseo,EEGHeroKind::VillV,EEGHeroKind::Mobius};
 Context.AvailableForms={EEGHeroKind::Griseo,EEGHeroKind::Hua};
 Context.OwnedIds={TEXT("Gold"),TEXT("Flawless")};
 FRandomStream SecondRandom(87654);
 const auto Second=EGStigmataOfferPolicy::Generate(Context,SecondRandom);
 TestTrue(TEXT("Mixed roster keeps fixed-seed offer order"),
  Second==TArray<FName>({TEXT("LoveBeginning"),TEXT("LastBanquet"),TEXT("Daybreak")}));
 TestEqual(TEXT("Mixed roster preserves random tail"),SecondRandom.GetUnsignedInt(),uint32(3823327708u));

 FEGStigmataOfferContext Small;
 Small.Stage=4;Small.CatalogIds={TEXT("Stars")};Small.Held.Add(EEGHeroKind::Griseo);
 FRandomStream Random(27);
 TestTrue(TEXT("Held hero without enhanced form is excluded"),EGStigmataOfferPolicy::Generate(Small,Random).IsEmpty());
 Small.AvailableForms.Add(EEGHeroKind::Griseo);
 TestTrue(TEXT("Held-only hero can fill ordinary offer"),
  EGStigmataOfferPolicy::Generate(Small,Random)==TArray<FName>({TEXT("Stars")}));
 Small.Stage=6;
 TestTrue(TEXT("Stage six does not fill with ineffective held-only hero"),EGStigmataOfferPolicy::Generate(Small,Random).IsEmpty());
 Small.Deployed.Add(EEGHeroKind::Griseo);
 TestTrue(TEXT("Deployed hero makes form effective at stage six"),
  EGStigmataOfferPolicy::Generate(Small,Random)==TArray<FName>({TEXT("Stars")}));

 Small=FEGStigmataOfferContext();Small.Stage=6;
 Small.CatalogIds={TEXT("Stars"),TEXT("LoveBeginning")};
 Small.Held.Add(EEGHeroKind::Griseo);Small.AvailableForms.Add(EEGHeroKind::Griseo);
 FRandomStream SixthBaseline(27);
 TestTrue(TEXT("Stage-six fixed baseline retains only effective candidate"),
  EGStigmataOfferPolicy::Generate(Small,SixthBaseline)==TArray<FName>({TEXT("LoveBeginning")}));
 TestEqual(TEXT("Stage-six baseline random tail"),SixthBaseline.GetUnsignedInt(),uint32(2752382165u));
 Small.Stage=4;
 FRandomStream FourthBaseline(27);
 TestTrue(TEXT("Stage-four fixed baseline adds held-only fill"),
  EGStigmataOfferPolicy::Generate(Small,FourthBaseline)==TArray<FName>({TEXT("LoveBeginning"),TEXT("Stars")}));
 TestEqual(TEXT("Stage-four baseline random tail"),FourthBaseline.GetUnsignedInt(),uint32(2510418367u));

 Small=FEGStigmataOfferContext();Small.Stage=4;
 Small.CatalogIds={TEXT("Stars"),TEXT("Vicissitude"),TEXT("Gold"),TEXT("Helix")};
 Small.Held={EEGHeroKind::Griseo,EEGHeroKind::Hua};Small.AvailableForms=Small.Held;
 FRandomStream GuaranteeRandom(5);
 const auto Guarantee=EGStigmataOfferPolicy::Generate(Small,GuaranteeRandom);
 TestEqual(TEXT("Ordinary offer contains three"),Guarantee.Num(),3);
 TestTrue(TEXT("Two effective choices are guaranteed"),Guarantee.Contains(TEXT("Gold"))&&Guarantee.Contains(TEXT("Helix")));
 TSet<FName> Unique;for(const auto Id:Guarantee)Unique.Add(Id);
 TestEqual(TEXT("Offer does not repeat choices"),Unique.Num(),Guarantee.Num());
 Small.Stage=6;
 FRandomStream StageSixRandom(5);
 const auto StageSix=EGStigmataOfferPolicy::Generate(Small,StageSixRandom);
 TestEqual(TEXT("Stage six does not use ineffective fill"),StageSix.Num(),2);
 TestTrue(TEXT("Stage six retains only effective choices"),StageSix.Contains(TEXT("Gold"))&&StageSix.Contains(TEXT("Helix")));

 Small=FEGStigmataOfferContext();Small.Stage=4;
 Small.CatalogIds={TEXT("OriginFlower"),TEXT("Story"),TEXT("Unity"),TEXT("Gold"),TEXT("Reverie")};
 Small.OwnedIds.Add(TEXT("Gold"));
 FRandomStream EmptyRandom(314),ReferenceRandom(314);
 TestTrue(TEXT("Owned, final routes and wrong-stage Reverie are excluded"),
  EGStigmataOfferPolicy::Generate(Small,EmptyRandom).IsEmpty());
 TestEqual(TEXT("Empty pool consumes no random values"),EmptyRandom.GetUnsignedInt(),ReferenceRandom.GetUnsignedInt());
 Small.Stage=3;Small.CatalogIds={TEXT("Helix")};
 FRandomStream InvalidStageRandom(17),InvalidStageReference(17);
 TestTrue(TEXT("Other stages do not generate offers"),EGStigmataOfferPolicy::Generate(Small,InvalidStageRandom).IsEmpty());
 TestEqual(TEXT("Invalid stage consumes no random values"),InvalidStageRandom.GetUnsignedInt(),InvalidStageReference.GetUnsignedInt());

 Small=FEGStigmataOfferContext();Small.Stage=4;Small.CatalogIds={TEXT("DuskStreet")};
 Small.Held={EEGHeroKind::Pardofelis,EEGHeroKind::Sakura};
 FRandomStream BondRandom(1);
 TestTrue(TEXT("Two held bond members permit ordinary fill"),
  EGStigmataOfferPolicy::Generate(Small,BondRandom)==TArray<FName>({TEXT("DuskStreet")}));
 Small.Stage=6;
 TestTrue(TEXT("Two held members alone are ineffective at stage six"),EGStigmataOfferPolicy::Generate(Small,BondRandom).IsEmpty());
 Small.Deployed={EEGHeroKind::Pardofelis,EEGHeroKind::Sakura,EEGHeroKind::Aponia};
 TestTrue(TEXT("Three deployed bond members are effective"),
  EGStigmataOfferPolicy::Generate(Small,BondRandom)==TArray<FName>({TEXT("DuskStreet")}));
 return true;
}
#endif
