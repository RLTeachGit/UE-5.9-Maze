/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "Misc/AutomationTest.h"
#include "HunterGrid.h"
#include "HunterLibrary.h"
#include "HunterPathFinder.h"
#include "HunterTestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace HunterPathTest
{
	/** True if the route goes through a square. */
	bool PassesThrough(const FHunterPath& Path, FIntPoint Column)
	{
		return Path.Cells.ContainsByPredicate([Column](const FHunterCell& Cell) { return Cell.Column == Column; });
	}

	/** True if every step of the route is to a square next to the last, or two along for a drop. */
	bool StepsAreJoined(const FHunterPath& Path)
	{
		for (int32 Index = 1; Index < Path.Cells.Num(); ++Index)
		{
			const FIntPoint Step = Path.Cells[Index].Column - Path.Cells[Index - 1].Column;
			if (FMath::Max(FMath::Abs(Step.X), FMath::Abs(Step.Y)) > 2 || Step == FIntPoint::ZeroValue)
			{
				return false;
			}
		}
		return true;
	}

	double BiggestDrop(const FHunterPath& Path)
	{
		double Biggest = 0.0;
		for (int32 Index = 1; Index < Path.Points.Num(); ++Index)
		{
			Biggest = FMath::Max(Biggest, Path.Points[Index - 1].Z - Path.Points[Index].Z);
		}
		return Biggest;
	}

	double AverageX(const FHunterPath& Path)
	{
		double Total = 0.0;
		for (const FVector& Point : Path.Points)
		{
			Total += Point.X;
		}
		return Path.Points.Num() > 0 ? Total / Path.Points.Num() : 0.0;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHunterPathTest, "Hunter.Path",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FHunterPathTest::RunTest(const FString& Parameters)
{
	using namespace HunterTestWorld;
	using namespace HunterPathTest;

	UWorld* World = MakeWorld();
	UHunterGrid* Grid = World->GetSubsystem<UHunterGrid>();
	FHunterGridSettings GridSettings = Grid->GetSettings();
	GridSettings.Origin = FVector2D::ZeroVector;
	Grid->SetSettings(GridSettings);

	// The ground.
	Block(World, FVector(-500, -500, -20), FVector(3500, 3500, 0));
	// Two rooms side by side, joined by two doorways the same distance from the middle: y 200 to 300 and 700 to 800.
	WallAlongX(World, 0.f, 487.5f, 1512.5f);
	WallAlongX(World, 1000.f, 487.5f, 1512.5f);
	WallAlongY(World, 500.f, 0.f, 1000.f);
	WallAlongY(World, 1500.f, 0.f, 1000.f);
	WallAlongY(World, 1000.f, 0.f, 200.f);
	WallAlongY(World, 1000.f, 300.f, 700.f);
	WallAlongY(World, 1000.f, 800.f, 1000.f);
	const FVector WestRoom(700, 500, 90);
	const FVector EastRoom(1300, 500, 90);
	const FIntPoint SouthDoor(20, 5);
	const FIntPoint NorthDoor(20, 15);
	// A long wall to go round, at x 2500 from the edge of the ground to y 3000.
	WallAlongY(World, 2500.f, -520.f, 3000.f);
	// A closed room with no way in, x 3000 to 3300, y 1000 to 1300.
	WallAlongX(World, 1000.f, 2987.5f, 3312.5f);
	WallAlongX(World, 1300.f, 2987.5f, 3312.5f);
	WallAlongY(World, 3000.f, 1000.f, 1300.f);
	WallAlongY(World, 3300.f, 1000.f, 1300.f);
	// An upper floor, top at 320, x and y 1500 to 2300, with a hole from 1900 to 2000, and a ramp up to it from x 900.
	Block(World, FVector(1500, 1500, 300), FVector(1900, 2300, 320));
	Block(World, FVector(2000, 1500, 300), FVector(2300, 2300, 320));
	Block(World, FVector(1900, 1500, 300), FVector(2000, 1900, 320));
	Block(World, FVector(1900, 2000, 300), FVector(2000, 2300, 320));
	const float RampAngle = FMath::RadiansToDegrees(FMath::Atan2(320.f, 600.f));
	const FVector RampNormal(-FMath::Sin(FMath::DegreesToRadians(RampAngle)), 0.0, FMath::Cos(FMath::DegreesToRadians(RampAngle)));
	Box(World, FVector(1200, 1700, 160) - RampNormal * 10.0, FVector(600.0 / FMath::Cos(FMath::DegreesToRadians(RampAngle)), 200.0, 20.0), RampAngle);
	// Something to go round in the open, x 100 to 300, y 2400 to 2800.
	Block(World, FVector(100, 2400, 0), FVector(300, 2800, 300));

	const FHunterRouteSettings Shortest;

	// ---- The shortest way, in the open
	{
		FHunterPath Path;
		TestTrue(TEXT("a route across open ground reaches the goal"), Grid->FindPath(FVector(-300, 2100, 90), FVector(700, 2100, 90), Shortest, Path));
		TestTrue(TEXT("and is the straight line"), FMath::IsNearlyEqual(Path.Cost, 1000.f, 10.f) && Path.Cells.Num() == 21);
		FHunterCell Start, Goal;
		Grid->FindCell(FVector(-300, 2100, 90), Start);
		Grid->FindCell(FVector(700, 2100, 90), Goal);
		TestTrue(TEXT("from the start's cell to the goal's"), Path.Cells.Num() > 1 && Path.Cells[0] == Start && Path.Cells.Last() == Goal);
		TestTrue(TEXT("one step at a time"), StepsAreJoined(Path) && Path.Points.Num() == Path.Cells.Num());
		TestEqual(TEXT("Find Hunter Path gives the same route"), UHunterLibrary::FindHunterPath(World, FVector(-300, 2100, 90), FVector(700, 2100, 90), Shortest).Cells.Num(), Path.Cells.Num());
	}

	// ---- Through a doorway
	FHunterPath FirstChoice;
	TestTrue(TEXT("a route between rooms reaches the goal"), Grid->FindPath(WestRoom, EastRoom, Shortest, FirstChoice));
	const bool bSouth = PassesThrough(FirstChoice, SouthDoor);
	TestTrue(TEXT("through one of the doorways"), bSouth != PassesThrough(FirstChoice, NorthDoor));
	TestTrue(TEXT("one step at a time, never through the wall"), StepsAreJoined(FirstChoice) && !PassesThrough(FirstChoice, FIntPoint(20, 10)));

	// ---- Route personality
	{
		int32 South = 0, North = 0, Same = 0;
		FHunterRouteSettings Plain;
		FHunterRouteSettings Tasteful;
		Tasteful.RouteVariety = 1.f;
		for (int32 Seed = 1; Seed <= 12; ++Seed)
		{
			Plain.VarietySeed = Seed;
			Tasteful.VarietySeed = Seed;
			FHunterPath Path;
			Grid->FindPath(WestRoom, EastRoom, Tasteful, Path);
			South += PassesThrough(Path, SouthDoor) ? 1 : 0;
			North += PassesThrough(Path, NorthDoor) ? 1 : 0;
			Grid->FindPath(WestRoom, EastRoom, Plain, Path);
			Same += PassesThrough(Path, bSouth ? SouthDoor : NorthDoor) ? 1 : 0;
		}
		TestEqual(TEXT("with no Route Variety, the seed makes no difference"), Same, 12);
		TestTrue(TEXT("with Route Variety, hunters with different seeds use different doorways"), South > 0 && North > 0 && South + North == 12);
		Tasteful.VarietySeed = 5;
		FHunterPath Again1, Again2;
		Grid->FindPath(WestRoom, EastRoom, Tasteful, Again1);
		Grid->FindPath(WestRoom, EastRoom, Tasteful, Again2);
		TestTrue(TEXT("the same hunter always takes the same route"), Again1.Cells == Again2.Cells);
	}

	// ---- Flanking
	{
		AActor* First = Block(World, FVector(-450, -450, 0), FVector(-440, -440, 10), TEXT("hunter_ignore"));
		AActor* Second = Block(World, FVector(-430, -430, 0), FVector(-420, -420, 10), TEXT("hunter_ignore"));
		FHunterRouteSettings Flanker;
		Flanker.Flanking = 1.f;
		Grid->ClaimRoute(First, FirstChoice);
		FHunterPath Path;
		Grid->FindPath(WestRoom, EastRoom, Flanker, Path, Second);
		TestTrue(TEXT("a flanker takes the other doorway from the hunter ahead of it"), PassesThrough(Path, bSouth ? NorthDoor : SouthDoor));
		Grid->FindPath(WestRoom, EastRoom, Flanker, Path, First);
		TestTrue(TEXT("its own route does not put it off"), PassesThrough(Path, bSouth ? SouthDoor : NorthDoor));
		Grid->FindPath(WestRoom, EastRoom, Shortest, Path, Second);
		TestTrue(TEXT("a hunter without Flanking does not care"), PassesThrough(Path, bSouth ? SouthDoor : NorthDoor));
		Grid->ReleaseRoute(First);
		Grid->FindPath(WestRoom, EastRoom, Flanker, Path, Second);
		TestTrue(TEXT("once the first lets its route go, the flanker takes the shortest"), PassesThrough(Path, bSouth ? SouthDoor : NorthDoor));
	}

	// ---- Planning budget
	{
		FHunterPath Path;
		TestTrue(TEXT("round a long wall, a hunter who plans fully gets there"), Grid->FindPath(FVector(2300, 0, 90), FVector(2700, 0, 90), Shortest, Path) && Path.Cost > 5000.f);
		const int32 FullLook = Path.CellsLookedAt;
		FHunterRouteSettings Dim;
		Dim.PlanningBudget = 30;
		TestFalse(TEXT("a dim one runs out of patience"), Grid->FindPath(FVector(2300, 0, 90), FVector(2700, 0, 90), Dim, Path));
		TestEqual(TEXT("after looking at its budget of cells"), Path.CellsLookedAt, 30);
		TestTrue(TEXT("and heads for the nearest place it found: up against the wall"), Path.Cells.Num() > 1 && Path.Points.Last().X > 2400.0 && !Path.bReachesGoal);
		TestTrue(TEXT("planning fully looked at many more"), FullLook > 300);
	}

	// ---- No way there
	{
		FHunterPath Path;
		TestFalse(TEXT("there is no route into a closed room"), Grid->FindPath(FVector(2700, 500, 90), FVector(3150, 1150, 90), Shortest, Path));
		TestTrue(TEXT("so the route goes as close as it can"), Path.Points.Num() > 0 && FVector::Dist2D(Path.Points.Last(), FVector(3150, 1150, 0)) < 300.0);
	}

	// ---- Greed
	{
		FHunterPath Careful, Hasty;
		FHunterRouteSettings Greedy;
		Greedy.Greed = 3.f;
		Grid->FindPath(FVector(-300, 2600, 90), FVector(700, 2600, 90), Shortest, Careful);
		Grid->FindPath(FVector(-300, 2600, 90), FVector(700, 2600, 90), Greedy, Hasty);
		TestTrue(TEXT("both get round the block"), Careful.bReachesGoal && Hasty.bReachesGoal);
		TestTrue(TEXT("a greedy hunter looks at fewer cells"), Hasty.CellsLookedAt < Careful.CellsLookedAt);
		TestTrue(TEXT("but its route is never shorter"), Hasty.Cost >= Careful.Cost - 0.5f);
	}

	// ---- Walls
	{
		FHunterPath Creeping, Bold;
		FHunterRouteSettings Creeper, Middler;
		Creeper.WallLiking = 1.f;
		Middler.WallLiking = -1.f;
		Grid->FindPath(FVector(2350, -300, 90), FVector(2350, 1300, 90), Creeper, Creeping);
		Grid->FindPath(FVector(2350, -300, 90), FVector(2350, 1300, 90), Middler, Bold);
		TestTrue(TEXT("a hunter that likes walls creeps along the long wall"), Creeping.bReachesGoal && AverageX(Creeping) > 2420.0);
		TestTrue(TEXT("one that does not keeps away from it"), Bold.bReachesGoal && AverageX(Bold) < AverageX(Creeping) - 30.0);
	}

	// ---- Floors
	{
		FHunterPath Up;
		TestTrue(TEXT("upstairs can be reached from the ground"), Grid->FindPath(FVector(1200, 2100, 90), FVector(2100, 2100, 408), Shortest, Up));
		TestTrue(TEXT("by the ramp"), Up.Points.ContainsByPredicate([](const FVector& P) { return P.Z > 100.0 && P.Z < 250.0 && P.Y > 1590.0 && P.Y < 1810.0; })
			&& Up.Points.Last().Z > 300.0 && BiggestDrop(Up) < 1.0);
		FHunterPath Down;
		TestTrue(TEXT("downstairs can be reached from upstairs"), Grid->FindPath(FVector(2100, 2100, 408), FVector(1950, 1950, 90), Shortest, Down));
		TestTrue(TEXT("quickest through the hole"), BiggestDrop(Down) > 250.0 && Down.Cells.Num() < 15);
		FHunterRouteSettings Careful;
		Careful.bCanDrop = false;
		FHunterPath Walked;
		TestTrue(TEXT("a hunter that may not drop goes down the ramp instead"), Grid->FindPath(FVector(2100, 2100, 408), FVector(1950, 1950, 90), Careful, Walked)
			&& BiggestDrop(Walked) < 60.0 && Walked.Cells.Num() > Down.Cells.Num());
	}

	// ---- Seeing it work
	{
		FHunterPath Path;
		Grid->FindPath(WestRoom, EastRoom, Shortest, Path, nullptr, true);
		TestEqual(TEXT("Record Search keeps every cell A* looked at"), Path.Searched.Num(), Path.CellsLookedAt);
		Grid->FindPath(WestRoom, EastRoom, Shortest, Path);
		TestEqual(TEXT("and nothing without it"), Path.Searched.Num(), 0);
		UHunterLibrary::ShowHunterPath(World, Path);
	}

	RemoveWorld(World);
	return true;
}

#endif
