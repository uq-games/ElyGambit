#pragma once

#include "CoreMinimal.h"
#include "Components/SlateWrapperTypes.h"
#include "Run/EGRunTypes.h"
#include "ViewModels/EGViewModel.h"
#include "EGCombatViewModels.generated.h"

class AEGChessUnit;
class UTexture2D;
class UEGBossPhaseComponent;

UCLASS()
class ELYGAMBITUI_API UEGUnitInspectionViewModel final : public UEGViewModel
{
	GENERATED_BODY()
public:
	bool Inspect(AEGChessUnit* Target);
	bool Inspect(const FEGOrder& Card);
	void Clear();
	bool Refresh();
	void Recall();
	void Sell();
	void Buy();
	virtual void Disconnect() override { Clear(); }
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText Name;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText Role;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText Level;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText Overview;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText Health;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText Mana;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText Attack;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText Defense;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText Speed;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText Reach;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText Shield;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText AbilityText;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText Specialty;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText TipSummary;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText BasicTitle;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText PassiveTitle;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText UltimateTitle;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText PassiveText;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText UltimateText;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	ESlateVisibility SpecialtyVisible = ESlateVisibility::Collapsed;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	ESlateVisibility RoleVisible = ESlateVisibility::Collapsed;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	ESlateVisibility BasicVisible = ESlateVisibility::Collapsed;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	ESlateVisibility PassiveVisible = ESlateVisibility::Collapsed;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	ESlateVisibility UltimateVisible = ESlateVisibility::Collapsed;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText SellLabel;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText BuyLabel;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	TObjectPtr<UTexture2D> Portrait;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	float HealthRatio = 0.f;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	float ManaRatio = 0.f;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	ESlateVisibility PortraitVisible = ESlateVisibility::Collapsed;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	ESlateVisibility BuyVisible = ESlateVisibility::Collapsed;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	ESlateVisibility RecallVisible = ESlateVisibility::Collapsed;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	ESlateVisibility SellVisible = ESlateVisibility::Collapsed;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	ESlateVisibility ShieldVisible = ESlateVisibility::Collapsed;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	bool bCanRecall = false;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	bool bCanSell = false;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	bool bCanBuy = false;
	FGuid InspectedId() const { return ObservedId; }

private:
	bool Describe(const UEGHeroDataAsset& Hero, int32 Rank, bool bAwake, const FEGStatBlock& Values,
				  UTexture2D* Artwork, bool bElite);
	void Commands(const FEGUnitRecord* Record);
	void Issue(EEGOrder Order);
	TWeakObjectPtr<AEGChessUnit> Unit;
	FGuid ObservedId;
	FEGOrder Selection;
	bool bObservedActor = false;
};

UENUM(BlueprintType)
enum class EEGStatistic : uint8
{
	Dealt,
	Received,
	Healing,
	Shield
};

USTRUCT(BlueprintType)
struct ELYGAMBITUI_API FEGStatisticRow
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly)
	FText Rank;
	UPROPERTY(BlueprintReadOnly)
	FText Name;
	UPROPERTY(BlueprintReadOnly)
	FText Value;
	UPROPERTY(BlueprintReadOnly)
	FText Share;
	UPROPERTY(BlueprintReadOnly)
	float Ratio = 0.f;
	UPROPERTY(BlueprintReadOnly)
	TObjectPtr<UTexture2D> Face;
	UPROPERTY(BlueprintReadOnly)
	FGuid Id;
};

UCLASS()
class ELYGAMBITUI_API UEGBattleStatsViewModel final : public UEGViewModel
{
	GENERATED_BODY()
public:
	void Select(EEGStatistic Type);
	void SwitchSide();
	void Read();
	void Reset();
	EEGStatistic Current() const { return Selected; }
	EEGTeam ShownTeam() const { return Side; }
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText Scope;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText Metric;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText Total;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText SideLabel;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	ESlateVisibility EmptyVisible = ESlateVisibility::Collapsed;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	TArray<FEGStatisticRow> Ranking;

private:
	TMap<FGameplayTag, TWeakObjectPtr<UTexture2D>> Faces;
	EEGStatistic Selected = EEGStatistic::Dealt;
	EEGTeam Side = EEGTeam::Allies;
};

UCLASS()
class ELYGAMBITUI_API UEGBossStatusViewModel final : public UEGViewModel
{
	GENERATED_BODY()
public:
	void Read();
	void Clear();
	virtual void Disconnect() override { Clear(); }
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText Name;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText Phase;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText Health;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText Barrier;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	FText Countdown;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	float LifeRatio = 0.f;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	float BarrierRatio = 0.f;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	ESlateVisibility BossVisible = ESlateVisibility::Collapsed;
	UPROPERTY(BlueprintReadOnly, FieldNotify)
	ESlateVisibility BarrierVisible = ESlateVisibility::Collapsed;

private:
	TWeakObjectPtr<AEGChessUnit> Unit;
	TWeakObjectPtr<UEGBossPhaseComponent> Behavior;
};
