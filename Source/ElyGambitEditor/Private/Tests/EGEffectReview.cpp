#if WITH_DEV_AUTOMATION_TESTS

#include "EGEffectReview.h"
#include "Engine/World.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"

#include "Tests/EGAbilityFixture.h"
#include "Abilities/GA_VillV.h"
#include "Abilities/EGBossPhaseComponent.h"
#include "EGHeroDataAsset.h"
#include "GAS/EGAttributeSet.h"
#include "Board/EGBoardNavigationSubsystem.h"
#include "Board/EGChessBoard.h"
#include "Animation/AnimMontage.h"
#include "Presentation/EGCombatCue.h"
#include "Components/SkeletalMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "Combat/EGCombatObject.h"
#include "GAS/EGCombatEffects.h"
#include "NiagaraSystem.h"
#include "NiagaraSimCache.h"
#include "NiagaraSimCacheCapture.h"
#include "UObject/StrongObjectPtr.h"
#include "GameFramework/WorldSettings.h"

namespace
{
	// Inspect a real CPU frame through the Niagara sim-cache API. Advancing the
	// simulation here would move the effect relative to the gameplay capture.
	void InspectFlightFrame(FAutomationTestBase& Test, UNiagaraComponent& Component, const FString& Label, bool bReadParticles)
	{
		bool bFlight = false;
		const FVector Heading = Component.GetVariableVec3(TEXT("User.Flight"), bFlight);
		if (!bFlight) return;
		int32 Solids = 0;
		for (const USceneComponent* Child : Component.GetAttachChildren())
		{
			const auto* Mesh = Cast<UStaticMeshComponent>(Child);
			if (!Mesh) continue;
			++Solids;
			Test.TestTrue(*(Label + TEXT(" transient unlit prop")),
						  Mesh->GetStaticMesh() && Mesh->IsRegistered() && Mesh->IsVisible() &&
						  !Mesh->GetIsReplicated() && !Mesh->GetGenerateOverlapEvents() && !Mesh->IsCollisionEnabled() &&
						  !Mesh->CanEverAffectNavigation() && Mesh->HasAnyFlags(RF_Transient));
			const bool bDisc = Label.Contains(TEXT("Pardo"));
			const auto Basis = bDisc ? Mesh->GetUpVector() : Mesh->GetForwardVector();
			const auto Expected = bDisc ? Heading.ToOrientationQuat().GetUpVector() : Heading;
			const double Aligned = FVector::DotProduct(Basis, Expected);
			const double Offset = FVector::Distance(Mesh->GetComponentLocation(), Component.GetComponentLocation());
			Test.TestTrue(*(Label + TEXT(" physical prop travels with the simulated axis")), Aligned > .999 && Offset < .01);
			const bool bThunder = Label.Contains(TEXT("_Aponia_"));
			const bool bPaint = Label.Contains(TEXT("_Griseo_"));
			if (Mesh->GetStaticMesh() && (bThunder || bPaint || Label.Contains(TEXT("_Eden_"))))
			{
				const auto* Grid = Component.GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->Board();
				const FVector Extent = Mesh->GetComponentScale() * Mesh->GetStaticMesh()->GetBounds().BoxExtent;
				const FVector At = Mesh->GetComponentLocation();
				const double Floor = Grid ? Grid->CellToWorld({3, 3}).Z : -10000.;
				const double Base = At.Z - Extent.Z - Floor;
				const auto* PC = Mesh->GetWorld()->GetFirstPlayerController();
				FVector2D Root(-1., -1.), Tip(-1., -1.);
				Test.TestTrue(*(Label + TEXT(" projected root and growing tip")), PC &&
							  PC->ProjectWorldLocationToScreen(At - Heading * Extent.X, Root) &&
							  PC->ProjectWorldLocationToScreen(At + Heading * Extent.X, Tip));
				Test.TestTrue(*(Label + TEXT(" finite stroke length")), Extent.X > 0. && Extent.X <= 625.01);
				if (bThunder) Test.TestTrue(*(Label + TEXT(" vertical downstrike")),
									   Heading.Equals(FVector::DownVector, .001) && Tip.Y > Root.Y);
				if (bPaint) Test.TestTrue(*(Label + TEXT(" horizontal, raised pigment")), Grid &&
									 Mesh->GetUpVector().Z > .9999 && FMath::Abs(Heading.Z) < .001 &&
									 Base > 0. && At.Z - Floor < 40.);
				Test.AddInfo(FString::Printf(TEXT("FX stroke=%s length=%.3f width=%.3f board=%.2f axisZ=%.5f root=%.2f,%.2f tip=%.2f,%.2f"),
						 *Label, Extent.X * 2., Extent.Y * 2., At.Z - Floor, Heading.Z, Root.X, Root.Y, Tip.X, Tip.Y));
			}
			// Check the physical facet normal in the actual viewport, independent of
			// the motion-vector tests. A blade seen edge-on can still be on axis.
			if (const auto* PC = Mesh->GetWorld()->GetFirstPlayerController(); PC && PC->PlayerCameraManager)
			{
				const FVector Eye = (PC->PlayerCameraManager->GetCameraLocation() - Mesh->GetComponentLocation()).GetSafeNormal();
				const FVector Normal = FVector::VectorPlaneProject(Eye, Heading).GetSafeNormal();
				const double Facing = FVector::DotProduct(Normal, Mesh->GetUpVector());
				Test.AddInfo(FString::Printf(TEXT("FX wing=%s facing=%.5f"), *Label, Facing));
			}
			Test.AddInfo(FString::Printf(TEXT("FX solid=%s prop=%s dot=%.6f offset=%.3f"),
					 *Label, *GetNameSafe(Mesh->GetStaticMesh()), Aligned, Offset));
		}
		Test.TestEqual(*(Label + TEXT(" single projectile mesh per live cue")), Solids, 1);
		if (!bReadParticles) return;
		TStrongObjectPtr<UNiagaraSimCache> Cache(NewObject<UNiagaraSimCache>(GetTransientPackage(), NAME_None, RF_Transient));
		FNiagaraSimCacheCapture Capture;
		UNiagaraSimCache* Sample = nullptr;
		if (!Capture.CaptureCurrentFrameImmediate(Cache.Get(), FNiagaraSimCacheCreateParameters{}, &Component, Sample, false) || !Sample)
		{
			Test.AddError(Label + TEXT(" no Niagara flight sample"));
			return;
		}
		bool bDirected = false;
		for (const FName Emitter : Sample->GetEmitterNames())
		{
			TArray<FVector2D> Sizes;
			TArray<FVector> Axes;
			TArray<float> Ages;
			Sample->ReadVector2Attribute(Sizes, TEXT("SpriteSize"), Emitter);
			Sample->ReadVectorAttribute(Axes, TEXT("SpriteAlignment"), Emitter);
			Sample->ReadFloatAttribute(Ages, TEXT("NormalizedAge"), Emitter);
			const double Dot = Axes.IsEmpty() ? -1. : FVector::DotProduct(Heading, Axes[0].GetSafeNormal());
			const double Width = Sizes.IsEmpty() ? 0. : Sizes[0].X;
			const double Height = Sizes.IsEmpty() ? 0. : Sizes[0].Y;
			const float Age = Ages.IsEmpty() ? -1.f : Ages[0];
			Test.AddInfo(FString::Printf(TEXT("FX particle=%s layer=%s count=%d size=%.2fx%.2f age=%.4f flight=%s axis=%s dot=%.4f"),
				*Label, *Emitter.ToString(), Sizes.Num(), Width, Height, Age, *Heading.ToCompactString(),
				Axes.IsEmpty() ? TEXT("NA") : *Axes[0].ToCompactString(), Dot));
			bDirected |= Dot > .94 && Width > 0. && Height > 0. && Age > 0.f && Age < 1.f;
		}
		Test.TestTrue(*(Label + TEXT(" simulated sprite follows the launch direction")), bDirected);
	}
}

FEGEffectReview::~FEGEffectReview()
{
	if (View.IsValid())
	{
		View->OnSpawn.RemoveAll(this);
		View->OnStrokeImpact.RemoveAll(this);
	}
}

bool FEGEffectReview::Configure(const FString& Name, TArray<FName>& Roster)
{
	Set = Name;
	const FName Attack(TEXT("Attack")), CastSkill(TEXT("Cast")), Death(TEXT("Death")), Wait(TEXT("Wait"));
	if (Set == TEXT("Prism"))
	{
		Roster = {TEXT("VillV"), TEXT("Elysia"), TEXT("Aponia")};
		Beats = {{0, Attack, 1.1}, {0, CastSkill, 2.5}, {0, Attack, 1.3}, {0, Wait, 5.2},
				 {1, Attack, 1.0}, {1, Attack, 1.0}, {1, Attack, 1.0}, {1, Attack, 1.0}, {1, Attack, 1.1},
				 {1, CastSkill, 1.8}, {1, Attack, 1.1}, {1, Wait, 3.7},
				 {2, Attack, 1.1}, {2, CastSkill, 1.3}, {1, TEXT("Thunder"), 5.7}};
	}
	else if (Set == TEXT("Ocean"))
	{
		Roster = {TEXT("CollapsedHua"), TEXT("Human"), TEXT("GriseoAdult")};
		Beats = {{0, Attack, 1.}, {0, CastSkill, 2.6}, {0, TEXT("Revive"), 3.6},
				 {1, Attack, 1.1}, {1, Attack, 1.1}, {1, Attack, 1.1}, {1, Attack, 1.1}, {1, Attack, 1.9},
				 {1, CastSkill, 1.9}, {1, Attack, 1.}, {1, Attack, 1.}, {1, Attack, 1.}, {1, TEXT("Finisher"), 2.3},
				 {2, Attack, 1.2}, {2, CastSkill, 2.8}};
	}
	else if (Set == TEXT("Forge"))
	{
		Roster = {TEXT("Hua"), TEXT("Mobius"), TEXT("Pardo")};
		Beats = {{0, Attack, 1.}, {0, CastSkill, 2.8}, {0, TEXT("Revive"), 3.5},
				 {1, Attack, 1.2}, {1, Attack, 1.3}, {1, CastSkill, 2.6}, {1, Attack, 1.3},
				 {2, Attack, 1.1}, {2, Attack, 1.1}, {2, Attack, 1.1}, {2, Attack, 1.1}, {2, Attack, 1.2},
				 {2, CastSkill, 2.4}, {2, CastSkill, 2.4}, {2, Death, 2.6},
				 {1, TEXT("Eliminate"), 2.6}};
	}
	else if (Set == TEXT("Canvas"))
	{
		Roster = {TEXT("Griseo"), TEXT("Eden"), TEXT("Sakura")};
		// Record one complete crossing before the sentry engages. Eden's next two shots
		// still pass behind the knight, who can cover both tip and trail from this camera.
		Beats = {{0, TEXT("Guard"), .97}, {1, Attack, 1.3}, {0, TEXT("Knight"), 1.6},
				 {0, Attack, 1.3}, {0, CastSkill, 2.6}, {1, Attack, 1.3}, {1, Attack, 1.4}, {1, CastSkill, 2.7},
				 {2, TEXT("Face"), .81}, {2, Attack, 1.4}, {2, TEXT("Wound"), .94}, {2, CastSkill, 3.4}};
	}
	else if (Set == TEXT("Shared"))
	{
		Roster = {TEXT("Elysia"), TEXT("Eden"), TEXT("Mobius")};
		for (const FName Tag : {EGTags::GameplayCueBoardDeploy.GetTag().GetTagName(),
								EGTags::GameplayCueBoardMerge.GetTag().GetTagName(),
								EGTags::GameplayCueBoardSpawn.GetTag().GetTagName(),
								EGTags::GameplayCueBoardTeleport.GetTag().GetTagName(),
								EGTags::GameplayCueCombatAttack.GetTag().GetTagName(),
								EGTags::GameplayCueCombatEvade.GetTag().GetTagName(),
								EGTags::GameplayCueCombatUltimate.GetTag().GetTagName(),
								EGTags::GameplayCueMonsterShield.GetTag().GetTagName(),
								EGTags::GameplayCueMonsterHaste.GetTag().GetTagName()})
			Beats.Add({1, Tag, 1.31});
		Beats.Append({{1, TEXT("Strike"), 1.}, {1, TEXT("Critical"), 1.1}, {1, TEXT("Restore"), 1.3},
					  {1, TEXT("Grant"), 1.19}, {1, TEXT("Absorb"), .93}, {1, TEXT("Fracture"), 1.2},
					  {1, TEXT("Crystal"), 1.31}, {1, TEXT("Orb"), 1.21}, {1, TEXT("Field"), 3.31},
					  {1, TEXT("Eliminate"), 2.31}});
	}
	else if (IsBossSet())
	{
		// With the fixed review seed, the first echo uses roster entry 2. Exercise a fixed
		// area, an all-target attack and a self-shield through three production encounters.
		Roster = {TEXT("Hua"), TEXT("Elysia"), TEXT("Mobius")};
		if (Set == TEXT("Enrage")) Roster[2] = TEXT("Aponia");
		if (Set == TEXT("Mirror")) Roster[2] = TEXT("Griseo");
		const FName Arrow(TEXT("Arrow"));
		Beats = {{1, Arrow, 1.32}, {1, TEXT("Pulse"), 3.72}, {1, TEXT("Wall"), 1.87}};
		if (Set != TEXT("Enrage")) Beats.Add({1, TEXT("BreakWall"), 1.94});
		else Beats.Add({1, TEXT("Expire"), 1.74});
		Beats.Append({{1, Arrow, 1.21}, {1, Arrow, 1.335}, {1, Arrow, 1.41}, {1, TEXT("Mimic"), 2.3}});
	}
	else return false;
	return true;
}

void FEGEffectReview::Begin(UWorld& W)
{
	if (Set == TEXT("Shared")) ProbeCatalog(W);
	View = W.GetSubsystem<UEGCueWorldSubsystem>();
	View->OnSpawn.AddRaw(this, &FEGEffectReview::Observe);
	View->OnStrokeImpact.AddRaw(this, &FEGEffectReview::Strike);
	Last = W.GetTimeSeconds();
	Next = Last + 1.38;
	W.GetWorldSettings()->SetTimeDilation(.29f);
}

void FEGEffectReview::Observe(FGameplayTag Tag, UNiagaraComponent* C, const USceneComponent* LaunchMesh, FName Socket)
{
	FString Name = Tag.ToString();
	if (Set == TEXT("Shared"))
	{
		if (Tag == EGTags::GameplayCueCombatDeath || !Name.RemoveFromStart(TEXT("GameplayCue."))) return;
		if (!Name.StartsWith(TEXT("Board.")) && !Name.StartsWith(TEXT("Combat.")) &&
			!Name.StartsWith(TEXT("Monster."))) return;
	}
	else if (Tag == EGTags::GameplayCueCombatDeath)
		Name = C->GetAsset()->GetName().Contains(TEXT("StellarFarewell")) ? TEXT("Allies.Death") : TEXT("Enemy.Death");
	else if (!Name.RemoveFromStart(TEXT("GameplayCue.Hero.")) && !Name.RemoveFromStart(TEXT("GameplayCue.Boss.")))
		return;
	const double Gap = LaunchMesh ? FVector::Distance(C->GetComponentLocation(), LaunchMesh->GetSocketLocation(Socket))
								  : 0.;
	bool bFlight = false, bBeam = false;
	const auto Flight = C->GetVariableVec3(TEXT("User.Flight"), bFlight);
	const auto Beam = C->GetVariableVec3(TEXT("User.BeamOffset"), bBeam);
	Test.AddInfo(FString::Printf(TEXT("FX start=%s t=%.3f ns=%s socket=%s gap=%.3f scale=%.3f at=%s flight=%s beam=%s"),
		*Name, C->GetWorld()->GetTimeSeconds(), *GetNameSafe(C->GetAsset()), *Socket.ToString(), Gap,
		C->GetComponentScale().X, *C->GetComponentLocation().ToCompactString(), *Flight.ToCompactString(),
		*Beam.ToCompactString()));
	if (LaunchMesh && (!LaunchMesh->DoesSocketExist(Socket) ||
		(!bFlight && (C->GetAttachParent() != LaunchMesh || C->GetAttachSocketName() != Socket))))
		Test.AddError(TEXT("Invalid launch socket or missing weapon attachment on ") + Name);
	if (Gap >= 1. || C->GetComponentScale().GetAbsMax() > 9. || (bFlight && !Flight.IsNormalized()) ||
		(bBeam && Beam.IsNearlyZero()))
		Test.AddError(TEXT("Invalid cue transform or endpoint on ") + Name);
	if (Name == TEXT("VillV.Basic") || Name == TEXT("VillV.MainMuzzle"))
	{
		LastMuzzle = C->GetComponentLocation();
		ExpectedShot = Name == TEXT("VillV.Basic") ? FName(TEXT("VillV.Burst")) : FName(TEXT("VillV.Cannon"));
	}
	if (Name == TEXT("VillV.Burst") || Name == TEXT("VillV.Cannon"))
	{
		if (!LastMuzzle.IsSet() || ExpectedShot != FName(*Name) ||
			!LastMuzzle.GetValue().Equals(C->GetComponentLocation(), .1))
			Test.AddError(TEXT("Shot did not start on corresponding device muzzle"));
		else ++PairedShots;
		LastMuzzle.Reset();
	}
	if (Name == TEXT("Griseo.Bubble")) Bubble = C;
	if (Name == TEXT("Corruption.Mimic")) EchoWarnings.Add(C);
	if (Name == TEXT("Corruption.Mimic") || Name == TEXT("Corruption.Pulse") || Name == TEXT("Corruption.Spread"))
	{
		// Project the stage's reference radius separately. Component scale alone does
		// not measure the outer edge of a rendered sprite.
		const auto* Grid = C->GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->Board();
		const auto* PC = C->GetWorld()->GetFirstPlayerController();
		const auto Point = C->GetComponentLocation();
		const double Cells = Name == TEXT("Corruption.Spread") ? .8 :
			(Name == TEXT("Corruption.Mimic") && Set != TEXT("Abyss") ? .64 : 1.);
		const FVector Arm = Grid ? Grid->GetActorForwardVector() * (Cells * Grid->CellWidth) : FVector::ZeroVector;
		FVector2D Center, Left, Right;
		if (Grid && PC && PC->ProjectWorldLocationToScreen(Point, Center) &&
			PC->ProjectWorldLocationToScreen(Point - Arm, Left) && PC->ProjectWorldLocationToScreen(Point + Arm, Right))
			Test.AddInfo(FString::Printf(TEXT("FX radius=%s cells=%.2f x=%.2f y=%.2f diameter=%.2f"),
				*Name, Cells, Center.X, Center.Y, FMath::Abs(Left.X - Right.X)));
		else
			Test.AddError(TEXT("Cannot project boss marker reference"));
	}
	if (Name == TEXT("Mobius.Basic") && C->GetComponentLocation().Z < 0.)
		Test.AddError(TEXT("Below-board socket at the start of a human attack"));
	if (Name == TEXT("Monster.Flower.Seed"))
	{
		const auto* Grid = C->GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->Board();
		auto* PC = C->GetWorld()->GetFirstPlayerController();
		const FVector Point = C->GetComponentLocation();
		FVector2D Center, Left, Right;
		const FVector Arm = Grid->GetActorForwardVector() * Grid->CellWidth;
		if (PC && PC->ProjectWorldLocationToScreen(Point, Center) && PC->ProjectWorldLocationToScreen(Point - Arm, Left)
			&& PC->ProjectWorldLocationToScreen(Point + Arm, Right))
			Test.AddInfo(FString::Printf(TEXT("FX seed x=%.2f y=%.2f diameter=%.2f"), Center.X, Center.Y,
										FMath::Abs(Left.X - Right.X)));
		else Test.AddError(TEXT("Missing flower seed projection"));
	}
	if (Seen.Contains(Name)) return;
	Seen.Add(Name);
	double Span = .58;
	if (Set == TEXT("Shared"))
	{
		if (Name == TEXT("Monster.Flower.Seed")) Span = 2.;
		else if (Name == TEXT("Combat.Projectile") || Name == TEXT("Monster.Eye.Blast")) Span = .68;
		else if (Name == TEXT("Board.Teleport")) Span = .614;
		else if (Name == TEXT("Board.Spawn")) Span = .735;
		else if (Name == TEXT("Board.Merge")) Span = 1.047;
		else if (Name == TEXT("Board.Deploy")) Span = .684;
		else if (Name == TEXT("Monster.Chest.Shield")) Span = 1.21;
		else if (Name == TEXT("Monster.Flower.Bloom")) Span = .69;
		else if (Name == TEXT("Monster.Spore.Haste")) Span = .903;
		else if (Name == TEXT("Combat.Ultimate")) Span = 1.016;
		else if (Name == TEXT("Combat.Hit.Kill")) Span = .664;
		else if (Name == TEXT("Combat.Heal") || Name == TEXT("Combat.Shield")) Span = .952;
		else if (Name == TEXT("Combat.Hit.Generic")) Span = .265;
		else if (Name == TEXT("Combat.Hit.Crit")) Span = .34;
		else if (Name == TEXT("Combat.Hit.ShieldBreak")) Span = .53;
		else if (Name == TEXT("Combat.Hit.Shield")) Span = .327;
		else if (Name == TEXT("Combat.Attack")) Span = .312;
		else Span = .477;
	}
	else if (Name.StartsWith(TEXT("VillV.")) && (Name.EndsWith(TEXT("Burst")) || Name.EndsWith(TEXT("Cannon"))))
		Span = .08;
	else if (Name == TEXT("VillV.Basic")) Span = .20;
	else if (Name == TEXT("Corruption.Spread")) Span = 2.;
	else if (Name == TEXT("GriseoAdult.Aura")) Span = 3.12;
	else if (Name == TEXT("CollapsedHua.Shield")) Span = 3.31;
	else if (Name == TEXT("Elysia.Ultimate")) Span = 2.58;
	else if (Name == TEXT("Pardo.Glint")) Span = .258;
	else if (Name == TEXT("Pardo.Blade")) Span = .319;
	else if (Name == TEXT("GriseoAdult.Comet")) Span = .42;
	else if (Name == TEXT("Corruption.Pulse") || Name == TEXT("Corruption.Mimic")) Span = 1.;
	else if (Name == TEXT("Corruption.Barrier") || Name == TEXT("Corruption.Phase2")) Span = 1.76;
	else if (Name == TEXT("Corruption.Rage") || Name == TEXT("Corruption.Weakness") ||
			 Name == TEXT("Corruption.Break")) Span = 1.22;
	else if (Name.StartsWith(TEXT("Elysia.")) && bFlight) Span = .16;
	else if (Name == TEXT("Human.Arrow")) Span = 1.08;
	else if (Name == TEXT("Pardo.Throw") || Name == TEXT("Pardo.Leap") || Name == TEXT("Pardo.Impact")) Span = .396;
	else if (Name == TEXT("Griseo.Bubble") || Name == TEXT("Griseo.Field") || Name == TEXT("Aponia.Verdict") ||
			 Name == TEXT("Eden.Pulse") || Name == TEXT("GriseoAdult.Impact")) Span = 1.32;
	else if (Name == TEXT("Human.Bow")) Span = .48;
	else if (bFlight || Name == TEXT("Mobius.Discharge")) Span = .30;
	else if (Name.EndsWith(TEXT("Ultimate")) || Name.EndsWith(TEXT("Revive")) || Name.EndsWith(TEXT("Manta")) ||
			 Name.EndsWith(TEXT("Death")) || Name == TEXT("CollapsedHua.Impact") || Name == TEXT("Hua.Impact"))
		Span = 1.38;
	else if (Name.EndsWith(TEXT("Rain")) || Name.EndsWith(TEXT("StarSea"))) Span = 2.10;
	else if (Name.EndsWith(TEXT("Storm")) || Name.EndsWith(TEXT("Finisher"))) Span = 1.1;
	if (Name == TEXT("Mobius.Ultimate") && Set == TEXT("Forge"))
	{
		// The body changes independently of the lifetime of the opening particles.
		const double Now = C->GetWorld()->GetTimeSeconds();
		Seen.Add(TEXT("Mobius.Emergence"));
		Seen.Add(TEXT("Mobius.Return"));
		Pending.Add({Set + TEXT("_Mobius_Emergence"), nullptr, Now + 1.08, 1.49});
		Pending.Add({Set + TEXT("_Mobius_Return"), nullptr, Now + 2.35, 1.13});
	}
	Name.ReplaceInline(TEXT("."), TEXT("_"));
	Pending.Add({Set + TEXT("_") + Name, C, C->GetWorld()->GetTimeSeconds(), Span});
	auto* Settings = C->GetWorld()->GetWorldSettings();
	Settings->SetTimeDilation(FMath::Min(Settings->TimeDilation, float(Span * .44)));
}

void FEGEffectReview::Strike(FGameplayTag Tag, UNiagaraComponent* Component, float Hold,
							  UNiagaraComponent* Stamp)
{
	FString Name = Tag.ToString();
	if (!Component || !Name.RemoveFromStart(TEXT("GameplayCue.Hero.")) || !Seen.Contains(Name)) return;
	if (!Name.RemoveFromEnd(TEXT(".Projectile"))) return;
	Name += TEXT("_Contact");
	ConfirmedEffects.Add(Component);
	ConfirmedEffects.Add(Stamp);
	for (USceneComponent* Child : Component->GetAttachChildren())
	{
		if (auto* Body = Cast<UStaticMeshComponent>(Child)) ConfirmedMeshes.Add(Body);
	}
	if (Seen.Contains(Name)) return;
	Seen.Add(Name);
	const double Now = Component->GetWorld()->GetTimeSeconds();
	if (!Test.TestNotNull(*(Name + TEXT(" confirmed floor effect")), Stamp)) return;
	const auto* Grid = Component->GetWorld()->GetSubsystem<UEGBoardNavigationSubsystem>()->Board();
	const auto At = Stamp->GetComponentLocation();
	const double Height = Grid ? At.Z - Grid->CellToWorld({3, 3}).Z : -1000.;
	Test.TestTrue(*(Name + TEXT(" surface contact")), Stamp->IsActive() && Height > 0. && Height <= 12.);
	Test.AddInfo(FString::Printf(TEXT("FX stamp=%s asset=%s elevation=%.3f"), *Name,
							  *GetNameSafe(Stamp->GetAsset()), Height));
	Pending.Add({Set + TEXT("_") + Name, Component, Now, Hold});
	Test.AddInfo(FString::Printf(TEXT("FX contact=%s t=%.4f hold=%.4f"), *Name, Now, Hold));
}

void FEGEffectReview::Capture(UWorld& W)
{
	static constexpr double Samples[] = {.094, .235, .414, .613, .832};
	const double Now = W.GetTimeSeconds();
	float Rate = .95f;
	for (int32 I = Pending.Num() - 1; I >= 0; --I)
	{
		auto& Item = Pending[I];
		Rate = FMath::Min(Rate, float(Item.Span * .44));
		const double T = Now - Item.Since;
		const double Stop = Item.Span < .1 ? .78 : 1.;
		if (T < Item.Span * Samples[Item.Frame] * Stop || Now <= Item.LastCapture ||
			GFrameCounter <= Item.LastFrame + 1) continue;
		Item.LastCapture = Now;
		Item.LastFrame = GFrameCounter;
		const FString File = Item.Name + FString::Printf(TEXT("_%02d"), ++Item.Frame);
		auto* C = Item.Component.Get();
		FVector2D Screen(-1., -1.);
		bool bVisible = C && C->IsActive() && W.GetFirstPlayerController() &&
			W.GetFirstPlayerController()->ProjectWorldLocationToScreen(C->GetComponentLocation(), Screen);
		if (Item.Name.EndsWith(TEXT("_Contact"))) Test.TestTrue(*(File + TEXT(" live during confirmed contact")), bVisible);
		if (Item.Name == TEXT("Forge_Pardo_Leap") || Item.Name == TEXT("Forge_Pardo_Throw"))
			Test.TestTrue(*(File + TEXT(" live during the throw")), bVisible);
		if (bVisible)
		{
			InspectFlightFrame(Test, *C, File, Item.Frame == 3);
		}
		if (!C && (Item.Name.EndsWith(TEXT("_Emergence")) || Item.Name.EndsWith(TEXT("_Return"))))
		{
			if (auto* Unit = TransformingUnit.Get())
			{
				const FVector Anchor = Unit->GroundPosition();
				bVisible = W.GetFirstPlayerController() && W.GetFirstPlayerController()->ProjectWorldLocationToScreen(
					Anchor + FVector(0., 0., 352.), Screen);
				TInlineComponentArray<USkeletalMeshComponent*> Meshes(Unit);
				double HandHeight = -9999., SerpentHeight = -9999.;
				for (const auto* Skin : Meshes)
				{
					if (!Skin->IsVisible() || !Skin->GetSkeletalMeshAsset()) continue;
					if (Skin->DoesSocketExist(TEXT("ThunderChainShoot")))
					{
						SerpentHeight = Skin->GetSocketLocation(TEXT("Bip001-Head")).Z - Anchor.Z;
						int32 Slots = 0;
						float Progress = -1.f;
						for (const auto& Motion : Unit->Spec().Definition->PresentationProfile.Motions)
						{
							for (const auto& Track : Motion.Tracks)
							{
								if (Track.Mesh.Get() != Skin->GetSkeletalMeshAsset() || Track.RetractParameter.IsNone()) continue;
								for (const auto& Slot : Track.Materials)
								{
									auto* Surface = Cast<UMaterialInstanceDynamic>(Skin->GetMaterial(Slot.Slot));
									if (!Surface || !Slot.Material.IsValid() || !Surface->IsChildOf(Slot.Material.Get())) continue;
									const float Value = Surface->K2_GetScalarParameterValue(Track.RetractParameter);
									if (Slots && !FMath::IsNearlyEqual(Progress, Value))
										Test.AddError(TEXT("Unpaired retraction at ") + File);
									Progress = Value;
									++Slots;
								}
							}
						}
						Test.AddInfo(FString::Printf(TEXT("FX surface=%s count=%d phase=%.4f"), *File, Slots, Progress));
						if (Slots != 3 || !FMath::IsWithinInclusive(Progress, 0.f, 1.f))
							Test.AddError(TEXT("Missing serpent material at ") + File);
					}
					else if (Skin == Unit->GetMesh() && Skin->DoesSocketExist(TEXT("Bip001-R-Hand")))
						HandHeight = Skin->GetSocketLocation(TEXT("Bip001-R-Hand")).Z - Anchor.Z;
				}
				Test.AddInfo(FString::Printf(TEXT("FX pose=%s hand=%.2f serpent=%.2f"), *File, HandHeight, SerpentHeight));
				if (Item.Frame == 5 && (Item.Name.EndsWith(TEXT("_Emergence")) ? SerpentHeight <= 0. :
											  HandHeight <= 0. || SerpentHeight > 0.))
					Test.AddError(TEXT("Incorrect final transform at ") + File);
			}
			else Test.AddError(TEXT("Lost the transforming actor"));
		}
		Test.AddInfo(FString::Printf(TEXT("FX sample=%s age=%.4f active=%d x=%.1f y=%.1f"),
			*File, T, bVisible, Screen.X, Screen.Y));
		EGPlay::Picture(File, &Images);
		++Captures;
		if (Item.Frame == UE_ARRAY_COUNT(Samples)) Pending.RemoveAtSwap(I);
	}
	W.GetWorldSettings()->SetTimeDilation(Rate);
}

bool FEGEffectReview::Fail(const FString& Reason)
{
	Test.AddError(FString::Printf(TEXT("FX %s step %d: %s"), *Set, Index, *Reason));
	EGPlay::Picture(TEXT("Failure"));
	return true;
}

bool FEGEffectReview::SampleShared(FName Step, AEGChessUnit& Unit, AEGChessUnit& Enemy,
									UEGBattleSubsystem& Battle, float Cell)
{
	// Emission-only cues are isolated on a stationary model. Hits, heals, absorption, projectiles and
	// the warning field go through the production ledger and the live round's object registry.
	if (Step.ToString().StartsWith(TEXT("GameplayCue.")))
	{
		const auto Cue = FGameplayTag::RequestGameplayTag(Step, false);
		if (!Cue.IsValid()) return false;
		FEGCombatEffects::Cue(Unit, Unit, Cue, Unit.Spec().Definition->PresentationProfile.BoardModelScale);
		return true;
	}
	if (Step == TEXT("Strike")) return FEGAbilityFixture::Fixed(Enemy, Unit, 77.f).Hit();
	if (Step == TEXT("Restore")) return FEGCombatEffects::Heal(Unit, Unit, 98.f).Healing > 0.f;
	if (Step == TEXT("Grant")) return FEGCombatEffects::Shield(Unit, Unit, 160.f, 5.f).IsValid();
	if (Step == TEXT("Absorb")) return FEGAbilityFixture::Fixed(Enemy, Unit, 51.f).Absorbed > 0.f;
	if (Step == TEXT("Fracture")) return FEGAbilityFixture::Fixed(Enemy, Unit, 177.f).bShieldBroken;
	if (Step == TEXT("Eliminate")) return FEGAbilityFixture::Fixed(Unit, Enemy, 1000000.f, true).bLethal;

	FEGDamageRequest Request(EGTags::DamageTypeEnvironment, 0.f, 42.f);
	Request.bIgnoreDefense = Request.bIgnoreBonuses = true;
	Request.bAllowMana = Request.bCanEvade = false;
	if (Step == TEXT("Critical"))
	{
		Request.bCritical = true;
		const auto Result = FEGCombatEffects::Damage(Enemy, Unit, Request);
		if (!Result.Hit() || !Result.bCritical) return false;
		return true;
	}
	if (Step == TEXT("Field"))
	{
		auto* Field = Battle.SpawnObject<AEGDamageField>(Enemy, Unit.GroundPosition());
		if (!Field) return false;
		Field->Configure(2.f, 1.f, 1, Cell, Request, EGTags::GameplayCueMonsterSeed, EGTags::GameplayCueMonsterBloom, true);
		return true;
	}
	if (Step == TEXT("Crystal") || Step == TEXT("Orb"))
	{
		auto* Shot = Battle.SpawnObject<AEGCombatProjectile>(Enemy, Enemy.GroundPosition() + FVector(0., 0., 200.));
		if (!Shot) return false;
		Shot->Launch(Unit, .68f, Request, 0.f, Step == TEXT("Orb") ? EGTags::GameplayCueMonsterBlast.GetTag() : FGameplayTag{});
		return true;
	}
	return false;
}

bool FEGEffectReview::Tick(UWorld& W, UEGEconomySubsystem& Economy, UEGBattleSubsystem& Battle, const TArray<FGuid>& Ids)
{
	if (!Battle.Running()) return Fail(TEXT("Lost the live round"));
	Capture(W);
	if (GuardFrame && GFrameCounter > GuardFrame + 2)
	{
		if (BrokenFilm.IsValid() && BrokenFilm->IsActive()) return Fail(TEXT("Bubble persisted after interception"));
		Test.AddInfo(TEXT("FX confirmed bubble deactivation on shield break"));
		GuardFrame = 0;
	}
	const double Now = W.GetTimeSeconds();
	if (Now - Last > 26.) return Fail(TEXT("Effect action timeout"));
	if (Now < Next || Battle.Suspended()) return false;
	if (!Beats.IsValidIndex(Index))
	{
		if (Pending.Num()) return false;
		if (IsBossSet())
		{
			const auto Bosses = Battle.Team(EEGTeam::Enemies);
			const auto* Status = Bosses.Num() == 1 ? Bosses[0]->FindComponentByClass<UEGBossPhaseComponent>() : nullptr;
			const auto* Pattern = Status ? Status->LastEcho() : nullptr;
			const auto Expected = Set == TEXT("Mirror") ? EEGEchoTarget::Self :
				Set == TEXT("Enrage") ? EEGEchoTarget::AllEnemies : EEGEchoTarget::Area;
			if (!Pattern || Pattern->Echo.Target != Expected || EchoWarnings.Num() != (Expected == EEGEchoTarget::AllEnemies ? 3 : 1))
				return Fail(TEXT("Boss echo selection or marker coverage"));
			for (const auto& Marker : EchoWarnings)
			{
				if (Marker.IsValid() && Marker->IsActive()) return Fail(TEXT("Marker survived the mimic action"));
			}
			Test.AddInfo(FString::Printf(TEXT("FX echo=%s count=%d cleared=1"), *GetNameSafe(Pattern), EchoWarnings.Num()));
		}
		Images.Flush();
		for (const auto& FX : ConfirmedEffects)
		{
			if (FX.IsValid() && FX->IsActive()) return Fail(TEXT("Confirmed stroke still playing after the sequence"));
		}
		for (const auto& Mesh : ConfirmedMeshes)
		{
			if (Mesh.IsValid() && Mesh->IsRegistered()) return Fail(TEXT("Leaked a stroke mesh after the sequence"));
		}
		if (ConfirmedEffects.Num() != 2 * ConfirmedMeshes.Num()) return Fail(TEXT("Unpaired stroke or response"));
		Test.AddInfo(FString::Printf(TEXT("FX expired strokes=%d components=%d"), ConfirmedMeshes.Num(), ConfirmedEffects.Num()));
		if (Set == TEXT("Prism") && (PairedShots < 4 || LastMuzzle.IsSet()))
			return Fail(TEXT("Missing shot or muzzle"));
		Test.AddInfo(FString::Printf(TEXT("FX paired=%d"), PairedShots));
		if ((Set == TEXT("Prism") && !Seen.Contains(TEXT("Aponia_Contact"))) ||
			(Set == TEXT("Canvas") && !(Seen.Contains(TEXT("Eden_Contact")) && Seen.Contains(TEXT("Griseo_Contact")))))
			return Fail(TEXT("Missing confirmed strike"));
		if (Seen.Num() < 6 || Captures != Seen.Num() * 5) return Fail(TEXT("Incomplete live effect coverage"));
		W.GetWorldSettings()->SetTimeDilation(1.f);
		Test.AddInfo(FString::Printf(TEXT("REVIEW=checked set=%s captures=%d groups=%d"), *Set, Captures, Seen.Num()));
		return true;
	}

	const auto& Beat = Beats[Index];
	auto* Actor = Economy.Unit(Ids[Beat.Slot]);
	if (!Actor) return Fail(TEXT("Actor missing"));
	if (Set == TEXT("Forge") && Beat.Slot == 1) TransformingUnit = Actor;
	auto* Foe = Battle.Nearest(*Actor, EEGTeam::Enemies);
	auto* Nav = W.GetSubsystem<UEGBoardNavigationSubsystem>();
	if (!Foe || !Nav || !Nav->Board()) return Fail(TEXT("Missing target"));
	if (Actor->GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::Acting)) return false;
	if (Set == TEXT("Shared"))
	{
		if (!SampleShared(Beat.Method, *Actor, *Foe, Battle, Nav->Board()->CellWidth))
			return Fail(TEXT("Shared cue failed at ") + Beat.Method.ToString());
	}
	else if (IsBossSet())
	{
		auto* Phase = Foe->FindComponentByClass<UEGBossPhaseComponent>();
		if (!Phase) return Fail(TEXT("Missing production boss phase component"));
		if (Beat.Method == TEXT("Wall") || Beat.Method == TEXT("BreakWall"))
		{
			if (Foe->GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::Acting)) return false;
			const bool bBreak = Beat.Method == TEXT("BreakWall");
			if (bBreak != (Phase->Wall() != nullptr)) return Fail(TEXT("Unexpected divider state"));
			if (FEGAbilityFixture::Fixed(*Actor, *Foe, 1000000.f, true).bLethal ||
				Phase->Life() != (bBreak ? EEGBossLife::Second : EEGBossLife::Barrier))
				return Fail(TEXT("Barrier transition lost"));
		}
		else if (Beat.Method == TEXT("Expire"))
		{
			if (Phase->Wall()) return false;
			if (Phase->Life() != EEGBossLife::Second || !Seen.Contains(TEXT("Corruption.Rage")))
				return Fail(TEXT("Expected barrier timeout"));
		}
		else if (Beat.Method == TEXT("Mimic"))
		{
			if (!Seen.Contains(TEXT("Corruption.Spread")) || !Seen.Contains(TEXT("Corruption.Mimic"))) return false;
			if (!Seen.Contains(TEXT("Corruption.Seed"))) return Fail(TEXT("No three-hit mark detonation"));
		}
		else
		{
			if (Foe->GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::Acting)) return false;
			auto* Target = Battle.Nearest(*Foe, EEGTeam::Allies);
			if (!Target) return Fail(TEXT("No live opponent"));
			// Stopped brains cannot close the four-cell deployment gap. Keep the targets
			// in legal range for the same GAS activation and projectile path as live combat.
			if (Index == 0 && !Nav->InAttackRange(*Foe, *Target))
			{
				if (!Nav->Relocate(*Target, Nav->Board()->CellToWorld({3, 3})))
					return Fail(TEXT("Cannot stage boss opponent"));
				Target = Battle.Nearest(*Foe, EEGTeam::Allies);
			}
			if (!Target || !Nav->InAttackRange(*Foe, *Target)) return Fail(TEXT("Boss target outside range"));
			Foe->Face(Target->GroundPosition());
			if (!FEGAbilityFixture::Start(*Foe, Beat.Method == TEXT("Pulse")))
			{
				if (Now - Next < 2.5) return false;
				return Fail(TEXT("Boss action rejected: ") + Beat.Method.ToString());
			}
		}
		Test.AddInfo(FString::Printf(TEXT("FX boss=%s phase=%d elapsed=%.3f"),
			*Beat.Method.ToString(), int32(Phase->Life()), Battle.Elapsed()));
	}
	else if (Beat.Method == TEXT("Guard"))
	{
		if (!Bubble.IsValid() || !Bubble->IsActive()) return Fail(TEXT("No active bubble at shield break"));
		BrokenFilm = Bubble;
		GuardFrame = GFrameCounter;
		if (!FEGAbilityFixture::Fixed(*Foe, *Actor, 60.f).bPrevented)
			return Fail(TEXT("Prismatic bubble did not intercept damage"));
	}
	else if (Beat.Method == TEXT("Knight"))
	{
		AEGChessUnit* Knight = nullptr;
		for (auto* Member : Battle.Team(EEGTeam::Allies))
		{
			if (Member->Spec().OwnerId == Actor->Id()) Knight = Member;
		}
		if (!Knight || !Nav->Relocate(*Knight, Nav->Board()->CellToWorld({2, 3})))
			return Fail(TEXT("Cannot stage summoned knight"));
		Foe = Battle.Nearest(*Knight, EEGTeam::Enemies);
		if (!Foe) return Fail(TEXT("Knight has no target"));
		Knight->Face(Foe->GroundPosition());
		if (!Nav->InAttackRange(*Knight, *Foe) || !FEGAbilityFixture::Start(*Knight, false))
			return Fail(TEXT("Summoned knight cannot strike"));
	}
	else if (Beat.Method == TEXT("Face"))
	{
		if (!Nav->Relocate(*Actor, Nav->Board()->CellToWorld({4, 3})))
			return Fail(TEXT("Cannot stage the frontal attack"));
		Foe = Battle.Nearest(*Actor, EEGTeam::Enemies);
		if (!Foe) return Fail(TEXT("Frontal attacker missing"));
		Actor->Face(Foe->GroundPosition());
		if (!FEGCombatEffects::Damage(*Foe, *Actor, FEGDamageRequest(EGTags::DamageTypeBasic, 1.f)).bEvaded)
			return Fail(TEXT("Incoming hit was not evaded"));
	}
	else if (Beat.Method == TEXT("Wound"))
	{
		const auto& Stats = Foe->Attributes();
		const float Remove = Stats.GetHealth() - .06f * Stats.GetMaxHealth();
		if (Remove <= 0.f || FEGAbilityFixture::Fixed(*Actor, *Foe, Remove).bLethal)
			return Fail(TEXT("Execution staging failed"));
	}
	else if (Beat.Method == TEXT("Attack") || Beat.Method == TEXT("Cast") || Beat.Method == TEXT("Thunder"))
	{
		if (Beat.Method == TEXT("Thunder"))
		{
			auto* Judge = Economy.Unit(Ids[2]);
			if (!Judge || !Judge->GetAbilitySystemComponent()->HasMatchingGameplayTag(EGTags::StateJudgment))
				return false;
		}
		const bool bBasic = Beat.Method != TEXT("Cast");
		if (auto* Pilot = UGA_VillV_Pilot::Get(*Actor); Pilot && !Pilot->Mount()) return false;
		if (bBasic && !Nav->InAttackRange(*Actor, *Foe))
		{
			Nav->Relocate(*Actor, Nav->Board()->CellToWorld({Beat.Slot == 0 ? 2 : 4, 3}));
			Foe = Battle.Nearest(*Actor, EEGTeam::Enemies);
			if (!Foe) return Fail(TEXT("Missing target after relocation"));
		}
		Actor->Face(Foe->GroundPosition());
		auto* Ability = FEGAbilityFixture::Start(*Actor, !bBasic);
		if (!Ability)
		{
			if (Now - Next < 1.8) return false;
			return Fail(TEXT("Activation failed for ") + Beat.Method.ToString());
		}
		Test.AddInfo(FString::Printf(TEXT("FX cast=%s slot=%d tier=%d clip=%s"),
			*Beat.Method.ToString(), Beat.Slot, Actor->Tier(), *GetNameSafe(Ability->ActiveClip())));
	}
	else if (Beat.Method == TEXT("Finisher"))
	{
		if (!Seen.Contains(TEXT("Human.Manta"))) return false;
	}
	else if (Beat.Method == TEXT("Eliminate"))
	{
		if (!FEGAbilityFixture::Fixed(*Actor, *Foe, 1000000.f, true).bLethal) return Fail(TEXT("Enemy survived"));
	}
	else if (Beat.Method != TEXT("Wait"))
	{
		const bool bDeath = Beat.Method == TEXT("Death");
		const auto Receipt = FEGAbilityFixture::Fixed(*Foe, *Actor, 1000000.f, bDeath);
		if (Receipt.bLethal != bDeath) return Fail(TEXT("Incorrect death or prevention"));
	}
	Last = Now;
	Next = Now + Beat.Wait;
	++Index;
	return false;
}
#endif
