/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "MazeTypes.generated.h"

MAZEGENERATOR_API DECLARE_LOG_CATEGORY_EXTERN(LogMaze, Log, All);

/**
 * The four sides of a maze cell.
 * A cell is addressed by (X, Y). North is +Y, East is +X, South is -Y, West is -X.
 */
UENUM(BlueprintType)
enum class EMazeDirection : uint8
{
	North,
	East,
	South,
	West
};

/** One square of the maze. A side that is "open" has no wall and can be walked through. */
USTRUCT(BlueprintType)
struct MAZEGENERATOR_API FMazeCell
{
	GENERATED_BODY()

	/** Grid position of this cell: X is the column, Y is the row. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze")
	FIntPoint Coord = FIntPoint::ZeroValue;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze")
	bool bOpenNorth = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze")
	bool bOpenEast = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze")
	bool bOpenSouth = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze")
	bool bOpenWest = false;

	bool IsOpen(EMazeDirection Direction) const;
	void SetOpen(EMazeDirection Direction, bool bOpen);

	/** Number of open sides. 1 means this cell is a dead end. */
	int32 NumOpenSides() const;
};

/** One carving action: the wall between two neighbouring cells was removed. */
USTRUCT(BlueprintType)
struct MAZEGENERATOR_API FMazeStep
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze")
	FIntPoint From = FIntPoint::ZeroValue;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze")
	FIntPoint To = FIntPoint::ZeroValue;

	/** Direction travelled from From to reach To. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze")
	EMazeDirection Direction = EMazeDirection::North;
};

/** A single piece of wall, ready to be turned into a mesh. Locations are relative to the maze origin. */
USTRUCT(BlueprintType)
struct MAZEGENERATOR_API FMazeWallSegment
{
	GENERATED_BODY()

	/** The cell this wall belongs to. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze")
	FIntPoint Cell = FIntPoint::ZeroValue;

	/** Which side of that cell the wall is on. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze")
	EMazeDirection Side = EMazeDirection::North;

	/** Centre of the wall at floor level. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze")
	FVector Location = FVector::ZeroVector;

	/** Yaw 0 for walls that run along X, yaw 90 for walls that run along Y. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze")
	FRotator Rotation = FRotator::ZeroRotator;

	/** Length of the wall, not counting the corner posts at each end. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze")
	float Length = 0.f;
};

/** The size settings used to turn a maze grid into geometry. Saved with a maze file. */
USTRUCT(BlueprintType)
struct MAZEGENERATOR_API FMazeBuildSettings
{
	GENERATED_BODY()

	/** Distance between the centres of neighbouring cells. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze", meta = (ClampMin = "10.0"))
	float CellSize = 400.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze", meta = (ClampMin = "1.0"))
	float WallHeight = 300.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze", meta = (ClampMin = "1.0"))
	float WallThickness = 40.f;

	/** The seed the maze was generated from. Information only when loading a file. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze")
	int32 Seed = 0;

	/** Name of the algorithm that made the maze. Information only when loading a file. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze")
	FString AlgorithmName;
};
