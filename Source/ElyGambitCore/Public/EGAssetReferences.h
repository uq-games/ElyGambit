#pragma once

#include "CoreMinimal.h"
#include "UObject/UnrealType.h"

namespace EGAssetReferences
{
	/** Shared by the runtime stream plan and editor validation, including nested containers. */
	ELYGAMBITCORE_API void Collect(const FProperty& Field, const void* Address, TSet<FSoftObjectPath>& Out);
	template <typename T> void CollectStruct(const T& Value, TSet<FSoftObjectPath>& Out)
	{
		for (TFieldIterator<FProperty> It(T::StaticStruct()); It; ++It)
		{
			Collect(**It, It->ContainerPtrToValuePtr<void>(&Value), Out);
		}
	}
} // namespace EGAssetReferences
