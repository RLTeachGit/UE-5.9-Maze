/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Templates/SubclassOf.h"
#include "Math/RandomStream.h"
#include "MazeAlgorithm.generated.h"

class UMazeGrid;

/**
 * Base class for a maze generation algorithm.
 *
 * To write your own in Blueprints: create a Blueprint class with Maze Algorithm as the parent,
 * override the Generate event, and call Carve Passage on the grid to open walls.
 * Use the "from Stream" random nodes with the Random pin so the same seed always gives the same maze.
 * Your class then appears in the Algorithm dropdown on the Maze actor.
 */
UCLASS(Abstract, Blueprintable, BlueprintType)
class MAZEGENERATOR_API UMazeAlgorithm : public UObject
{
	GENERATED_BODY()

public:
	/**
	 * Carve a maze into the grid. The grid arrives with every wall closed.
	 * @param Grid    The grid to carve into.
	 * @param Random  Seeded random numbers. Use this for every random choice.
	 */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Maze")
	void Generate(UMazeGrid* Grid, const FRandomStream& Random);
	virtual void Generate_Implementation(UMazeGrid* Grid, const FRandomStream& Random);

	/** Run an algorithm class on a grid. The grid is reset first. Returns false if the class is not set. */
	UFUNCTION(BlueprintCallable, Category = "Maze")
	static bool GenerateMazeGrid(UMazeGrid* Grid, TSubclassOf<UMazeAlgorithm> AlgorithmClass, int32 Seed);
};

/**
 * Recursive backtracker (depth-first search).
 * Walks to a random unvisited neighbour until stuck, then backs up. Makes long, winding corridors.
 */
UCLASS(meta = (DisplayName = "Recursive Backtracker"))
class MAZEGENERATOR_API UMazeAlgorithm_RecursiveBacktracker : public UMazeAlgorithm
{
	GENERATED_BODY()

public:
	virtual void Generate_Implementation(UMazeGrid* Grid, const FRandomStream& Random) override;
};

/**
 * Prim's algorithm.
 * Grows the maze outwards from the start by joining a random bordering cell each time. Makes many short dead ends.
 */
UCLASS(meta = (DisplayName = "Prim"))
class MAZEGENERATOR_API UMazeAlgorithm_Prim : public UMazeAlgorithm
{
	GENERATED_BODY()

public:
	virtual void Generate_Implementation(UMazeGrid* Grid, const FRandomStream& Random) override;
};

/**
 * Kruskal's algorithm.
 * Visits every wall in a random order and removes it if the cells on each side are not already joined.
 */
UCLASS(meta = (DisplayName = "Kruskal"))
class MAZEGENERATOR_API UMazeAlgorithm_Kruskal : public UMazeAlgorithm
{
	GENERATED_BODY()

public:
	virtual void Generate_Implementation(UMazeGrid* Grid, const FRandomStream& Random) override;
};
