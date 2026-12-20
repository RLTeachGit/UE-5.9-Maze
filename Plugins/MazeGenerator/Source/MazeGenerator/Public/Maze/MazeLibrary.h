/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Maze/MazeTypes.h"
#include "MazeLibrary.generated.h"

class UMazeGrid;
class UStaticMesh;

/** Saving and loading maze files, plus helpers for turning a maze into meshes. */
UCLASS()
class MAZEGENERATOR_API UMazeLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Thickness of the floor built by the Maze actor and by baked levels. The top of the floor is at Z = 0. */
	static constexpr float FloorThickness = 20.f;

	/**
	 * Save a maze to a JSON file.
	 * @param FileName  A name such as "MyMaze" saves to the project's Saved/Mazes folder. A full path saves exactly there.
	 * @param FullPath  Where the file was written.
	 */
	UFUNCTION(BlueprintCallable, Category = "Maze|File")
	static bool ExportMazeToFile(const UMazeGrid* Grid, const FMazeBuildSettings& Settings, const FString& FileName, FString& FullPath);

	/**
	 * Load a maze from a JSON file made by Export Maze To File.
	 * @param FileName  A name such as "MyMaze" loads from the project's Saved/Mazes folder. A full path loads exactly that file.
	 * @return The loaded grid, or nothing if the file could not be read.
	 */
	UFUNCTION(BlueprintCallable, Category = "Maze|File", meta = (WorldContext = "WorldContextObject", DefaultToSelf = "WorldContextObject"))
	static UMazeGrid* ImportMazeFromFile(UObject* WorldContextObject, const FString& FileName, FMazeBuildSettings& Settings, bool& bSuccess);

	/**
	 * Tell any hunters (from the Hunter plugin) that the walls have changed, so they look at the level again.
	 * Room Levels and Mazes do it themselves whenever they build. It finds the hunter grid by name, so Maze
	 * Generator does not need the Hunter plugin: without it, this does nothing. Returns true if there were hunters to tell.
	 */
	UFUNCTION(BlueprintCallable, Category = "Maze", meta = (WorldContext = "WorldContextObject", DefaultToSelf = "WorldContextObject"))
	static bool TellHuntersLevelChanged(const UObject* WorldContextObject);

	/** Turn a file name into the full path used by the export and import nodes. */
	UFUNCTION(BlueprintPure, Category = "Maze|File")
	static FString GetMazeFilePath(const FString& FileName);

	/** The maze as JSON text, exactly as it would be written to a file. */
	UFUNCTION(BlueprintPure, Category = "Maze|File")
	static FString MazeToJsonString(const UMazeGrid* Grid, const FMazeBuildSettings& Settings);

	/** Fill a grid from JSON text. Returns false and explains why in Error if the text is not a valid maze. */
	UFUNCTION(BlueprintCallable, Category = "Maze|File")
	static bool MazeFromJsonString(const FString& Json, UMazeGrid* Grid, FMazeBuildSettings& Settings, FString& Error);

	/**
	 * A transform that stretches a mesh to exactly fill a box.
	 * The mesh's length runs along its X axis, so use the Rotation from a wall segment to turn it.
	 * @param Size          Size of the box: length, thickness, height.
	 * @param BottomCentre  Centre of the bottom face of the box.
	 */
	UFUNCTION(BlueprintPure, Category = "Maze|Mesh")
	static FTransform FitMeshToBox(const UStaticMesh* Mesh, FVector Size, FVector BottomCentre, FRotator Rotation);

	/** Transform for a wall mesh, relative to the maze origin. */
	UFUNCTION(BlueprintPure, Category = "Maze|Mesh")
	static FTransform GetWallTransform(const FMazeWallSegment& Segment, const UStaticMesh* Mesh, float WallThickness = 40.f, float WallHeight = 300.f);

	/** Transform for a corner post mesh, relative to the maze origin. */
	UFUNCTION(BlueprintPure, Category = "Maze|Mesh")
	static FTransform GetPostTransform(FVector PostLocation, const UStaticMesh* Mesh, float WallThickness = 40.f, float WallHeight = 300.f);

	/** Transform for one cell's floor tile, relative to the maze origin. */
	UFUNCTION(BlueprintPure, Category = "Maze|Mesh")
	static FTransform GetFloorTileTransform(FIntPoint Cell, const UStaticMesh* Mesh, float CellSize = 400.f);

	/** Transform for a single floor slab under the whole maze, relative to the maze origin. */
	UFUNCTION(BlueprintPure, Category = "Maze|Mesh")
	static FTransform GetFloorSlabTransform(const UMazeGrid* Grid, const UStaticMesh* Mesh, float CellSize = 400.f);
};
