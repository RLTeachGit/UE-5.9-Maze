/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Maze/MazeTypes.h"
#include "MazeGrid.generated.h"

/**
 * The maze itself: a rectangle of cells and the walls between them.
 * A new grid starts with every wall closed. Algorithms call Carve Passage to open walls.
 */
UCLASS(BlueprintType)
class MAZEGENERATOR_API UMazeGrid : public UObject
{
	GENERATED_BODY()

public:
	/** Create a new grid with every wall closed. */
	UFUNCTION(BlueprintCallable, Category = "Maze", meta = (WorldContext = "WorldContextObject", DefaultToSelf = "WorldContextObject"))
	static UMazeGrid* CreateMazeGrid(UObject* WorldContextObject, int32 Width = 10, int32 Height = 10);

	/** Resize the grid, close every wall and forget all recorded steps. */
	UFUNCTION(BlueprintCallable, Category = "Maze")
	void Initialize(int32 InWidth, int32 InHeight);

	/** Close every wall and forget all recorded steps, keeping the same size. */
	UFUNCTION(BlueprintCallable, Category = "Maze")
	void Reset();

	UFUNCTION(BlueprintPure, Category = "Maze")
	int32 GetWidth() const { return Width; }

	UFUNCTION(BlueprintPure, Category = "Maze")
	int32 GetHeight() const { return Height; }

	UFUNCTION(BlueprintPure, Category = "Maze")
	int32 GetNumCells() const { return Cells.Num(); }

	/** True if the coordinate is inside the grid. */
	UFUNCTION(BlueprintPure, Category = "Maze")
	bool IsValidCell(FIntPoint Cell) const;

	/** Get a copy of a cell. Returns a closed cell if the coordinate is outside the grid. */
	UFUNCTION(BlueprintPure, Category = "Maze")
	FMazeCell GetCell(FIntPoint Cell) const;

	/** Every cell in the grid, row by row starting at (0, 0). */
	UFUNCTION(BlueprintPure, Category = "Maze")
	const TArray<FMazeCell>& GetAllCells() const { return Cells; }

	/** True if there is a wall on that side of the cell. The outer edge of the grid always has a wall. */
	UFUNCTION(BlueprintPure, Category = "Maze")
	bool HasWall(FIntPoint Cell, EMazeDirection Direction) const;

	/** True if the cell has had at least one wall opened. Useful when writing an algorithm. */
	UFUNCTION(BlueprintPure, Category = "Maze")
	bool IsVisited(FIntPoint Cell) const;

	/** The cell next to this one in a direction. Returns false if that would be outside the grid. */
	UFUNCTION(BlueprintPure, Category = "Maze")
	bool GetNeighbour(FIntPoint Cell, EMazeDirection Direction, FIntPoint& Neighbour) const;

	/** All cells next to this one that are inside the grid, whether or not a wall is in the way. */
	UFUNCTION(BlueprintPure, Category = "Maze")
	TArray<FIntPoint> GetNeighbours(FIntPoint Cell) const;

	/** Neighbouring cells that have not been visited yet. */
	UFUNCTION(BlueprintPure, Category = "Maze")
	TArray<FIntPoint> GetUnvisitedNeighbours(FIntPoint Cell) const;

	/** Neighbouring cells that can be walked to from this one (no wall in the way). */
	UFUNCTION(BlueprintPure, Category = "Maze")
	TArray<FIntPoint> GetOpenNeighbours(FIntPoint Cell) const;

	/** The direction from one cell to a cell right next to it. Returns false if they are not neighbours. */
	UFUNCTION(BlueprintPure, Category = "Maze")
	static bool GetDirectionBetween(FIntPoint From, FIntPoint To, EMazeDirection& Direction);

	/** Remove the wall on one side of a cell, joining it to its neighbour. Records a step. Returns false if nothing changed. */
	UFUNCTION(BlueprintCallable, Category = "Maze")
	bool CarvePassage(FIntPoint Cell, EMazeDirection Direction);

	/** Remove the wall between two cells that are next to each other. Records a step. Returns false if nothing changed. */
	UFUNCTION(BlueprintCallable, Category = "Maze")
	bool CarvePassageBetween(FIntPoint From, FIntPoint To);

	/** Put a wall back on one side of a cell. Returns false if nothing changed. */
	UFUNCTION(BlueprintCallable, Category = "Maze")
	bool AddWall(FIntPoint Cell, EMazeDirection Direction);

	/** Forget the recorded steps but keep the walls as they are. */
	UFUNCTION(BlueprintCallable, Category = "Maze")
	void ClearSteps() { Steps.Reset(); }

	/** Every carve made since the grid was last reset, in order. Used to replay generation. */
	UFUNCTION(BlueprintPure, Category = "Maze")
	const TArray<FMazeStep>& GetSteps() const { return Steps; }

	/** Cells with exactly one open side. */
	UFUNCTION(BlueprintPure, Category = "Maze")
	TArray<FIntPoint> GetDeadEnds() const;

	/**
	 * Shortest route between two cells, including both ends.
	 * Returns an empty array if there is no route.
	 */
	UFUNCTION(BlueprintPure, Category = "Maze")
	TArray<FIntPoint> FindPath(FIntPoint Start, FIntPoint End) const;

	/** True if every cell can be reached from every other cell. */
	UFUNCTION(BlueprintPure, Category = "Maze")
	bool IsFullyConnected() const;

	/** Number of open walls between cells. A perfect maze has exactly (cells - 1). */
	UFUNCTION(BlueprintPure, Category = "Maze")
	int32 GetNumPassages() const;

	/** Centre of a cell at floor level, relative to the maze origin. Cell (0, 0) is centred on the origin. */
	UFUNCTION(BlueprintPure, Category = "Maze")
	static FVector CellToLocalLocation(FIntPoint Cell, float CellSize = 400.f);

	/** The cell that contains a location given relative to the maze origin. May be outside the grid. */
	UFUNCTION(BlueprintPure, Category = "Maze")
	static FIntPoint LocalLocationToCell(FVector LocalLocation, float CellSize = 400.f);

	/**
	 * Every wall currently standing, ready to be turned into meshes.
	 * Each wall between two cells appears once. Walls are shortened by Wall Thickness so corner posts fit between them.
	 */
	UFUNCTION(BlueprintPure, Category = "Maze")
	TArray<FMazeWallSegment> GetWallSegments(float CellSize = 400.f, float WallThickness = 40.f) const;

	/** Locations of the corner posts that fill the gaps where walls meet, relative to the maze origin. */
	UFUNCTION(BlueprintPure, Category = "Maze")
	TArray<FVector> GetPostLocations(float CellSize = 400.f) const;

	/** The step to take in grid coordinates to move one cell in a direction. */
	UFUNCTION(BlueprintPure, Category = "Maze")
	static FIntPoint DirectionToOffset(EMazeDirection Direction);

	UFUNCTION(BlueprintPure, Category = "Maze")
	static EMazeDirection OppositeDirection(EMazeDirection Direction);

	/** Copy size, walls, steps, start and end from another grid. */
	UFUNCTION(BlueprintCallable, Category = "Maze")
	void CopyFrom(const UMazeGrid* Other);

	/** Where the player enters the maze. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze")
	FIntPoint StartCell = FIntPoint::ZeroValue;

	/** The goal of the maze. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze")
	FIntPoint EndCell = FIntPoint::ZeroValue;

	/** Set open sides directly without recording steps. Used when loading a maze file. */
	void SetCellOpenMask(FIntPoint Cell, uint8 Mask);
	uint8 GetCellOpenMask(FIntPoint Cell) const;

	/** Make both sides of every wall agree, and close anything that opens onto the outer edge. */
	void Normalize();

private:
	int32 CellIndex(FIntPoint Cell) const { return Cell.Y * Width + Cell.X; }

	UPROPERTY()
	int32 Width = 0;

	UPROPERTY()
	int32 Height = 0;

	UPROPERTY()
	TArray<FMazeCell> Cells;

	UPROPERTY()
	TArray<FMazeStep> Steps;
};
