#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/EGContractWorld.h"
#include "Misc/Crc.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGRewardDrawContract, "ElyGambit.Contract.Run.RewardDrawReplay",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGRewardDrawContract::RunTest(const FString&)
{
	FEGContractWorld F;
	if (!TestTrue(TEXT("Campaign with starting hand"), F.Init()))
	{
		return false;
	}
	const auto& Campaign = *F.Campaign;
	const auto RunId = F.Director->RunId();
	const auto& Hand = F.Economy->Party().Records;
	if (!TestTrue(TEXT("Two initial cards"), Hand.Num() >= 2))
	{
		return false;
	}
	const FGuid Starters[] = {Hand[0].Id, Hand[1].Id};
	uint32 Digest = 0;
	int32 Count = 0;
	for (int32 Deployed = 0; Deployed <= 2; ++Deployed)
	{
		if (Deployed && !TestTrue(TEXT("Deploy"), F.Deploy(Starters[Deployed - 1], {Deployed, 1})))
		{
			return false;
		}
		const auto& Party = F.Economy->Party();
		for (int32 Seed = 0; Seed < 256; ++Seed)
		{
			FEGStigmataSnapshot State;
			State.Random.Initialize(Seed);
			for (const int32 Stage : {2, 4, 6})
			{
				auto Copy = State;
				FEGRewardOffer Offer, Replay;
				if (!TestTrue(TEXT("Draw and replay"),
							  UEGStigmataSubsystem::Draw(Campaign, Party, Stage, RunId, State, Offer) &&
								  UEGStigmataSubsystem::Draw(Campaign, Party, Stage, RunId, Copy, Replay)))
				{
					return false;
				}
				const int32 Stream = State.Random.GetCurrentSeed();
				const bool bRoute = Stage == 6;
				if (!TestTrue(TEXT("Three distinct, reproducible options"),
							  Offer.Ids.Num() == 3 && Offer.Ids == Replay.Ids &&
								  Stream == Copy.Random.GetCurrentSeed() && Offer.RunId == RunId &&
								  Offer.Stage == Stage && Offer.bRoutes == bRoute && Offer.Ids[0] != Offer.Ids[1] &&
								  Offer.Ids[1] != Offer.Ids[2] && Offer.Ids[0] != Offer.Ids[2]))
				{
					return false;
				}
				int32 Effective = 0;
				for (const auto Id : Offer.Ids)
				{
					const auto* Data = Campaign.Reward(Id);
					if (!TestTrue(TEXT("Eligible and not owned"),
								  Data && !State.Owns(Id) && (Data->RouteType == EEGRewardType::Route) == bRoute))
					{
						return false;
					}
					if (UEGStigmataSubsystem::IsEffective(*Data, Party))
					{
						++Effective;
					}
					Digest = FCrc::StrCrc32(*Id.ToString(), Digest);
				}
				if (bRoute)
				{
					TestTrue(TEXT("Final route order"), Offer.Ids == Campaign.RewardIds(true));
				}
				else
				{
					if (!TestTrue(TEXT("At least two immediately effective options"), Effective >= 2))
					{
						return false;
					}
					State.Acquired.Add(Offer.Ids[Seed % 3]);
				}
				Digest = FCrc::MemCrc32(&Stream, sizeof(Stream), Digest);
				++Count;
			}
		}
	}

	// A failed draw cannot consume the stream or partially publish an offer.
	FEGStigmataSnapshot Exhausted;
	Exhausted.Random.Initialize(721);
	Exhausted.Acquired = Campaign.RewardIds(false);
	FEGRewardOffer Unchanged;
	Unchanged.Stage = 91;
	TestFalse(TEXT("No remaining signets"),
			  UEGStigmataSubsystem::Draw(Campaign, F.Economy->Party(), 4, RunId, Exhausted, Unchanged));
	TestTrue(TEXT("Failed draw is atomic"), Unchanged.Stage == 91 && Exhausted.Random.GetCurrentSeed() == 721);
	AddInfo(FString::Printf(TEXT("EG offer replay count=%d digest=%08x"), Count, Digest));
	return true;
}
#endif
