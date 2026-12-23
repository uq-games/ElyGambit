#include "Presentation/EGPresentationWorldSubsystem.h"

#include "AbilitySystemGlobals.h"
#include "Board/EGBoardNavigationSubsystem.h"
#include "Board/EGChessBoard.h"
#include "Board/EGChessUnit.h"
#include "Combat/EGBattleSubsystem.h"
#include "EGAbilitySet.h"
#include "EGCardDataAsset.h"
#include "EGStigmataDataAsset.h"
#include "Engine/World.h"
#include "GameplayCueManager.h"
#include "Presentation/EGAudioSubsystem.h"
#include "Presentation/EGAvatarComponent.h"
#include "Presentation/EGBoardFraming.h"
#include "Presentation/EGOpeningDirector.h"
#include "Presentation/EGSettlementDirector.h"
#include "Run/EGEconomySubsystem.h"
#include "Run/EGRunDirectorSubsystem.h"
#include "Run/EGStigmataSubsystem.h"

void UEGPresentationWorldSubsystem::HandleHit(AEGChessUnit& Source, AEGChessUnit& Target,
											  const FEGCombatResolution& Result)
{
	if (Result.Hit() && !Result.bLethal)
	{
		if (auto* View = Target.FindComponentByClass<UEGAvatarComponent>())
		{
			View->React(Result.bHeavy);
		}
	}
}

void UEGPresentationWorldSubsystem::RewardCue(FName Id, float Strength, bool bImpression)
{
	const auto* Reward = Director->Run() ? Director->Run()->Reward(Id) : nullptr;
	const auto* Set = Reward ? Reward->GrantedAbilitySet.Get() : nullptr;
	auto* Cues = UAbilitySystemGlobals::Get().GetGameplayCueManager();
	if (!Set || !Cues || !Grid.IsValid())
	{
		return;
	}
	const auto Tag = Set->Cues.FindRef(TEXT("Trigger"));
	if (!Tag.IsValid())
	{
		return;
	}
	auto Play = [&](AActor* Actor, FVector Point)
	{
		FGameplayCueParameters Params;
		Params.Instigator = Actor;
		Params.EffectCauser = Actor;
		Params.Location = Point;
		Params.RawMagnitude = Strength;
		if (bImpression)
		{
			Params.SourceObject = Reward;
		}
		Cues->HandleGameplayCue(Actor, Tag, EGameplayCueEvent::Executed, Params);
	};
	if (bImpression)
	{
		// One shared mark in open space between the armies, even with an empty party.
		const auto* Nav = GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>();
		const auto* Formation = Director->Run()->Formation(Director->Stage());
		auto Occupied = [Nav, Formation](FIntPoint C)
		{
			return (Nav && Nav->Occupant(C).IsValid()) ||
				   (Formation && (Formation->Extra.Cell == C ||
								  Formation->Enemies.ContainsByPredicate([C](const FEGEncounterPosition& Enemy)
																		 { return C == Enemy.Cell; })));
		};
		const auto Cell = FEGBoardFraming::ImprintCell(Grid->Columns, Grid->Rows, Grid->PlayerRows, Occupied);
		const FIntPoint Far(Cell.X, Cell.Y + 1);
		// Back-row floating characters can project their vitals two cells ahead.
		const FVector Point = Grid->CellToWorld(Cell);
		Play(Grid.Get(), Grid->IsCell(Far) && !Occupied(Far) ? FMath::Lerp(Point, Grid->CellToWorld(Far), .72) : Point);
		if (Audio)
		{
			Audio->PlayUI(TEXT("StigmaLand"));
		}
		return;
	}
	if (Reward->Grant == EEGRunGrant::Currency || Strength < 0.f)
	{
		if (Audio)
		{
			Audio->PlayUI(TEXT("Sell"));
		}
		Play(Grid.Get(), Grid->CellToWorld({6, 0}));
		return;
	}
	bool bFound = false;
	auto* Trade = GetWorld()->GetSubsystem<UEGEconomySubsystem>();
	for (const auto& Record : Trade->Party().Records)
	{
		if (!Record.IsDeployed() ||
			(Reward->Grant == EEGRunGrant::Promote && Record.BaseCard != Reward->GrantCard.Get()))
		{
			continue;
		}
		if (auto* Unit = Trade->Unit(Record.Id))
		{
			Play(Unit, Unit->GroundPosition());
			bFound = true;
		}
	}
	if (!bFound && Reward->RouteType == EEGRewardType::Route)
	{
		Play(Grid.Get(), Grid->CellToWorld({3, 1}));
	}
}

void UEGPresentationWorldSubsystem::ShopEvent(int64, EEGOrder Order)
{
	if (!bClosed && Director && Order == EEGOrder::Refresh)
	{
		const auto& Savings = GetWorld()->GetSubsystem<UEGStigmataSubsystem>()->Read().RefreshSavings;
		for (const auto& Pair : Savings)
		{
			if (Pair.Value > LastSavings.FindRef(Pair.Key))
			{
				RewardCue(Pair.Key, -1.f);
			}
		}
		LastSavings = Savings;
	}
}

void UEGPresentationWorldSubsystem::UpdateRewards(EEGRunPhase Previous, EEGRunPhase Next)
{
	const auto& Rewards = GetWorld()->GetSubsystem<UEGStigmataSubsystem>()->Read();
	if (Next == EEGRunPhase::Preparation)
	{
		LastSavings = Rewards.RefreshSavings;
		if (Previous == EEGRunPhase::Reward)
		{
			const FName Id =
				Rewards.Route.IsNone() && !Rewards.Acquired.IsEmpty() ? Rewards.Acquired.Last() : Rewards.Route;
			if (Director->Run()->Reward(Id))
			{
				// Let CommonUI apply the modal pop before the first visible frame.
				PendingImpression = Id;
				ImpressionFrame = GFrameCounter;
			}
		}
	}
	if (Next == EEGRunPhase::Combat && !Rewards.Route.IsNone())
	{
		const auto* Route = Director->Run()->Reward(Rewards.Route);
		if (Route && Route->Scope == EEGRewardScope::ClaimOnly)
		{
			RewardCue(Rewards.Route, 1.f);
		}
	}
	if (Next == EEGRunPhase::Settlement)
	{
		for (const auto& Pair : Director->Settlement().BonusGold)
		{
			if (const auto* Data = Director->Run()->Reward(Pair.Key); Data && Data->RouteType == EEGRewardType::Bond)
			{
				RewardCue(Pair.Key, -1.f);
			}
		}
	}
}

void UEGPresentationWorldSubsystem::PhaseChanged(EEGRunPhase Previous, EEGRunPhase Next)
{
	if (bClosed || !Director || Director->Phase() != Next || !Director->Run())
	{
		return;
	}
	PendingImpression = NAME_None;
	if (Next == EEGRunPhase::Loading)
	{
		if (Current != EEGSceneState::Menu)
		{
			ResetStage();
		}
		OpeningRun = Director->RunId();
		Publish(EEGSceneState::Loading);
		if (Opening && Grid.IsValid())
		{
			StartOrbit(OpeningRun);
		}
		return;
	}
	if (Previous == EEGRunPhase::Settlement && IsValid(Masters))
	{
		Masters->Stop();
	}
	UpdateRewards(Previous, Next);
	switch (Next)
	{
		case EEGRunPhase::Preparation:
		case EEGRunPhase::Reward:
			if (Audio)
			{
				Audio->SetMusic(TEXT("Preparation"));
			}
			Publish(EEGSceneState::Board);
			break;
		case EEGRunPhase::Combat:
			if (Audio)
			{
				if (Director->Stage() == UEGRunDataAsset::StageCount)
				{
					Audio->SetMusic(TEXT("Boss"));
				}
				else
				{
					Audio->SetMusic(TEXT("CombatIntro"), TEXT("Battle"));
				}
			}
			Publish(EEGSceneState::Board);
			break;
		case EEGRunPhase::Settlement:
			if (Audio)
			{
				Audio->StopCombat();
				Audio->SetMusic(NAME_None);
			}
			Publish(EEGSceneState::Showdown);
			if (!IsValid(Masters) || !Masters->Play(Director->Settlement()))
			{
				UE_LOG(LogTemp, Error, TEXT("Invalid settlement sequence for stage %d"), Director->Stage());
			}
			break;
		case EEGRunPhase::Finished:
			// The last receipt is authoritative. Open its result in this event,
			// including on a successful retry, without taking over the camera.
			if (Audio)
			{
				Audio->SetMusic(Director->Won() ? TEXT("Victory") : TEXT("Defeat"));
			}
			Publish(EEGSceneState::Board);
			break;
		default:
			break;
	}
}
