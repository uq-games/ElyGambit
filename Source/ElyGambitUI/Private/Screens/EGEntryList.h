#pragma once

#include "Components/DynamicEntryBox.h"

namespace EGEntryList
{
	// The slot at each retained index stays attached. Always rebind its data:
	// an unchanged portrait can still carry a new order revision or imprint.
	template <class TEntry, class TItem>
	void Present(UDynamicEntryBox* List, const TArray<TItem>& Items)
	{
		if (!List)
		{
			return;
		}
		const auto& Entries = List->GetAllEntries();
		if (Items.IsEmpty() && !Entries.IsEmpty())
		{
			List->Reset();
			return;
		}
		for (int32 I = Entries.Num() - 1; I >= Items.Num(); --I)
		{
			List->RemoveEntry(Entries[I]);
		}
		for (int32 I = Entries.Num(); I < Items.Num(); ++I)
		{
			if (!ensure(List->CreateEntry<TEntry>()))
			{
				return;
			}
		}
		for (int32 I = 0; I < Items.Num(); ++I)
		{
			CastChecked<TEntry>(Entries[I])->Present(Items[I]);
		}
	}
} // namespace EGEntryList
