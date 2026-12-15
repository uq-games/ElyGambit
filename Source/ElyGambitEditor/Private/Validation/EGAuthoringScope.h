#pragma once
#include "CoreMinimal.h"
#include "Misc/ConfigCacheIni.h"

namespace EGAuthoringScope
{
    /** An absent allow-list entry must not match every package prefix. */
    inline FString Get(const TCHAR* Key)
    {
        FString Value;
        if (GConfig && GConfig->GetString(TEXT("ElyGambit.AuthoringScope"), Key, Value, GEditorIni)
            && Value.Len() > 1 && Value.StartsWith(TEXT("/")) && !Value.Contains(TEXT(".."))) return Value;
        return TEXT("<unconfigured authoring scope>");
    }
}
