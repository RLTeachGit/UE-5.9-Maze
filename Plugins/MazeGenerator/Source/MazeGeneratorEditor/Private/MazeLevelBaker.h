#pragma once

#include "CoreMinimal.h"
#include "MazeTypes.h"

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
