#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/EGContractWorld.h"

#include "EGAbilitySet.h"
#include "GAS/EGGameplayAbility.h"
#include "Run/EGRewardGrant.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGAbilityBindingContract, "ElyGambit.Contract.GAS.AbilitySetBindingAndRollback",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGAbilityBindingContract::RunTest(const FString&)
{
	FEGContractWorld F;
	if (!TestTrue(TEXT("Preparation with two deployed units"), F.Opening()))
	{
		return false;
	}
	const auto Party = F.Economy->BoardUnits();
	if (!TestTrue(TEXT("Distinct ASCs available"), Party.Num() >= 2))
	{
		return false;
	}

	auto* Set = NewObject<UEGAbilitySet>();
	const auto& Hero = *Party[0]->Spec().Definition;
	Set->SourceTag = Hero.HeroTag;
	Set->OwnedTags.AddTag(EGTags::StateBlockManaGain);
	FEGAbilityGrant Attack;
	Attack.Ability = UGA_BasicAttack::StaticClass();
	Attack.InputTag = EGTags::BasicAttack;
	Attack.bActivateOnGrant = true;
	Set->Abilities.Add(Attack);
	TestTrue(TEXT("Combat-only hero grant"), Set->Matches(Hero) && Set->CanGrant());

	// A preparation pawn cannot activate a combat ability. Roll back its
	// spec and both tags while preserving an independent grant on the ASC.
	auto& ASC = *Party[0]->GetAbilitySystemComponent();
	auto& Other = *Party[1]->GetAbilitySystemComponent();
	const auto Initial = ASC.GetActivatableAbilities().Num();
	const auto InitialTags = ASC.GetTagCount(EGTags::StateBlockManaGain);
	const auto InitialHero = ASC.GetTagCount(Hero.HeroTag);
	FEGAbilitySetHandles Kept, Rejected;
	if (!TestTrue(TEXT("Deferred grant"), Set->GiveToAbilitySystem(ASC, Kept, true)))
	{
		return false;
	}
	TestFalse(TEXT("Cannot activate an attack in preparation"), Set->GiveToAbilitySystem(ASC, Rejected, false));
	Kept.TakeFromAbilitySystem(Other);
	TestTrue(TEXT("Foreign ASC cannot release a grant, failed activation leaks nothing"),
			 !Rejected.IsBound() && Kept.IsBound() && ASC.GetActivatableAbilities().Num() == Initial + 1 &&
				 ASC.GetTagCount(EGTags::StateBlockManaGain) == InitialTags + 1 &&
				 ASC.GetTagCount(Hero.HeroTag) == InitialHero + 1);
	Kept.TakeFromAbilitySystem(ASC);
	Kept.TakeFromAbilitySystem(ASC);
	TestTrue(TEXT("Correct owner removes exactly its lease"),
			 !Kept.IsBound() && ASC.GetActivatableAbilities().Num() == Initial &&
				 ASC.GetTagCount(EGTags::StateBlockManaGain) == InitialTags &&
				 ASC.GetTagCount(Hero.HeroTag) == InitialHero);

	auto* Reward = NewObject<UEGStigmataDataAsset>();
	Reward->StigmataTag = Set->SourceTag;
	Reward->Scope = EEGRewardScope::ClaimOnly;
	Reward->Grant = EEGRunGrant::Currency;
	FEGAbilityGrant Claim;
	Claim.Ability = UGA_Run_Currency::StaticClass();
	Claim.InputTag = EGTags::AbilityClaim;
	Set->Abilities.Reset();
	Set->OwnedTags.Reset();
	Set->Abilities.Add(Claim);
	TestFalse(TEXT("A dormant claim would never commit"), Set->Matches(*Reward));
	Set->Abilities[0].bActivateOnGrant = true;
	TestTrue(TEXT("One active claim on the reward ASC"), Set->Matches(*Reward) && !Set->Matches(Hero));
	Claim.bActivateOnGrant = true;
	Set->Abilities.Add(Claim);
	TestFalse(TEXT("Two claim operations cannot share the same grant"), Set->Matches(*Reward));
	Set->Abilities.Last() = Attack;
	TestFalse(TEXT("Claim-only reward cannot leak a combat ability"), Set->Matches(*Reward));
	Reward->Scope = EEGRewardScope::Heroes;
	TestTrue(TEXT("Explicit dual-domain reward"), Set->Matches(*Reward) && !Set->Matches(Hero));
	Reward->Grant = EEGRunGrant::None;
	TestFalse(TEXT("Passive reward cannot carry a claim"), Set->Matches(*Reward));
	Reward->StigmataTag = EGTags::AbilityClaim;
	Set->Abilities.RemoveAt(0);
	TestFalse(TEXT("Wrong source rejected even with a matching domain"), Set->Matches(*Reward));
	return true;
}
#endif
