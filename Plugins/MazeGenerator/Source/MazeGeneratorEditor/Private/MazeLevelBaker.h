/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "Maze/MazeTypes.h"

class UMazeGrid;
class UStaticMesh;
class UMaterialInterface;

/** Everything needed to turn a maze into a level. Meshes left empty use the engine cube. */
struct FMazeBakeParams
{
	const UMazeGrid* Grid = nullptr;
	FMazeBuildSettings Settings;
	UStaticMesh* WallMesh = nullptr;
	UStaticMesh* FloorMesh = nullptr;
	UMaterialInterface* WallMaterial = nullptr;
	UMaterialInterface* FloorMaterial = nullptr;

	/** Coloured markers in the start and end cells. */
	bool bMarkers = true;
	FLinearColor StartMarkerColor = FLinearColor(0.1f, 0.9f, 0.2f);
	FLinearColor EndMarkerColor = FLinearColor(1.f, 0.15f, 0.1f);
	float MarkerBeaconHeight = 1000.f;
	UMaterialInterface* MarkerMaterial = nullptr;
};

class URoomLayout;
class AStaticMeshActor;
class UWorld;
class AActor;

/** Everything needed to turn a room layout into a level. Meshes left empty use the engine cube. */
struct FRoomBakeParams
{
	/** Stairs between floors: rails round the openings, and how tall the steps are drawn. */
	bool bStairRails = true;
	float StairRailHeight = 100.f;
	float StepHeight = 20.f;
	const URoomLayout* Layout = nullptr;
	float TileSize = 100.f;
	float WallHeight = 300.f;
	float DoorHeight = 220.f;
	bool bRoof = false;
	bool bLightsUnderRoof = true;
	float LightBrightness = 40.f;
	FLinearColor LightColor = FLinearColor::White;
	UStaticMesh* WallMesh = nullptr;
	UStaticMesh* FloorMesh = nullptr;
	UMaterialInterface* WallMaterial = nullptr;
	UMaterialInterface* FloorMaterial = nullptr;
	UMaterialInterface* RoofMaterial = nullptr;
	/** Optional actor to put in every doorway, as well as the doorway markers. */
	UClass* DoorClass = nullptr;
	/** Stretch each door to fill its doorway. */
	bool bFitDoors = true;
	/** Thickness of the walls. Less than the tile size builds them through the middle of the wall tiles. */
	float WallThickness = 25.f;
	float WindowBottom = 100.f;
	float WindowTop = 220.f;
	bool bBlockWindows = true;
	/** What to put at P1, P2, ... and E1, E2, ... Places with nothing set get a Target Point tagged Pickup1, Enemy2 and so on. */
	TArray<UClass*> PickupClasses;
	TArray<UClass*> EnemyClasses;
	/** What to put on T tiles (a Room Teleporter class), and the start of the name of the map each one opens. */
	UClass* TeleporterClass = nullptr;
	FString TeleportLevelPrefix;

	bool bMarkers = true;
	FLinearColor StartMarkerColor = FLinearColor(0.1f, 0.9f, 0.2f);
	FLinearColor EndMarkerColor = FLinearColor(1.f, 0.15f, 0.1f);
	float MarkerBeaconHeight = 1000.f;
	UMaterialInterface* MarkerMaterial = nullptr;
};

namespace MazeLevelBaker
{
	/** Check a level path can be used and create an empty level there, leaving it open in the editor. */
	UWorld* CreateEmptyLevel(const FString& LevelPath, FString& OutPackageName, FText& OutError);

	AStaticMeshActor* SpawnMeshActor(UWorld* World, const FTransform& Transform, UStaticMesh* Mesh, UMaterialInterface* Material, const FString& Label, const FName& Folder);

	/** A marker pad and beacon, as the Maze and Room Level actors show on their start and end. */
	void SpawnMarker(UWorld* World, const FVector& Location, const FLinearColor& Color, float PadRadius, float BeaconHeight, UMaterialInterface* Material, const TCHAR* Label);

	/** Use Maze Game Mode in the level, so the player walks. */
	void UseMazeGameMode(UWorld* World);

	/** Sun, sky light, atmosphere and fog, all movable so nothing needs building. */
	void SpawnOutdoorLighting(UWorld* World, float Height);

	/** Save the level that is open. Returns false and explains in OutError if it could not be saved. */
	bool SaveLevel(const FString& PackageName, FText& OutError);

	/**
	 * Put a room layout into a world as ordinary actors: every floor, the stairs between them, doorway markers,
	 * a Player Start, an exit marker and lighting. What Bake Rooms To New Level fills its new level with.
	 */
	void SpawnRoomsInWorld(UWorld* World, const FRoomBakeParams& Params);

	/**
	 * Create a new level asset containing a room layout as ordinary Static Mesh actors, plus doorway markers,
	 * a Player Start, an exit marker and lighting. The new level is saved and left open in the editor.
	 */
	bool BakeRoomsToNewLevel(const FRoomBakeParams& Params, const FString& LevelPath, FText& OutError);

	/**
	 * Create a new level asset containing the maze as ordinary Static Mesh actors, plus a Player Start,
	 * an exit marker and lighting. The new level is saved and left open in the editor.
	 * @param LevelPath  Where to create it, e.g. "/Game/Mazes/MyMaze". Nothing may exist there already.
	 */
	bool BakeToNewLevel(const FMazeBakeParams& Params, const FString& LevelPath, FText& OutError);
}
