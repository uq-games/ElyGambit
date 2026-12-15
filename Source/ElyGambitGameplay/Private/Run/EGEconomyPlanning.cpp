#include "Run/EGEconomySubsystem.h"

#include "Board/EGBoardNavigationSubsystem.h"
#include "Board/EGChessBoard.h"
#include "EGGameConfigDataAsset.h"
#include "Engine/World.h"
#include "Run/EGRunDirectorSubsystem.h"

using EResult = EEGOrderResult;

FEGUnitRecord& UEGEconomySubsystem::AddCard(FEGInventory& Inventory, UEGCardDataAsset* Base, int32 Paid)
{
    auto& R = Inventory.Party.Records.AddDefaulted_GetRef();
    R.Id=FGuid::NewGuid();
    R.BaseCard=Base;
    R.Card=Inventory.Party.Resolve(Base);
    R.PaidCost=Paid;
    R.Level=Inventory.Party.LevelFloor;
    return R;
}

bool UEGEconomySubsystem::Credit(FEGInventory& Candidate,int32 Amount)
{
    if (Amount < 0 || Candidate.Wallet.Gold > MAX_int32 - Amount) return false;
    Candidate.Wallet.Gold+=Amount;
    return true;
}

void UEGEconomySubsystem::Roll(const UEGRunDataAsset& Campaign, FEGInventory& Candidate, bool bFirst)
{
    auto& W = Candidate.Wallet;
    W.Shop.Reset();
    if (Campaign.CardPool.IsEmpty()) return;
    TArray<UEGCardDataAsset*> Unowned;
    for (UEGCardDataAsset* Card : Campaign.CardPool)
        if (!Candidate.Party.Records.ContainsByPredicate([Card](const auto& R){return R.BaseCard==Card;}))
            Unowned.Add(Card);
    bool bHasNew = false;
    for (int32 Slot = 0; Slot < EGGameData::Balance().ShopSlots; ++Slot)
    {
        auto* Card = Campaign.CardPool[W.Random.RandRange(0,Campaign.CardPool.Num()-1)].Get();
        W.Shop.Add(Card);
        bHasNew |= Unowned.Contains(Card);
    }
    if (bFirst && !bHasNew && W.Shop.Num() && Unowned.Num())
        W.Shop[0] = Unowned[W.Random.RandRange(0,Unowned.Num()-1)];
}

bool UEGEconomySubsystem::PlanOpening(const UEGRunDataAsset& Campaign, int32 Seed,int32 Gold, FEGInventory& Out)
{
    if (Campaign.CardPool.IsEmpty() || Gold < 0) return false;
    FEGInventory Next;
    Next.Wallet.Random.Initialize(Seed);
    Next.Wallet.Gold = Gold;
    for (UEGCardDataAsset* Starting : Campaign.StartingCards) AddCard(Next,Starting,0);
    TArray<UEGCardDataAsset*> Candidates;
    for (UEGCardDataAsset* Card : Campaign.CardPool)
        if (!Campaign.StartingCards.Contains(Card)) Candidates.Add(Card);
    for (int32 I=0; I<Campaign.RandomOpeningCards; ++I)
    {
        if (Candidates.IsEmpty()) return false;
        const auto Index=Next.Wallet.Random.RandRange(0,Candidates.Num()-1);
        AddCard(Next,Candidates[Index],0);
        Candidates.RemoveAt(Index);
    }
    if (!PlanStage(Campaign,1,Next)) return false;
    Out = MoveTemp(Next);
    return true;
}

bool UEGEconomySubsystem::PlanStage(const UEGRunDataAsset& Campaign, int32 Number, FEGInventory& Candidate)
{
    auto& W = Candidate.Wallet;
    const auto* Stage = Campaign.Stage(Number);
    if (!Stage || W.PreparationStage+1 != Number || W.BonusRefreshes < 0 ||
        W.BonusRefreshes > MAX_int32 - EGGameData::Balance().BaseFreeRefreshesPerPreparation) return false;
    W.PreparationStage=Number;
    W.FreeRefreshes=EGGameData::Balance().BaseFreeRefreshesPerPreparation+W.BonusRefreshes;
    W.Population=FMath::Max(W.PopulationFloor,Stage->Population);
    if (!W.bShopLocked || W.Shop.IsEmpty()) Roll(Campaign,Candidate,Number==1);
    return W.Shop.Num()==EGGameData::Balance().ShopSlots;
}

bool UEGEconomySubsystem::PlanGrant(const UEGRunDataAsset& Campaign, const UEGStigmataDataAsset& Reward,
    FEGInventory& Candidate)
{
    const auto& Balance=EGGameData::Balance();
    auto& W=Candidate.Wallet;
    auto& P=Candidate.Party;
    if (Reward.ExtraRefreshes < 0 || W.BonusRefreshes > MAX_int32 - Reward.ExtraRefreshes) return false;
    switch (Reward.Grant)
    {
    case EEGRunGrant::Currency:
        if (!Credit(Candidate,Reward.GrantAmount)) return false;
        break;
    case EEGRunGrant::Promote:
    {
        auto* Base=Reward.GrantCard.Get();
        if (!Base || !Campaign.CardPool.Contains(Base) || P.Unlocked.Contains(Base->CardTag) ||
            Base->UpgradeRequirement!=Reward.StigmataTag) return false;
        auto* Upgraded=Base->UpgradedCardAsset.Get();
        if (!Upgraded || !Upgraded->HeroAsset || Upgraded->HeroAsset!=Base->HeroAsset->EnhancedHeroAsset.Get()) return false;
        P.Unlocked.Add(Base->CardTag,Upgraded);
        for (auto& Record:P.Records) if (Record.BaseCard==Base) Record.Card=Upgraded;
        break;
    }
    case EEGRunGrant::AllCards:
        W.PopulationFloor=FMath::Max(W.PopulationFloor,Balance.RoutePopulation);
        W.Population=FMath::Max(W.Population,W.PopulationFloor);
        P.LevelFloor=FMath::Max(P.LevelFloor,Balance.StoryMinimumLevel);
        for (auto& Record:P.Records) Record.Level=FMath::Max(Record.Level,P.LevelFloor);
        for (UEGCardDataAsset* Card :Campaign.CardPool) AddCard(Candidate,Card,0);
        break;
    case EEGRunGrant::FuseDeployed:
    {
        auto* Result=Reward.GrantCard.Get();
        if (!Result || !Result->HeroAsset || Balance.FusionLevelMultiplier<1) return false;
        int64 Total=0;
        for (const auto& R:P.Records) if (R.IsDeployed()) Total+=R.Level;
        if (Total<1 || Total>MAX_int32/Balance.FusionLevelMultiplier) return false;
        P.Records.RemoveAll([](const auto& R){return R.IsDeployed();});
        auto& Gift=AddCard(Candidate,Result,0);
        Gift.Level=int32(Total)*Balance.FusionLevelMultiplier;
        Gift.bOverflowProtected=true;
        break;
    }
    case EEGRunGrant::None: break;
    default: return false;
    }
    W.BonusRefreshes+=Reward.ExtraRefreshes;
    return true;
}

bool UEGEconomySubsystem::CanSell(const UEGRunDataAsset& Campaign, const FEGUnitRecord& Record)
{
    return Record.BaseCard && !Campaign.StartingCards.Contains(Record.BaseCard);
}

bool UEGEconomySubsystem::PlanOverflow(const UEGRunDataAsset& Campaign, FEGInventory& Candidate)
{
    int32 Excess=Candidate.Party.HandCount()-Campaign.HandLimit;
    auto& Entries=Candidate.Party.Records;
    for (int32 I=Entries.Num()-1; I>=0 && Excess>0; --I)
    {
        const auto& R=Entries[I];
        if (R.IsDeployed() || R.bOverflowProtected || !CanSell(Campaign,R)) continue;
        if (!Credit(Candidate,EGGameData::Balance().SaleValue(R.PaidCost))) return false;
        Entries.RemoveAt(I);
        --Excess;
    }
    return Excess<=0;
}

EResult UEGEconomySubsystem::Merge(FEGInventory& Next, FEGUnitRecord& Source, FEGUnitRecord& Target) const
{
    if (&Target==&Source || Source.BaseCard!=Target.BaseCard || Source.Location!=EEGLocation::Hand ||
        !Target.Hero() || !Source.Hero()) return EResult::Mismatched;
    const auto* Stats=Target.Hero()->FindStats();
    if (!Stats || Stats->SameNameLevelGain<1) return EResult::InvalidCatalog;
    const int64 Gain=int64(Stats->SameNameLevelGain)*Source.Copies;
    if (Gain>MAX_int32-Target.Level || Source.Copies>MAX_int32-Target.Copies ||
        Source.PaidCost>MAX_int64-Target.PaidCost) return EResult::ArithmeticOverflow;
    Target.Level+=static_cast<int32>(Gain);
    Target.Copies+=Source.Copies;
    Target.PaidCost+=Source.PaidCost;
    Target.bOverflowProtected |= Source.bOverflowProtected;
    const auto RemoveId=Source.Id;
    Next.Party.Records.RemoveAll([RemoveId](const auto& Row){return Row.Id==RemoveId;});
    return EResult::Success;
}

EResult UEGEconomySubsystem::Deploy(FEGInventory& Next,FEGUnitRecord& Record,const FEGOrder& Order) const
{
    const auto* Board=GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->Board();
    if (!Board || !Board->CanDeploy(Order.Cell)) return EResult::InvalidCell;
    auto& PartyState=Next.Party;
    if (Record.Location==EEGLocation::Hand)
    {
        // A deployed or benched copy owns the permanent progress, whichever cell receives the card.
        for (auto& Existing : PartyState.Records)
            if (Existing.Location!=EEGLocation::Hand && Existing.BaseCard==Record.BaseCard)
                return Merge(Next,Record,Existing);
    }
    auto* At=PartyState.FindAt(Order.Cell);
    if (Order.Part!=INDEX_NONE)
    {
        if (!Record.IsDeployed() || !Record.Devices.IsValidIndex(Order.Part)) return EResult::NotFound;
        if (At) return EResult::Occupied;
        Record.Devices[Order.Part]=Order.Cell;
        return EResult::Success;
    }
    if (At && At!=&Record)
    {
        if (!Record.IsDeployed() || At->Cell!=Order.Cell) return EResult::Occupied;
        Swap(At->Cell,Record.Cell);
        return EResult::Success;
    }
    if (At) return EResult::Occupied;
    if (!Record.IsDeployed() && PartyState.Count(EEGLocation::Board)>=Next.Wallet.Population)
        return EResult::PopulationFull;
    const bool bNew=!Record.IsDeployed();
    Record.Location=EEGLocation::Board;
    Record.Cell=Order.Cell;
    if (bNew)
    {
        for (const FIntPoint Offset : Record.Hero()->DeviceOffsets)
        {
            const FIntPoint Desired=Record.Cell+Offset;
            int32 Best=MAX_int32;
            FIntPoint Available(INDEX_NONE,INDEX_NONE);
            for (int32 Y=0; Y<Board->PlayerRows; ++Y)
                for (int32 X=0; X<Board->Columns; ++X)
                {
                    const FIntPoint Candidate(X,Y);
                    if (PartyState.FindAt(Candidate)) continue;
                    const int32 Score=(Desired-Candidate).SizeSquared();
                    if (Score<Best) {Best=Score;Available=Candidate;}
                }
            if (Best==MAX_int32) return EResult::Occupied;
            Record.Devices.Add(Available);
        }
    }
    return EResult::Success;
}

EResult UEGEconomySubsystem::Plan(const FEGOrder& Order,FEGInventory& Next) const
{
    if (!Rules || !GetWorld()->GetSubsystem<UEGRunDirectorSubsystem>()->CanTrade()) return EResult::WrongPhase;
    if (Order.Revision!=Serial) return EResult::Stale;
    Next=Snapshot();
    auto& W=Next.Wallet;
    auto& P=Next.Party;
    auto* Record=P.Find(Order.Unit);
    switch (Order.Action)
    {
    case EEGOrder::Buy:
    case EEGOrder::BuyAndDeploy:
    {
        if (!W.Shop.IsValidIndex(Order.Slot) || !W.Shop[Order.Slot]) return EResult::NotFound;
        auto* Base=W.Shop[Order.Slot].Get();
        auto* Actual=P.Resolve(Base);
        if (!Actual || Actual->Cost<0) return EResult::InvalidCatalog;
        if (W.Gold<Actual->Cost) return EResult::InsufficientGold;
        if (Order.Action==EEGOrder::Buy && P.HandCount()>=Rules->HandLimit) return EResult::HandFull;
        W.Gold-=Actual->Cost;
        W.Shop[Order.Slot]=nullptr;
        auto& Entry=AddCard(Next,Base,Actual->Cost);
        if (Order.Action==EEGOrder::BuyAndDeploy) return Deploy(Next,Entry,Order);
        break;
    }
    case EEGOrder::Refresh:
    {
        const int32 Price=RefreshCost();
        if (W.Gold<Price) return EResult::InsufficientGold;
        if (W.FreeRefreshes>0) --W.FreeRefreshes;
        W.Gold-=Price;
        Roll(*Rules,Next,false);
        break;
    }
    case EEGOrder::LockShop: W.bShopLocked=!W.bShopLocked; break;
    case EEGOrder::Withdraw:
        if (!Record || !Record->IsDeployed()) return EResult::NotFound;
        if (P.HandCount()>=Rules->HandLimit) return EResult::HandFull;
        Record->Location=EEGLocation::Reserve;
        Record->Cell=FIntPoint(INDEX_NONE,INDEX_NONE);
        Record->Devices.Reset();
        break;
    case EEGOrder::Sell:
        if (!Record) return EResult::NotFound;
        if (!CanSell(*Rules,*Record)) return EResult::Protected;
        if (!Credit(Next,EGGameData::Balance().SaleValue(Record->PaidCost))) return EResult::ArithmeticOverflow;
        P.Records.RemoveAll([&Order](const auto& R){return R.Id==Order.Unit;});
        break;
    case EEGOrder::Reorder:
    {
        auto* To=P.Find(Order.Target);
        if (!Record || !To || Record==To || Record->IsDeployed() || To->IsDeployed()) return EResult::NotFound;
        Swap(*Record,*To);
        break;
    }
    case EEGOrder::Move:
    case EEGOrder::Deploy:
        if (!Record || (Order.Action==EEGOrder::Move)!=Record->IsDeployed()) return EResult::NotFound;
        return Deploy(Next,*Record,Order);
    case EEGOrder::Merge:
    {
        auto* To=P.Find(Order.Target);
        return Record && To ? Merge(Next,*Record,*To) : EResult::NotFound;
    }
    default: return EResult::NotFound;
    }
    return EResult::Success;
}
