#include "Run/EGRunResourceSubsystem.h"

#include "EGAbilitySet.h"
#include "EGGameConfigDataAsset.h"
#include "EGGameplayTags.h"
#include "EGHeroDataAsset.h"
#include "EGStigmataDataAsset.h"
#include "EGRunDataAsset.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"

bool UEGRunResourceSubsystem::Request(const UEGRunDataAsset& Run, FEGResourcesReady Ready, bool bBlocking)
{
	Release();
	if (!UAssetManager::IsInitialized() || !Ready.IsBound())
	{
		return false;
	}
	auto& Assets = UAssetManager::Get();
	TSet<FSoftObjectPath> Paths;
	Paths.Add(FSoftObjectPath(&Run));
	// Pin gameplay forms and grants before resolving options. Rigs are streamed separately by the view.
	for (FName Type : {FName(TEXT("Hero")), FName(TEXT("Card")), FName(TEXT("AbilitySet")), FName(TEXT("Stigmata"))})
	{
		TArray<FPrimaryAssetId> Ids;
		Assets.GetPrimaryAssetIdList(Type, Ids);
		if (Ids.IsEmpty())
		{
			return false;
		}
		for (const auto& Id : Ids)
		{
			Paths.Add(Assets.GetPrimaryAssetPath(Id));
		}
	}
	Required = Paths.Array();
	const auto Ticket = Generation;
	Completion = MoveTemp(Ready);
	auto& Stream = Assets.GetStreamableManager();
	Catalog = Stream.RequestAsyncLoad(
		Required, FStreamableDelegate::CreateUObject(this, &UEGRunResourceSubsystem::Complete, Ticket),
		FStreamableManager::AsyncLoadHighPriority);
	if (!Catalog)
	{
		Completion.Unbind();
		return false;
	}
	if (bBlocking)
	{
		auto Handle = Catalog;
		Handle->WaitUntilComplete();
		Complete(Ticket);
	}
	return true;
}

void UEGRunResourceSubsystem::Complete(uint64 RequestId)
{
	if (RequestId != Generation || !Completion.IsBound() || !GetWorld() || GetWorld()->bIsTearingDown)
	{
		return;
	}
	bReady = true;
	for (const auto& Path : Required)
	{
		const UObject* Object = Path.ResolveObject();
		bool bValid = Object != nullptr;
		if (const auto* Grant = Cast<UEGAbilitySet>(Object))
		{
			FString Error;
			bValid = Grant->Validate(Error);
			if (!bValid)
			{
				UE_LOG(LogTemp, Error, TEXT("Invalid ability set %s: %s"), *Grant->GetName(), *Error);
			}
		}
		else if (const auto* Form = Cast<UEGHeroDataAsset>(Object))
		{
			const auto* Set = Form->AbilitySet.Get();
			bValid = Set && Set->SourceTag == Form->HeroTag && Set->HasDomain(EEGGrantDomain::Combat) &&
					 !Set->HasDomain(EEGGrantDomain::Claim);
		}
		else if (const auto* Reward = Cast<UEGStigmataDataAsset>(Object))
		{
			const auto* Set = Reward->GrantedAbilitySet.Get();
			bValid = Set && Set->SourceTag == Reward->StigmataTag &&
					 Set->HasDomain(EEGGrantDomain::Claim) == (Reward->Grant != EEGRunGrant::None) &&
					 Set->HasDomain(EEGGrantDomain::Combat) == (Reward->Scope != EEGRewardScope::ClaimOnly);
			if (bValid && Reward->Grant != EEGRunGrant::None)
			{
				int32 Claims = 0;
				for (const auto& Entry : Set->Abilities)
				{
					if (Entry.InputTag != EGTags::AbilityClaim)
					{
						continue;
					}
					++Claims;
					bValid &= Entry.bActivateOnGrant;
				}
				bValid = bValid && Claims == 1;
			}
		}
		if (bValid)
		{
			continue;
		}
		UE_LOG(LogTemp, Error, TEXT("Required primary asset unresolved or inconsistent: %s"), *Path.ToString());
		bReady = false;
	}
	auto Handler = MoveTemp(Completion);
	Completion.Unbind();
	Handler.ExecuteIfBound(bReady);
}

bool UEGRunResourceSubsystem::Pin(const TArray<FSoftObjectPath>& Paths, FSimpleDelegate Loaded, bool bTitle)
{
	if (Paths.IsEmpty())
	{
		Loaded.ExecuteIfBound();
		return true;
	}
	const auto Ticket = Generation;
	auto Callback =
		FStreamableDelegate::CreateWeakLambda(this,
											  [this, Ticket, Loaded]()
											  {
												  if (Generation == Ticket && GetWorld() && !GetWorld()->bIsTearingDown)
												  {
													  Loaded.ExecuteIfBound();
												  }
											  });
	if (auto Handle = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths, MoveTemp(Callback)))
	{
		(bTitle ? TitlePins : Pinned).Add(Handle);
		return true;
	}
	return false;
}

float UEGRunResourceSubsystem::Progress() const
{
	// The primary catalog resolves the soft paths for the much larger rig/FX batch.
	if (!Catalog)
	{
		return TitlePins.IsEmpty() ? 0.f
								   : (TitlePins.Num() > 1 ? .1f : 0.f) +
										 (TitlePins.Num() > 1 ? .9f : .1f) * TitlePins.Last()->GetProgress();
	}
	if (Pinned.IsEmpty())
	{
		return .05f * Catalog->GetProgress();
	}
	float Total = 0.f;
	for (const auto& Handle : Pinned)
	{
		Total += Handle->GetProgress();
	}
	return .05f + .85f * (Total / Pinned.Num()) + .1f * PreparationProgress;
}

void UEGRunResourceSubsystem::Release()
{
	++Generation;
	PreparationProgress = 1.f;
	bReady = false;
	Completion.Unbind();
	if (Catalog)
	{
		Catalog->CancelHandle();
	}
	Catalog.Reset();
	for (auto& Handle : Pinned)
	{
		if (Handle)
		{
			Handle->CancelHandle();
		}
	}
	Pinned.Reset();
	Required.Reset();
}

void UEGRunResourceSubsystem::Deinitialize()
{
	Release();
	for (const auto& Handle : TitlePins)
	{
		Handle->CancelHandle();
	}
	TitlePins.Reset();
	Super::Deinitialize();
}
