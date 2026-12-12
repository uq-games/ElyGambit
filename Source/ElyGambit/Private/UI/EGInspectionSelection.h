#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "EGInspectionSelection.generated.h"

class AActor;
class AEGChessUnit;
class UEGHeroRoster;
class UEGOverlayWidgetController;
struct FEGUnitInspectionView;

/** Widget-owned selection and subscriptions; all gameplay objects are borrowed. */
UCLASS(Transient)
class UEGInspectionSelection final : public UObject
{
 GENERATED_BODY()
public:
 DECLARE_MULTICAST_DELEGATE(FOnChanged);
 FOnChanged OnChanged;
 FOnChanged OnActorDestroyed;
 FOnChanged OnSelectionInvalidated;

 void SetController(UEGOverlayWidgetController* InController);
 void SelectUnit(AEGChessUnit* InUnit, UEGHeroRoster* CandidateRoster);
 void SelectHero(UEGHeroRoster* InRoster, FGuid InHero);
 void Rebind();
 /** Unbind all sources; does not notify the view. */
 void Clear();
 virtual void BeginDestroy() override;

 bool HasSelection() const { return Unit.IsValid() || HeroId.IsValid(); }
 AEGChessUnit* GetUnit() const { return Unit.Get(); }
 UEGHeroRoster* GetRoster() const { return Roster.Get(); }
 FGuid GetHeroId() const { return HeroId; }
 FEGUnitInspectionView CaptureView() const;

private:
 void BindUnit(AEGChessUnit* InUnit);
 UFUNCTION() void ActorDestroyed(AActor* Actor);
 UFUNCTION() void AttributeChanged(FName Attribute, float OldValue, float NewValue);
 UFUNCTION() void StatusChanged();
 UFUNCTION() void HeroChanged(FGuid ChangedHero);
 TWeakObjectPtr<AEGChessUnit> Unit;
 TWeakObjectPtr<UEGHeroRoster> Roster;
 TWeakObjectPtr<UEGOverlayWidgetController> Controller;
 FGuid HeroId;
};
