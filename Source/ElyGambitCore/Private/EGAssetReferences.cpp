#include "EGAssetReferences.h"
#include "UObject/UnrealType.h"

namespace EGAssetReferences
{
    // Includes soft references inside audio banks, attachments, clip arrays and map values.
    void Collect(const FProperty& Field, const void* Address, TSet<FSoftObjectPath>& References)
    {
        if (const auto* Soft = CastField<FSoftObjectProperty>(&Field))
        {
            const auto Path = Soft->GetPropertyValue(Address).ToSoftObjectPath();
            if (!Path.IsNull()) References.Add(Path);
        }
        else if (const auto* Struct = CastField<FStructProperty>(&Field))
        {
            for (TFieldIterator<FProperty> Child(Struct->Struct); Child; ++Child)
            {
                Collect(**Child, Child->ContainerPtrToValuePtr<void>(Address), References);
            }
        }
        else if (const auto* Array = CastField<FArrayProperty>(&Field))
        {
            FScriptArrayHelper Helper(Array, Address);
            for (int32 Index = 0; Index < Helper.Num(); ++Index)
                Collect(*Array->Inner, Helper.GetRawPtr(Index), References);
        }
        else if (const auto* Map = CastField<FMapProperty>(&Field))
        {
            FScriptMapHelper Helper(Map, Address);
            for (int32 Index = 0; Index < Helper.GetMaxIndex(); ++Index)
                if (Helper.IsValidIndex(Index)) Collect(*Map->ValueProp, Helper.GetValuePtr(Index), References);
        }
    }
}
