#pragma once

#include "CoreMinimal.h"
#include "Combat/EGCombatResolution.h"
#include "GAS/EGGameplayEffects.h"

class AEGChessUnit;

/** Durable changes are active gameplay effects. All immediate damage and healing enter through meta attributes. */
struct ELYGAMBITGAMEPLAY_API FEGCombatEffects
{
	static FEGCombatResolution Damage(AEGChessUnit& Source, AEGChessUnit& Target, const FEGDamageRequest& Request);
	static void Replenish(AEGChessUnit& Unit);
	static float Sacrifice(AEGChessUnit& Unit, float Amount);
	static TArray<FActiveGameplayEffectHandle> Matching(AEGChessUnit& Source, AEGChessUnit& Target, FGameplayTag Tag);
	static int32 Revoke(AEGChessUnit& Source, AEGChessUnit& Target, FGameplayTag Tag);
	static FEGCombatResolution Heal(AEGChessUnit& Source, AEGChessUnit& Target, float Amount, FName Origin = NAME_None,
									bool bBasic = false);
	static float Mana(AEGChessUnit& Source, AEGChessUnit& Target, float Amount,
					  TSubclassOf<UGE_EGEffect> Effect = nullptr);

	static FActiveGameplayEffectHandle Apply(AEGChessUnit& Source, AEGChessUnit& Target, TSubclassOf<UGE_EGTimed> Class,
											 FGameplayTag Tag, float Magnitude, float Duration, bool bStack = false,
											 const UObject* Origin = nullptr);
	static FActiveGameplayEffectHandle State(AEGChessUnit& Source, AEGChessUnit& Target, FGameplayTag Tag,
											 float Duration, bool bStack = false);
	static FActiveGameplayEffectHandle Shield(AEGChessUnit& Source, AEGChessUnit& Target, float Amount, float Duration,
											  FGameplayTag Tag = {}, bool bStack = false,
											  TSubclassOf<UGE_EGShield> Class = nullptr,
											  const UObject* Origin = nullptr);

	static void Signal(AEGChessUnit& Source, AEGChessUnit& Target, FGameplayTag Tag, float Magnitude = 0.f,
					   const UObject* Payload = nullptr);
	static void Cue(AEGChessUnit& Source, AEGChessUnit& Target, FGameplayTag Tag, float Magnitude = 0.f,
					TOptional<FVector> At = {}, USceneComponent* Anchor = nullptr);
	static bool StartCue(AEGChessUnit& Source, FGameplayTag Tag, const UObject& Owner, FVector Location,
						 float Magnitude, USceneComponent* Anchor = nullptr, AEGChessUnit* Recipient = nullptr);
	static void EndCue(AEGChessUnit& Source, FGameplayTag Tag);
	static bool SharesRound(const AEGChessUnit& Source, const AEGChessUnit& Target, bool bAllowDeadSource = false);
};
