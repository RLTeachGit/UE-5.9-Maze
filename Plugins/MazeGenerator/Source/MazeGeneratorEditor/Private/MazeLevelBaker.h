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

namespace MazeLevelBaker
{
	/**
	 * Create a new level asset containing the maze as ordinary Static Mesh actors, plus a Player Start,
	 * an exit marker and lighting. The new level is saved and left open in the editor.
	 * @param LevelPath  Where to create it, e.g. "/Game/Mazes/MyMaze". Nothing may exist there already.
	 */
	bool BakeToNewLevel(const FMazeBakeParams& Params, const FString& LevelPath, FText& OutError);
}
