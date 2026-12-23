#pragma once

#include "CoreMinimal.h"
#include "GameplayCueNotify_Burst.h"
#include "GameplayCueNotify_Looping.h"
#include "Subsystems/WorldSubsystem.h"
#include "EGCombatCue.generated.h"

class UNiagaraSystem;
class UNiagaraComponent;
class UStaticMesh;
class UStaticMeshComponent;
class AEGCombatProjectile;

/** Flight identifies the simulation clock. Its depiction may also be a growing stroke. */
UENUM(BlueprintType)
enum class EEGShotPath : uint8
{
	Ballistic,
	Skyfall,
	Paint,
	Chord
};

UENUM(BlueprintType)
enum class EEGEffectOrigin : uint8
{
	Contact,
	Floor,
	Caster,
	Body,
	Attachment,
	Weapon,
	Flight,
	Beam,
	Board
};

// The passive publishes a normal GAS execution. This describes only how its
// render component reads the state between executions.
UENUM(BlueprintType)
enum class EEGSignetMotion : uint8
{
	None,
	Spark,
	Shield,
	Cartridge,
	Growth,
	Frenzy,
	Brand,
	Haste
};

USTRUCT(BlueprintType)
struct ELYGAMBITPRESENTATION_API FEGCueAppearance
{
	GENERATED_BODY()
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	TObjectPtr<UNiagaraSystem> System;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	EEGSignetMotion SignetMotion = EEGSignetMotion::None;
	/** Alternate event of the same passive, e.g. firing a stored round. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	TObjectPtr<UNiagaraSystem> Discharge;
	/** One shared in-world impression. RGB is the enamel and A selects the cut. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	TObjectPtr<UNiagaraSystem> Impression;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	FLinearColor Enamel = FLinearColor::Transparent;
	/** The axial mesh is a hard dependency of the preloaded cue class, like System.
	 * The solid and the Niagara accents share an axis and a presentation clock. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	TObjectPtr<UStaticMesh> FlightMesh;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	float SpinDegreesPerSecond = 0.f;
	/** Expose the broad side of a winged prop. Zero keeps the unrestricted roll. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta = (ClampMin = "0", ClampMax = "45"))
	float BankLimitDegrees = 0.f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	EEGShotPath ShotPath = EEGShotPath::Ballistic;
	/** Upper bound on a single visible stroke in cm. For lightning this is also the strike height. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta = (ClampMin = "0", ClampMax = "1250"))
	float SpanLimit = 0.f;
	/** Only a confirmed hit may leave an afterimage. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta = (ClampMin = "0", ClampMax = "0.25"))
	float ContactHold = 0.f;
	/** Extra rise in centimetres at midflight for a targeted shot. Neither end is displaced. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta = (ClampMin = "0"))
	float ArcLift = 0.f;
	/** Linear RGB highlight on the solid. Alpha is the width in local cm, zero for discs. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	FLinearColor Inlay = FLinearColor::Transparent;
	/** Disc props rotate in their own plane. All other props roll around local +X. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	bool bSpinInPlane = false;
	/** Optional team-specific variant of a shared event, resolved before activation. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	TObjectPtr<UNiagaraSystem> AlliedSystem;
	/** Preloaded floor response, emitted only by a confirmed stroke. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	TObjectPtr<UNiagaraSystem> ContactSystem;
	/** Mesh-space launch points. Volleys cycle through the supplied bones or sockets in order. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	TArray<FName> Sockets;
	/** A state-bound accent ends on tag loss. Reapplication replaces the previous visual only. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta = (Categories = "State"))
	FGameplayTag WhileActive;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	EEGEffectOrigin Origin = EEGEffectOrigin::Contact;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta = (ClampMin = ".01"))
	float Scale = 1.f;
	/** World radius for which this system was authored. Zero means no radius scaling. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta = (ClampMin = "0"))
	float ReferenceRadius = 0.f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	float Height = 0.f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta = (ClampMin = ".01"))
	float Lifetime = 1.5f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	bool bFollow = false;
};

// The launch socket is sampled at emission. A projectile itself is not parented to the weapon.
DECLARE_MULTICAST_DELEGATE_FourParams(FEGStrokeImpact, FGameplayTag, UNiagaraComponent*, float, UNiagaraComponent*);
DECLARE_MULTICAST_DELEGATE_FourParams(FEGVisualEvent, FGameplayTag, UNiagaraComponent*, const USceneComponent*, FName);

/** One handle per spawn. An effect never controls the lifetime or geometry of its gameplay source. */
UCLASS()
class ELYGAMBITPRESENTATION_API UEGCueWorldSubsystem final : public UTickableWorldSubsystem
{
	GENERATED_BODY()
public:
	UNiagaraComponent* Spawn(AActor& Target, FGameplayTag Cue, const FEGCueAppearance& Appearance,
							 const FGameplayCueParameters& Parameters, bool bContinuous);
	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override;
	virtual void Deinitialize() override;
	void ClearRound();
	FEGVisualEvent OnSpawn;
	FEGStrokeImpact OnStrokeImpact;

private:
	struct FPlayback
	{
		TWeakObjectPtr<UNiagaraComponent> Effect;
		TWeakObjectPtr<UStaticMeshComponent> Body;
		TWeakObjectPtr<UNiagaraSystem> ContactTemplate;
		TWeakObjectPtr<UNiagaraComponent> ContactEffect;
		float Elapsed = 0.f;
		float Spin = 0.f;
		float BankLimit = 0.f;
		float ArcLift = 0.f;
		bool bInPlane = false;
		EEGShotPath Path = EEGShotPath::Ballistic;
		float SpanLimit = 0.f;
		float Hold = 0.f;
		uint64 ContactFrame = MAX_uint64;
		FVector ContactScale = FVector::OneVector;
		FDelegateHandle ContactHandle;
		void Unlink();
		void Release();
		void FadeStroke() const;
		TWeakObjectPtr<USceneComponent> Anchor;
		TWeakObjectPtr<AActor> Endpoint;
		FGameplayTag RequiredState;
		FGameplayTag Notification;
		TWeakObjectPtr<AActor> Author;
		EEGSignetMotion Accent = EEGSignetMotion::None;
		float Value = 0.f;
		float LastShield = -1.f;
		float LastPulse = 0.f;
		bool IsHeld() const;
		bool TracksFighters() const;
		void SampleSignet();
		bool HasRequiredState() const;
		FVector Start = FVector::ZeroVector;
		FVector LaunchOffset = FVector::ZeroVector;
		EEGEffectOrigin Origin = EEGEffectOrigin::Contact;
		bool UpdateGeometry();
		float LaunchAge = 0.f;
		bool bLiveStart = false;
		FGuid Round;
		float Remaining = 0.f;
		bool bLinked = false;
		bool bFrozen = false;
	};
	UNiagaraComponent* EmitSignet(AActor& Target, FGameplayTag Cue, const FEGCueAppearance& Look,
								  const FGameplayCueParameters& Params);
	void OnContact(const AEGCombatProjectile& Source);
	TArray<FPlayback> Playback;

};

UCLASS(Blueprintable)
class ELYGAMBITPRESENTATION_API UEGCombatBurst : public UGameplayCueNotify_Burst
{
	GENERATED_BODY()
public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Visual")
	FEGCueAppearance Appearance;
	virtual bool OnExecute_Implementation(AActor* Target, const FGameplayCueParameters& Parameters) const override;
};

UCLASS(Blueprintable)
class ELYGAMBITPRESENTATION_API AEGCombatZone : public AGameplayCueNotify_Looping
{
	GENERATED_BODY()
public:
	AEGCombatZone();
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Visual")
	FEGCueAppearance Appearance;
	virtual bool WhileActive_Implementation(AActor* Target, const FGameplayCueParameters& Parameters) override;
	virtual bool OnRemove_Implementation(AActor* Target, const FGameplayCueParameters& Parameters) override;
	virtual bool Recycle() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	void Stop();
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> Active;
};
