#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/EGContractWorld.h"
#include "Board/EGUnitSpawnBatch.h"
#include "AbilitySystemComponent.h"
#include "Actor/EGBoardORCA.h"
#include "Combat/EGUnitAIComponent.h"
#include "EGGameplayTags.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGGridContract, "ElyGambit.Contract.Board.GeometryAndPath",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGGridContract::RunTest(const FString&)
{
	FEGContractWorld F;
	if (!TestTrue(TEXT("One registered board"), F.Init()))
	{
		return false;
	}
	F.Grid->SetActorLocationAndRotation({220., -39., 17.}, FRotator(0., -36., 0.));
	int32 Deployment = 0;
	for (int32 X = 0; X < 7; ++X)
	{
		for (int32 Y = 0; Y < 7; ++Y)
		{
			const FIntPoint Cell(X, Y);
			FIntPoint Found;
			const auto Center = F.Grid->CellToWorld(Cell);
			TestTrue(TEXT("Transformed row/column round-trip"), F.Grid->WorldToCell(Center, Found) && Found == Cell);
			TestTrue(TEXT("Cursor ray on board"),
					 F.Grid->ProjectRay(Center + FVector(0, 0, 100.), FVector(0, 0, -1.), Found) && Found == Cell);
			const FVector Offset = Center + F.Grid->GetActorRightVector() * (F.Grid->CellDepth * .28);
			FVector Hit;
			TestTrue(TEXT("Continuous intersection within a cell"),
					 F.Grid->ProjectRay(Offset + FVector(0, 0, 100.), FVector(0, 0, -1.), Found, &Hit) &&
						 Found == Cell && Hit.Equals(Offset, .001) && !Hit.Equals(Center));
			Deployment += F.Grid->CanDeploy(Cell) ? 1 : 0;
		}
	}
	TestEqual(TEXT("Friendly three rows only"), Deployment, 21);
	TestEqual(TEXT("Complete centred footprint"), F.Grid->Footprint({2, 1}, {3, 3}).Num(), 9);
	TestTrue(TEXT("Reject cropped footprint"), F.Grid->Footprint({0, 0}, {3, 3}).IsEmpty());
	FIntPoint Outside;
	TestFalse(TEXT("Half-open edge outside"), F.Grid->WorldToCell(F.Grid->CellToWorld({7, 3}), Outside));
	TArray<FIntPoint> Path;
	TestTrue(TEXT("Straight diagonal"), F.Nav->FindPath({0, 0}, {6, 6}, {}, Path) && Path.Num() == 6);
	TSet<FIntPoint> Obstacle = {{1, 0}, {1, 1}, {1, 2}};
	if (!TestTrue(TEXT("Detour"), F.Nav->FindPath({0, 0}, {3, 0}, Obstacle, Path) && Path.Num() > 3))
	{
		return false;
	}
	for (auto Cell : Path)
	{
		TestFalse(TEXT("Path never crosses an obstacle"), Obstacle.Contains(Cell));
	}
	TestEqual(TEXT("Ends at requested cell"), Path.Last(), FIntPoint(3, 0));
	Obstacle.Add({0, 1});
	TestFalse(TEXT("No diagonal corner cutting"), F.Nav->FindPath({0, 0}, {2, 2}, Obstacle, Path));
	TestTrue(TEXT("Failure clears earlier route"), Path.IsEmpty());
	TestFalse(TEXT("Cannot start off-board"), F.Nav->FindPath({-1, 0}, {6, 5}, {}, Path));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGAvatarContract, "ElyGambit.Contract.Board.SharedAvatarAndRoundCleanup",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGAvatarContract::RunTest(const FString&)
{
	FEGContractWorld F;
	if (!TestTrue(TEXT("Deployment"), F.Opening()))
	{
		return false;
	}
	if (!TestTrue(TEXT("Opponent present in planning"), F.Battle->PreviewUnits().Num() > 0))
	{
		return false;
	}
	TWeakObjectPtr<AEGChessUnit> Enemy = F.Battle->PreviewUnits()[0];
	const auto EnemyId = Enemy->Id();
	TestTrue(TEXT("Preview has no live abilities, combat participation or collision reservations"),
			 Enemy->Team() == EEGTeam::Enemies && !Enemy->IsHidden() && !Enemy->IsFighting() &&
				 Enemy->GetAbilitySystemComponent()->GetActivatableAbilities().IsEmpty() &&
				 F.Battle->Units().IsEmpty() && F.Nav->AgentCount() == 0 && F.Nav->Reservations() == 0);
	auto* Ally = F.Economy->BoardUnits()[0];
	auto* ASC = Ally->GetAbilitySystemComponent();
	const auto Home = Ally->GroundPosition();
	const auto Id = Ally->Id();
	TestFalse(TEXT("No combat AI during planning"), Ally->Brain()->IsActive());
	if (!TestTrue(TEXT("First combat"), F.Director->BeginCombat()))
	{
		return false;
	}
	TestTrue(TEXT("Active opponent is the previewed avatar with its original identity"),
			 F.Battle->PreviewUnits().IsEmpty() && Enemy.IsValid() && F.Battle->FindUnit(EnemyId) == Enemy.Get() &&
				 Enemy->IsFighting());
	const auto Round = F.Battle->RoundId();
	TestTrue(TEXT("Single avatar and ASC"), Ally == F.Battle->FindUnit(Id) && ASC == Ally->GetAbilitySystemComponent());
	TestTrue(TEXT("Local owner and avatar"),
			 ASC->GetOwnerActor() == Ally && ASC->GetAvatarActor() == Ally && !ASC->GetIsReplicated());
	TestTrue(TEXT("Combat state and AI active"),
			 Ally->IsFighting() && Ally->Brain()->IsActive() && ASC->HasMatchingGameplayTag(EGTags::Combat));
	TestFalse(TEXT("No duplicate round"), F.Director->BeginCombat());
	TestTrue(TEXT("Live board locked"),
			 F.Economy->Execute(F.Economy->NewOrder(EEGOrder::Withdraw, Ally->Id())) == EEGOrderResult::WrongPhase);
	auto* Other = F.Economy->BoardUnits()[1];
	TestTrue(TEXT("First claimant succeeds"), F.Nav->Reserve(*Ally, {3, 3}));
	TestFalse(TEXT("No double reservation"), F.Nav->Reserve(*Other, {3, 3}));
	F.Nav->MoveTo(*Ally, F.Grid->CellToWorld({3, 3}));
	for (int32 N = 0; N < 8; ++N)
	{
		F.Nav->Tick(.02f);
	}
	TestTrue(TEXT("Navigation advances pawn"), FVector::Dist2D(Ally->GroundPosition(), Home) > 5.);
	TestFalse(TEXT("Stale event cannot eliminate new avatar"), F.ExecuteHit(*Ally, FGuid::NewGuid()));
	TestTrue(TEXT("Round-checked death"), F.ExecuteHit(*Ally, Round));
	TestFalse(TEXT("No double death"), F.ExecuteHit(*Ally, Round));
	TestFalse(TEXT("Dead unit cannot act"), Ally->Brain()->IsActive());
	TestTrue(TEXT("Dead unit releases claim"), F.Nav->Reserve(*Other, {3, 3}));
	TestTrue(TEXT("Settle defeat"), F.Director->Concede());
	TestFalse(TEXT("Conceding never replays an earlier death"), F.Director->Settlement().bFinalElimination);
	TestTrue(TEXT("Same instance in settlement"), Ally->Mode() == EEGUnitMode::Settlement && !Ally->Round().IsValid());
	TestTrue(TEXT("End settlement"), F.Director->FinishSettlement(Round));
	TestFalse(TEXT("Receipt consumed once"), F.Director->FinishSettlement(Round));
	TestTrue(TEXT("Same fallen avatar restored"),
			 F.Economy->Unit(Id) == Ally && Ally->Mode() == EEGUnitMode::Preparation && !Ally->IsEliminated() &&
				 Home.Equals(Ally->GroundPosition(), .1f));
	TestTrue(TEXT("Combat tags cleared"),
			 !ASC->HasMatchingGameplayTag(EGTags::Dead) && !ASC->HasMatchingGameplayTag(EGTags::Combat));
	TestEqual(TEXT("All agents released"), F.Nav->AgentCount(), 0);
	TestEqual(TEXT("No leaked destinations"), F.Nav->Reservations(), 0);
	TestTrue(TEXT("Previous enemy released before next formation"),
			 !Enemy.IsValid() && F.Battle->PreviewUnits().Num() > 0);
	TestTrue(TEXT("Battle is empty"), F.Battle->Units().IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGAvoidanceContract, "ElyGambit.Contract.Board.HeadOnAvoidance",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGAvoidanceContract::RunTest(const FString&)
{
	TArray<FEGORCAAgent> Agents;
	Agents.SetNum(2);
	Agents[0].Position = {-520., -14.};
	Agents[1].Position = {520., 14.};
	constexpr double Dt = 1. / 60.;
	double Closest = DBL_MAX;
	for (int32 I = 0; I < 230; ++I)
	{
		for (int32 Side = 0; Side < 2; ++Side)
		{
			Agents[Side].TieBreakerId = Side + 1;
			Agents[Side].Radius = 80.;
			Agents[Side].MaxSpeed = 435.;
			Agents[Side].PreferredVelocity = FVector2D(Side == 0 ? 435. : -435., 0.);
		}
		TArray<FVector2D> Step;
		EGBoardORCA::ComputeVelocities(Agents, {}, Dt, Step);
		if (Step.Num() != 2)
		{
			return false;
		}
		for (int32 Side = 0; Side < 2; ++Side)
		{
			Agents[Side].Velocity = Step[Side];
			Agents[Side].Position += Step[Side] * Dt;
		}
		Closest = FMath::Min(Closest, (Agents[0].Position - Agents[1].Position).Size());
	}
	TestTrue(TEXT("Measured separation respects combined radii"), Closest > 159.5);
	TestTrue(TEXT("Both agents complete the pass"), Agents[0].Position.X > 460 && Agents[1].Position.X < -460);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGDeviceContract, "ElyGambit.Contract.Board.CompositeDeployment",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGDeviceContract::RunTest(const FString&)
{
	FEGContractWorld F;
	auto* Run = EGGameData::Campaign();
	if (!Run)
	{
		return false;
	}
	int32 Chosen = INDEX_NONE;
	for (int32 Seed = 0; Seed < 1000; ++Seed)
	{
		FEGInventory State;
		if (!UEGEconomySubsystem::PlanOpening(*Run, Seed, 6, State))
		{
			return false;
		}
		if (State.Party.Records[1].Hero()->DeviceOffsets.Num() == 2)
		{
			Chosen = Seed;
			break;
		}
	}
	if (!TestTrue(TEXT("Device offer"), Chosen != INDEX_NONE && F.Init(Chosen)))
	{
		return false;
	}
	const auto Owner = F.Economy->Party().Records[1].Id;
	if (!TestTrue(TEXT("Auto-layout at corner"), F.Deploy(Owner, {0, 0})))
	{
		return false;
	}
	auto* Entry = F.Roster->Find(Owner);
	TestEqual(TEXT("One population"), F.Economy->Party().Count(EEGLocation::Board), 1);
	if (!TestTrue(TEXT("Pilot and two devices"),
				  Entry && Entry->Devices.Num() == 2 && F.Economy->BoardUnits().Num() == 3))
	{
		return false;
	}
	for (const auto& Part : Entry->Devices)
	{
		TestEqual(TEXT("Group owns every device cell"), F.Nav->Occupant(Part.Cell), Owner);
	}
	auto Part = F.Economy->NewOrder(EEGOrder::Move, Owner);
	Part.Part = 1;
	Part.Cell = {6, 2};
	TestTrue(TEXT("Move one device"), F.Economy->Execute(Part) == EEGOrderResult::Success);
	TestEqual(TEXT("Device destination"), F.Nav->Occupant(Part.Cell), Owner);
	TestTrue(TEXT("Withdraw whole group"),
			 F.Economy->Execute(F.Economy->NewOrder(EEGOrder::Withdraw, Owner)) == EEGOrderResult::Success);
	TestTrue(TEXT("No orphan parts"), F.Economy->BoardUnits().IsEmpty() && !F.Nav->Occupant(Part.Cell).IsValid());
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGSpawnRollbackContract, "ElyGambit.Contract.Board.SpawnRollback",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGSpawnRollbackContract::RunTest(const FString&)
{
	FEGContractWorld F;
	if (!TestTrue(TEXT("Live formation"), F.Opening()))
	{
		return false;
	}
	const FGuid Id = F.Economy->Party().Records[0].Id;
	auto* Original = F.Economy->Unit(Id);
	if (!TestNotNull(TEXT("Existing avatar"), Original))
	{
		return false;
	}

	auto Spec = Original->Spec();
	const auto Cell = Spec.Cell;
	const auto Revision = F.Economy->Revision();
	TWeakObjectPtr<AEGChessUnit> Staged;
	Spec.Id = Spec.CreditId = FGuid::NewGuid();
	Spec.Cell = {0, 0};
	{
		FEGUnitSpawnBatch Batch(*F.Grid);
		Staged = Batch.Spawn(Spec);
		TestTrue(TEXT("Unpublished actor stays hidden and transient"),
				 Staged.IsValid() && Staged->IsHidden() && Staged->HasAnyFlags(RF_Transient));
		Spec.Cell = {-1, -1};
		TestNull(TEXT("Reject an invalid second actor"), Batch.Spawn(Spec));
	}
	TestFalse(TEXT("The failed batch discards its first actor"), Staged.IsValid());
	TestTrue(TEXT("No roster, occupancy or actor mutation"), F.Economy->Revision() == Revision &&
																 F.Economy->Unit(Id) == Original &&
																 F.Nav->Occupant(Cell) == Id && IsValid(Original));
	return true;
}
#endif
