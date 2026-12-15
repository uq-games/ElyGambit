#pragma once

#include "Data/EGHeroDefinition.h"
#include "Curves/SimpleCurve.h"
#include "Engine/CurveTable.h"
#include "Engine/DataTable.h"

namespace EGFixture
{
    inline FEGUnitStatsRow& Stats(UEGHeroDefinition* Binding)
    {
        const FName RowName(TEXT("Fixture"));
        if (!Binding->UnitData)
        {
            auto* Data = NewObject<UEGHeroDataAsset>(Binding);
            auto* StatsTable = NewObject<UDataTable>(Data);
            StatsTable->RowStruct = FEGUnitStatsRow::StaticStruct();
            StatsTable->AddRow(RowName, FEGUnitStatsRow());
            Data->StatRowHandle.DataTable = StatsTable;
            Data->StatRowHandle.RowName = RowName;
            auto* CurveTable = NewObject<UCurveTable>(Data);
            auto& Curve = CurveTable->AddSimpleCurve(RowName);
            Curve.AddKey(1.f, 0.f);
            Curve.AddKey(1000.f, 999.f);
            auto& Curves = Data->GrowthCurveHandle;
            Curves.Health.CurveTable = CurveTable;
            Curves.Health.RowName = RowName;
            Curves.Attack = Curves.Defense = Curves.Health;
            Binding->UnitData = Data;
        }
        check(Binding->UnitData->GetOuter() == Binding);
        return *Binding->UnitData->StatRowHandle.GetRow<FEGUnitStatsRow>(TEXT("Fixture"));
    }

    inline UEGHeroSkillDefinition& Skill(UEGHeroDefinition* Binding)
    {
        if (!Binding->SkillDefinition) Binding->SkillDefinition = NewObject<UEGHeroSkillDefinition>(Binding);
        return *Binding->SkillDefinition;
    }

    inline UEGHeroPresentationDefinition& Rig(UEGHeroDefinition* Binding)
    {
        if (!Binding->PresentationDefinition) Binding->PresentationDefinition = NewObject<UEGHeroPresentationDefinition>(Binding);
        return *Binding->PresentationDefinition;
    }

    template<typename T> auto& Stats(const T& Ptr) { return Stats(Ptr.Get()); }
    template<typename T> auto& Skill(const T& Ptr) { return Skill(Ptr.Get()); }
    template<typename T> auto& Rig(const T& Ptr) { return Rig(Ptr.Get()); }
}
