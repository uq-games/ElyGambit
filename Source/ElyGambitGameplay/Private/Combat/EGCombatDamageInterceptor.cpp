#include "Combat/EGCombatDamageInterceptor.h"
#include "Board/EGChessUnit.h"

uint64 FEGDamagePipeline::Register(UObject& Listener, int32 Priority, AEGChessUnit& Owner, EEGDamageScope Scope,
								   FGameplayTag Filter)
{
	if (!Cast<IEGCombatDamageInterceptor>(&Listener) || !Owner.IsFighting())
	{
		return 0;
	}
	const uint64 Ticket = ++Sequence;
	Listeners.Add({Ticket, Priority, &Listener, &Owner, Scope, Filter});
	Listeners.StableSort([](const auto& A, const auto& B) { return A.Priority < B.Priority; });
	return Ticket;
}

void FEGDamagePipeline::Remove(uint64 Ticket)
{
	Listeners.RemoveAll([Ticket](const auto& L)
						{ return !L.Object.IsValid() || !L.Owner.IsValid() || L.Ticket == Ticket; });
}

void FEGDamagePipeline::RemoveOwner(AEGChessUnit& Owner)
{
	Listeners.RemoveAll([&Owner](const auto& L)
						{ return !L.Object.IsValid() || !L.Owner.IsValid() || L.Owner.Get() == &Owner; });
}

void FEGDamagePipeline::Reset()
{
	Listeners.Reset();
}

void FEGDamagePipeline::Visit(AEGChessUnit& Source, AEGChessUnit& Target, FGameplayTag Cause,
							  TFunctionRef<void(IEGCombatDamageInterceptor&)> Callback)
{
	const auto Snapshot = Listeners;
	for (const auto& L : Snapshot)
	{
		auto* Owner = L.Owner.Get();
		if (!Owner || !Owner->IsFighting() || Owner->Round() != Target.Round() ||
			(L.Scope == EEGDamageScope::Incoming && Owner != &Target) ||
			(L.Scope == EEGDamageScope::Outgoing && Owner != &Source) ||
			(L.Filter.IsValid() && !Cause.MatchesTag(L.Filter)) ||
			!Listeners.ContainsByPredicate([&](const auto& Entry) { return Entry.Ticket == L.Ticket; }))
		{
			continue;
		}
		if (auto* Interceptor = Cast<IEGCombatDamageInterceptor>(L.Object.Get()))
		{
			Callback(*Interceptor);
		}
	}
}
