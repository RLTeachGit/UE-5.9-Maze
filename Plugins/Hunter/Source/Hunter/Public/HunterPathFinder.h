/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "HunterTypes.h"

class UHunterGrid;

/**
 * A*, on the hunter grid. Used by the grid's Find Path; not a Blueprint class.
 *
 * A* finds the cheapest route by always looking next at the cell that seems most promising: the one with the
 * lowest "cost so far + estimate of the cost still to go". The estimate is the straight-line distance to the goal,
 * which is never more than the real cost, so the first time the goal is reached the route is the cheapest there is.
 *
 * What makes hunters differ is only what a step costs each of them (their taste for parts of the level, walls,
 * others' routes, stairs, drops), how much they trust the estimate (Greed), and how long they are willing to look
 * (Planning Budget). The search itself is the same for all of them.
 */
class HUNTER_API FHunterPathFinder
{
public:
	FHunterPathFinder(UHunterGrid& InGrid, const FHunterRouteSettings& InSettings, const UObject* InHunter)
		: Grid(InGrid), Settings(InSettings), Hunter(InHunter) {}

	/** Plan from one cell to another. Returns true if the route reaches the goal. */
	bool FindPath(const FHunterCell& Start, const FHunterCell& Goal, FHunterPath& OutPath, bool bRecordSearch);

	/** What stepping along a link costs this hunter. */
	float StepCost(const FHunterCell& From, const FHunterLink& Link);

	/** This hunter's taste for a cell, from 0 (likes it as much as anywhere) to 1 (likes it least). Smooth across the level. */
	float Taste(const FHunterCell& Cell) const;

private:
	float Estimate(const FVector& From) const { return FVector::Distance(From, GoalLocation) * Settings.Greed; }

	UHunterGrid& Grid;
	FHunterRouteSettings Settings;
	const UObject* Hunter = nullptr;
	FVector GoalLocation = FVector::ZeroVector;
};
