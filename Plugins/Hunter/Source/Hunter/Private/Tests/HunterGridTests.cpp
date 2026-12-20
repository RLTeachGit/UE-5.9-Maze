/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "HunterGrid.h"
#include "HunterLibrary.h"
#include "HunterTestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace HunterGridTest
{
	bool HasLink(UHunterGrid* Grid, const FHunterCell& From, const FHunterCell& To, EHunterLinkKind Kind)
	{
		for (const FHunterLink& Link : Grid->GetLinks(From))
		{
			if (Link.To == To && Link.Kind == Kind)
			{
				return true;
			}
		}
		return false;
	}

	bool HasAnyLinkTo(UHunterGrid* Grid, const FHunterCell& From, FIntPoint ToColumn)
	{
		for (const FHunterLink& Link : Grid->GetLinks(From))
		{
			if (Link.To.Column == ToColumn)
			{
				return true;
			}
		}
		return false;
	}

	/** True if any way from a cell leads up above a height. */
	bool ClimbsAbove(UHunterGrid* Grid, const FHunterCell& From, double Height)
	{
		for (const FHunterLink& Link : Grid->GetLinks(From))
		{
			if (Grid->GetCellLocation(Link.To).Z > Height)
			{
				return true;
			}
		}
		return false;
	}

	/** The cell on the surface nearest a height in a square, or none. */
	FHunterCell At(UHunterGrid* Grid, int32 X, int32 Y, float Z)
	{
		FHunterCell Cell;
		Grid->FindCell(FVector(X * 50.0, Y * 50.0, Z + 1.0), Cell);
		return Cell.Column == FIntPoint(X, Y) && FMath::Abs(Grid->GetCellLocation(Cell).Z - Z) < 15.0 ? Cell : FHunterCell();
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHunterGridTest, "Hunter.Grid",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FHunterGridTest::RunTest(const FString& Parameters)
{
	using namespace HunterGridTest;
	using namespace HunterTestWorld;

	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);
	UHunterGrid* Grid = World->GetSubsystem<UHunterGrid>();
	if (!TestNotNull(TEXT("every world has a hunter grid"), Grid) || !TestTrue(TEXT("Get Hunter Grid finds it"), UHunterLibrary::GetHunterGrid(World) == Grid))
	{
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		return false;
	}
	FHunterGridSettings Settings = Grid->GetSettings();
	TestEqual(TEXT("cells are half a tile by default"), Settings.CellSize, 50.f);
	Settings.Origin = FVector2D::ZeroVector;
	Grid->SetSettings(Settings);

	// The ground: 3000 square, its top at 0.
	Block(World, FVector(-500, -500, -20), FVector(2500, 2500, 0));
	// A thin wall along x = 400 with a doorway, 100 wide, from y 200 to 300; the wall goes on over the doorway from 220.
	Block(World, FVector(387.5, -500, 0), FVector(412.5, 200, 300));
	Block(World, FVector(387.5, 300, 0), FVector(412.5, 1000, 300));
	Block(World, FVector(387.5, 200, 220), FVector(412.5, 300, 300));
	// A ledge 150 high, and a step 30 high.
	Block(World, FVector(1000, 0, 0), FVector(1200, 200, 150));
	Block(World, FVector(1000, 600, 0), FVector(1200, 800, 30));
	// A table: too low to stand under, flat on top.
	Block(World, FVector(-300, 600, 100), FVector(-100, 800, 120));
	// A ramp at 30 degrees, climbing along +X from x 0 to 400, up to a platform 231 high from x 400 to 800.
	const float Rise = 400.f * FMath::Tan(FMath::DegreesToRadians(30.f));
	const FVector RampTop(200.0, 1100.0, Rise * 0.5);
	const FVector Normal(-FMath::Sin(FMath::DegreesToRadians(30.f)), 0.0, FMath::Cos(FMath::DegreesToRadians(30.f)));
	Box(World, RampTop - Normal * 10.0, FVector(400.0 / FMath::Cos(FMath::DegreesToRadians(30.f)), 200.0, 20.0), 30.f);
	Block(World, FVector(400, 1000, 0), FVector(800, 1200, Rise));
	// Too steep: 60 degrees, from x 0 to 150 in y 1300 to 1450.
	const float SteepRise = 150.f * FMath::Tan(FMath::DegreesToRadians(60.f));
	const FVector SteepNormal(-FMath::Sin(FMath::DegreesToRadians(60.f)), 0.0, FMath::Cos(FMath::DegreesToRadians(60.f)));
	Box(World, FVector(75.0, 1375.0, SteepRise * 0.5) - SteepNormal * 10.0, FVector(150.0 / FMath::Cos(FMath::DegreesToRadians(60.f)), 150.0, 20.0), 60.f);
	Block(World, FVector(150, 1300, 0), FVector(400, 1450, SteepRise));
	// An upper floor, top at 320, from 1500 to 2400 both ways, with a hole 100 square from 1900 to 2000.
	Block(World, FVector(1500, 1500, 300), FVector(1900, 2400, 320));
	Block(World, FVector(2000, 1500, 300), FVector(2400, 2400, 320));
	Block(World, FVector(1900, 1500, 300), FVector(2000, 1900, 320));
	Block(World, FVector(1900, 2000, 300), FVector(2000, 2400, 320));
	// Something tagged to be left out, standing in the open.
	Block(World, FVector(-300, -300, 0), FVector(-200, -200, 200), TEXT("hunter_ignore"));

	TestEqual(TEXT("nothing is looked at until it is asked about"), Grid->GetNumColumnsLookedAt(), 0);

	// ---- Open ground
	FHunterCell Open;
	TestTrue(TEXT("a place on open ground is on the grid"), Grid->FindCell(FVector(0, 0, 90), Open));
	TestTrue(TEXT("in the square under it, on the ground"), Open.Column == FIntPoint(0, 0) && FMath::IsNearlyEqual(Grid->GetCellLocation(Open).Z, 0.0, 1.0));
	TestTrue(TEXT("only the squares round it have been looked at"), Grid->GetNumColumnsLookedAt() > 0 && Grid->GetNumColumnsLookedAt() <= 16 * 16 * 4);
	{
		const TArray<FHunterLink> Ways = Grid->GetLinks(Open);
		int32 Walks = 0;
		for (const FHunterLink& Link : Ways)
		{
			Walks += Link.Kind == EHunterLinkKind::Walk ? 1 : 0;
		}
		TestEqual(TEXT("open ground joins all eight squares round it"), Walks, 8);
		TestTrue(TEXT("straight steps cost one cell, corners a bit more"),
			Ways.ContainsByPredicate([](const FHunterLink& L) { return L.To.Column == FIntPoint(1, 0) && FMath::IsNearlyEqual(L.Cost, 50.f, 0.5f); })
			&& Ways.ContainsByPredicate([](const FHunterLink& L) { return L.To.Column == FIntPoint(1, 1) && FMath::IsNearlyEqual(L.Cost, 70.71f, 0.5f); }));
	}
	TestTrue(TEXT("something tagged hunter_ignore is left out"), At(Grid, -5, -5, 0.f).IsValid());

	// ---- The wall and its doorway
	TestFalse(TEXT("the wall's own square has nowhere to stand: not on top of it either"), Grid->IsCellValid(FHunterCell(FIntPoint(8, 0), 0)));
	const FHunterCell West = At(Grid, 7, 0, 0.f);
	const FHunterCell East = At(Grid, 9, 0, 0.f);
	TestTrue(TEXT("both sides of the wall are on the grid"), West.IsValid() && East.IsValid());
	TestFalse(TEXT("no way through the wall"), HasAnyLinkTo(Grid, West, FIntPoint(8, 0)) || HasAnyLinkTo(Grid, West, FIntPoint(8, 1)));
	const FHunterCell Doorway = At(Grid, 8, 5, 0.f);
	TestTrue(TEXT("the doorway is on the grid, under the wall over it"), Doorway.IsValid());
	TestTrue(TEXT("and leads through, both ways"), HasLink(Grid, At(Grid, 7, 5, 0.f), Doorway, EHunterLinkKind::Walk) && HasLink(Grid, Doorway, At(Grid, 9, 5, 0.f), EHunterLinkKind::Walk)
		&& HasLink(Grid, At(Grid, 9, 5, 0.f), Doorway, EHunterLinkKind::Walk));
	TestFalse(TEXT("no cutting the corner of the doorway"), HasAnyLinkTo(Grid, At(Grid, 7, 5, 0.f), FIntPoint(8, 4)) || HasAnyLinkTo(Grid, At(Grid, 7, 4, 0.f), FIntPoint(8, 5)));

	// ---- Steps and ledges
	const FHunterCell StepTop = At(Grid, 22, 14, 30.f);
	const FHunterCell BeforeStep = At(Grid, 19, 14, 0.f);
	TestTrue(TEXT("a step is on the grid"), StepTop.IsValid() && BeforeStep.IsValid());
	const FHunterCell StepEdge = At(Grid, 20, 14, 30.f);
	const FHunterCell BelowStep = At(Grid, 19, 14, 0.f);
	TestTrue(TEXT("and can be walked up and down"), StepEdge.IsValid() && BelowStep.IsValid() && HasLink(Grid, BelowStep, StepEdge, EHunterLinkKind::Walk) && HasLink(Grid, StepEdge, BelowStep, EHunterLinkKind::Walk));
	const FHunterCell LedgeTop = At(Grid, 21, 2, 150.f);
	const FHunterCell BelowLedge = At(Grid, 19, 2, 0.f);
	TestTrue(TEXT("a ledge's top is on the grid"), LedgeTop.IsValid() && BelowLedge.IsValid());
	TestFalse(TEXT("the foot of the ledge, right against it, is not"), At(Grid, 20, 2, 0.f).IsValid());
	TestTrue(TEXT("a ledge can be dropped off, over its edge"), HasLink(Grid, LedgeTop, BelowLedge, EHunterLinkKind::Drop));
	TestFalse(TEXT("but not climbed"), ClimbsAbove(Grid, BelowLedge, 100.0));
	TestFalse(TEXT("too low to stand under a table"), At(Grid, -4, 14, 0.f).IsValid());
	TestTrue(TEXT("but its top is a place, with headroom"), At(Grid, -4, 14, 120.f).IsValid());
	TestTrue(TEXT("the edge of the table top is not: no footing"), !At(Grid, -2, 14, 120.f).IsValid());

	// ---- Slopes
	const FHunterCell RampMiddle = At(Grid, 4, 22, 4.f * 50.f * FMath::Tan(FMath::DegreesToRadians(30.f)));
	const FHunterCell RampUp = At(Grid, 5, 22, 5.f * 50.f * FMath::Tan(FMath::DegreesToRadians(30.f)));
	const FHunterCell RampDown = At(Grid, 3, 22, 3.f * 50.f * FMath::Tan(FMath::DegreesToRadians(30.f)));
	TestTrue(TEXT("a gentle ramp is on the grid"), RampMiddle.IsValid() && RampUp.IsValid() && RampDown.IsValid());
	TestTrue(TEXT("and can be walked up and down"), HasLink(Grid, RampMiddle, RampUp, EHunterLinkKind::Walk) && HasLink(Grid, RampUp, RampMiddle, EHunterLinkKind::Walk)
		&& HasLink(Grid, RampDown, RampMiddle, EHunterLinkKind::Walk));
	const FHunterCell Platform = At(Grid, 10, 22, Rise);
	TestTrue(TEXT("onto the platform at the top"), Platform.IsValid() && HasLink(Grid, At(Grid, 9, 22, Rise), At(Grid, 10, 22, Rise), EHunterLinkKind::Walk)
		&& HasAnyLinkTo(Grid, At(Grid, 8, 22, 8.f * 50.f * FMath::Tan(FMath::DegreesToRadians(30.f))), FIntPoint(9, 22)));
	const FHunterCell SteepFoot = At(Grid, -1, 27, 0.f);
	TestTrue(TEXT("the foot of a steep ramp is on the grid"), SteepFoot.IsValid());
	TestFalse(TEXT("but a 60 degree ramp is too steep to walk up"), ClimbsAbove(Grid, SteepFoot, 20.0));

	// ---- Two floors and a hole
	FHunterCell Upstairs, Downstairs;
	TestTrue(TEXT("upstairs is found from a place upstairs"), Grid->FindCell(FVector(1700, 1700, 320 + 88), Upstairs) && FMath::IsNearlyEqual(Grid->GetCellLocation(Upstairs).Z, 320.0, 1.0));
	TestTrue(TEXT("downstairs from a place under it"), Grid->FindCell(FVector(1700, 1700, 88), Downstairs) && FMath::IsNearlyEqual(Grid->GetCellLocation(Downstairs).Z, 0.0, 1.0));
	TestTrue(TEXT("the same square, two layers, upstairs first"), Upstairs.Column == Downstairs.Column && Upstairs.Layer == 0 && Downstairs.Layer == 1);
	TestTrue(TEXT("the floor above leaves room to stand under it"), Grid->GetLinks(Downstairs).Num() == 8);
	const FHunterCell HoleBelow = At(Grid, 39, 39, 0.f);
	TestTrue(TEXT("under the hole is ground"), HoleBelow.IsValid() && !At(Grid, 39, 39, 320.f).IsValid());
	const FHunterCell BesideHole = At(Grid, 37, 39, 320.f);
	TestTrue(TEXT("the floor beside the hole is on the grid"), BesideHole.IsValid());
	TestFalse(TEXT("the very edge of the hole is not"), At(Grid, 38, 39, 320.f).IsValid());
	TestTrue(TEXT("a hunter upstairs can drop through the hole"), HasLink(Grid, BesideHole, HoleBelow, EHunterLinkKind::Drop));
	TestFalse(TEXT("but not climb back up through it"), ClimbsAbove(Grid, HoleBelow, 100.0) || ClimbsAbove(Grid, At(Grid, 38, 39, 0.f), 100.0));

	// ---- Rebuild
	const FHunterCell BeforeDoor = At(Grid, 7, 5, 0.f);
	Block(World, FVector(375, 190, 0), FVector(425, 310, 300));   // The doorway bricked up.
	TestTrue(TEXT("the grid keeps what it found until it is told to look again"), HasLink(Grid, BeforeDoor, Doorway, EHunterLinkKind::Walk));
	UHunterLibrary::RebuildHunterGrid(World);
	TestEqual(TEXT("Rebuild forgets everything"), Grid->GetNumColumnsLookedAt(), 0);
	TestFalse(TEXT("and then sees the doorway is shut"), At(Grid, 8, 5, 0.f).IsValid() || HasAnyLinkTo(Grid, At(Grid, 7, 5, 0.f), FIntPoint(8, 5)));

	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif
