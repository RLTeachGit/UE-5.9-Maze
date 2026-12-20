/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "HunterPathFinder.h"
#include "HunterGrid.h"
#include "Algo/Reverse.h"

namespace
{
	/** A cell waiting to be looked at, and how promising it seems: cost so far + estimate of the cost still to go. */
	struct FOpenCell
	{
		FHunterCell Cell;
		float Promise = 0.f;
		float CostSoFar = 0.f;
	};

	/** What A* remembers about each cell it has reached: the cheapest cost found to it, and where it came from. */
	struct FReached
	{
		float CostSoFar = 0.f;
		FHunterCell CameFrom;
		bool bLookedAt = false;
	};

	/** A number from 0 to 1 for a point of a lattice, the same every time for the same point and seed. */
	float LatticeValue(int32 X, int32 Y, int32 Z, int32 Seed)
	{
		uint32 Hash = uint32(X) * 73856093u ^ uint32(Y) * 19349663u ^ uint32(Z) * 83492791u ^ uint32(Seed) * 2654435761u;
		Hash ^= Hash >> 16;
		Hash *= 0x85ebca6bu;
		Hash ^= Hash >> 13;
		Hash *= 0xc2b2ae35u;
		Hash ^= Hash >> 16;
		return float(Hash & 0xFFFFFF) / float(0x1000000);
	}
}

float FHunterPathFinder::Taste(const FHunterCell& Cell) const
{
	// Value noise: a random value on a coarse lattice, blended smoothly between, so whole stretches of the level
	// are dearer for one hunter, not single cells. That is what makes routes go a different way, not just wobble.
	constexpr float Spacing = 4.f;   // Cells between lattice points.
	const float X = Cell.Column.X / Spacing;
	const float Y = Cell.Column.Y / Spacing;
	const int32 X0 = FMath::FloorToInt32(X);
	const int32 Y0 = FMath::FloorToInt32(Y);
	const float TX = FMath::SmoothStep(0.f, 1.f, X - X0);
	const float TY = FMath::SmoothStep(0.f, 1.f, Y - Y0);
	const int32 Floor = Cell.Layer;   // Layers above each other get their own tastes.
	const float Bottom = FMath::Lerp(LatticeValue(X0, Y0, Floor, Settings.VarietySeed), LatticeValue(X0 + 1, Y0, Floor, Settings.VarietySeed), TX);
	const float Top = FMath::Lerp(LatticeValue(X0, Y0 + 1, Floor, Settings.VarietySeed), LatticeValue(X0 + 1, Y0 + 1, Floor, Settings.VarietySeed), TX);
	return FMath::Lerp(Bottom, Top, TY);
}

float FHunterPathFinder::StepCost(const FHunterCell& From, const FHunterLink& Link)
{
	// The distance, made dearer by everything this hunter dislikes. Every part is 1 or more, so with Greed at 1
	// the estimate never overshoots and A* still finds this hunter's cheapest route.
	float Dearer = 1.f;
	if (Link.Kind == EHunterLinkKind::Drop)
	{
		Dearer *= Settings.DropCost;
	}
	else if (FMath::Abs(Grid.GetCellLocation(Link.To).Z - Grid.GetCellLocation(From).Z) > 5.f)
	{
		Dearer *= Settings.ClimbCost;
	}
	if (Settings.RouteVariety > 0.f)
	{
		Dearer *= 1.f + Settings.RouteVariety * 3.f * Taste(Link.To);
	}
	if (Settings.WallLiking != 0.f)
	{
		// How shut in the cell is: open floor has a way to all eight cells round it; along a wall three are missing.
		int32 Walks = 0;
		for (const FHunterLink& Next : Grid.GetLinks(Link.To))
		{
			Walks += Next.Kind == EHunterLinkKind::Walk ? 1 : 0;
		}
		const float ShutIn = FMath::Clamp((8 - Walks) / 3.f, 0.f, 1.f);
		const float Dislike = Settings.WallLiking > 0.f ? Settings.WallLiking * (1.f - ShutIn) : -Settings.WallLiking * ShutIn;
		Dearer *= 1.f + 2.f * Dislike;
	}
	if (Settings.Flanking > 0.f)
	{
		Dearer *= 1.f + Settings.Flanking * 3.f * Grid.GetOthersRouteWeight(Link.To.Column, Hunter);
	}
	return Link.Cost * Dearer;
}

bool FHunterPathFinder::FindPath(const FHunterCell& Start, const FHunterCell& Goal, FHunterPath& OutPath, bool bRecordSearch)
{
	OutPath = FHunterPath();
	if (!Grid.IsCellValid(Start) || !Grid.IsCellValid(Goal))
	{
		return false;
	}
	GoalLocation = Grid.GetCellLocation(Goal);

	TMap<FHunterCell, FReached> Reached;
	TArray<FOpenCell> Open;   // Kept as a heap: the most promising cell is always at the front.
	const auto MorePromising = [](const FOpenCell& A, const FOpenCell& B) { return A.Promise < B.Promise; };

	Reached.Add(Start, FReached());
	Open.HeapPush({ Start, Estimate(Grid.GetCellLocation(Start)), 0.f }, MorePromising);

	// If the goal cannot be reached, or the budget runs out, the route goes to the nearest place found instead.
	FHunterCell Nearest = Start;
	float NearestDistance = FVector::Distance(Grid.GetCellLocation(Start), GoalLocation);
	FHunterCell End = Start;
	bool bReached = false;

	while (Open.Num() > 0)
	{
		FOpenCell Next;
		Open.HeapPop(Next, MorePromising);
		FReached& Here = Reached.FindChecked(Next.Cell);
		if (Here.bLookedAt || Next.CostSoFar > Here.CostSoFar)
		{
			continue;   // Already looked at, by a cheaper way.
		}
		Here.bLookedAt = true;
		++OutPath.CellsLookedAt;
		const FVector HereLocation = Grid.GetCellLocation(Next.Cell);
		if (bRecordSearch)
		{
			OutPath.Searched.Add(HereLocation);
		}

		if (Next.Cell == Goal)
		{
			End = Goal;
			bReached = true;
			break;
		}
		const float Distance = FVector::Distance(HereLocation, GoalLocation);
		if (Distance < NearestDistance)
		{
			NearestDistance = Distance;
			Nearest = Next.Cell;
		}
		if (Settings.PlanningBudget > 0 && OutPath.CellsLookedAt >= Settings.PlanningBudget)
		{
			break;   // Run out of patience.
		}

		const float CostHere = Next.CostSoFar;
		for (const FHunterLink& Link : Grid.GetLinks(Next.Cell))
		{
			if ((Link.Kind == EHunterLinkKind::Drop && !Settings.bCanDrop) || (Hunter && Grid.IsBlockedFor(Link.To.Column, Hunter)))
			{
				continue;   // Not allowed, or found shut lately.
			}
			const float CostThere = CostHere + StepCost(Next.Cell, Link);
			FReached* There = Reached.Find(Link.To);
			if (There && (There->bLookedAt || There->CostSoFar <= CostThere))
			{
				continue;   // Already have a way there at least as cheap.
			}
			if (!There)
			{
				There = &Reached.Add(Link.To);
			}
			There->CostSoFar = CostThere;
			There->CameFrom = Next.Cell;
			Open.HeapPush({ Link.To, CostThere + Estimate(Grid.GetCellLocation(Link.To)), CostThere }, MorePromising);
		}
	}

	if (!bReached)
	{
		End = Nearest;
	}
	// Follow the trail of where each cell was reached from, back to the start.
	for (FHunterCell Cell = End; Cell.IsValid(); Cell = Reached.FindChecked(Cell).CameFrom)
	{
		OutPath.Cells.Add(Cell);
		if (Cell == Start)
		{
			break;
		}
	}
	Algo::Reverse(OutPath.Cells);
	for (const FHunterCell& Cell : OutPath.Cells)
	{
		OutPath.Points.Add(Grid.GetCellLocation(Cell));
	}
	OutPath.Cost = Reached.FindChecked(End).CostSoFar;
	OutPath.bReachesGoal = bReached;
	return bReached;
}
