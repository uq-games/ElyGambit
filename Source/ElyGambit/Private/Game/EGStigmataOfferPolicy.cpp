#include "Game/EGStigmataOfferPolicy.h"

TArray<FName> EGStigmataOfferPolicy::Generate(const FEGStigmataOfferContext& Context, FRandomStream& Random)
{
 TArray<FName> Offer;
 const int32 Stage=Context.Stage;
 if(Stage!=2&&Stage!=4&&Stage!=6)return Offer;
 const auto& Held=Context.Held;
 const auto& Deployed=Context.Deployed;
 auto CountHeld=[&](std::initializer_list<EEGHeroKind> Kinds)
 {int32 Count=0;for(auto Kind:Kinds)if(Held.Contains(Kind))++Count;return Count;};
 auto Effective=[&](FName Id)
 {
  if(Id==TEXT("Reverie"))return true;
  if(Id==TEXT("Stars"))return Deployed.Contains(EEGHeroKind::Griseo);
  if(Id==TEXT("Vicissitude"))return Deployed.Contains(EEGHeroKind::Hua);
  if(Id==TEXT("DuskStreet"))return Deployed.Contains(EEGHeroKind::Pardofelis)&&Deployed.Contains(EEGHeroKind::Sakura)&&Deployed.Contains(EEGHeroKind::Aponia);
  if(Id==TEXT("Kindred"))return Deployed.Contains(EEGHeroKind::VillV)&&Deployed.Contains(EEGHeroKind::Mobius);
  if(Id==TEXT("LastBanquet"))return Deployed.Contains(EEGHeroKind::Aponia)&&Deployed.Contains(EEGHeroKind::Eden)&&Deployed.Contains(EEGHeroKind::Elysia);
  return true;
 };
 TArray<FName> Pool,EffectivePool;
 for(const FName Id:Context.CatalogIds)
 {
  if(Id==TEXT("OriginFlower")||Id==TEXT("Story")||Id==TEXT("Unity")||Context.OwnedIds.Contains(Id))continue;
  if(Id==TEXT("Reverie")&&Stage!=2)continue;
  if(Id==TEXT("Stars")&&(!Held.Contains(EEGHeroKind::Griseo)||!Context.AvailableForms.Contains(EEGHeroKind::Griseo)))continue;
  if(Id==TEXT("Vicissitude")&&(!Held.Contains(EEGHeroKind::Hua)||!Context.AvailableForms.Contains(EEGHeroKind::Hua)))continue;
  if(Id==TEXT("DuskStreet")&&CountHeld({EEGHeroKind::Pardofelis,EEGHeroKind::Sakura,EEGHeroKind::Aponia})<2)continue;
  if(Id==TEXT("Kindred")&&CountHeld({EEGHeroKind::VillV,EEGHeroKind::Mobius})<2)continue;
  if(Id==TEXT("LastBanquet")&&CountHeld({EEGHeroKind::Aponia,EEGHeroKind::Eden,EEGHeroKind::Elysia})<2)continue;
  Pool.Add(Id);if(Effective(Id))EffectivePool.Add(Id);
 }
 const int32 Required=Stage==6?3:2;
 while(Offer.Num()<Required&&!EffectivePool.IsEmpty())
 {
  const int32 Index=Random.RandRange(0,EffectivePool.Num()-1);
  const FName Id=EffectivePool[Index];EffectivePool.RemoveAt(Index);Pool.RemoveSingle(Id);Offer.Add(Id);
 }
 while(Offer.Num()<3&&!Pool.IsEmpty()&&Stage!=6)
 {
  const int32 Index=Random.RandRange(0,Pool.Num()-1);
  Offer.Add(Pool[Index]);Pool.RemoveAt(Index);
 }
 for(int32 I=Offer.Num()-1;I>0;--I)Offer.Swap(I,Random.RandRange(0,I));
 return Offer;
}
