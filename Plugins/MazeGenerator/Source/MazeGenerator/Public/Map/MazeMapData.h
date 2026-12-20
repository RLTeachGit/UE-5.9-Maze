/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Info.h"
#include "MazeMapData.generated.h"

class UMazeGrid;
class URoomLayout;

/**
 * Holds the layout of a maze or a room level that has been baked into a level, so the Maze Map widget can still draw it.
 * Cell (0, 0) is centred on this actor. Moving walls by hand does not update this data.
 */
UCLASS()
class MAZEGENERATOR_API AMazeMapData : public AInfo
{
	GENERATED_BODY()

public:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Instanced, Category = "Maze")
	TObjectPtr<UMazeGrid> Grid;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Maze")
	float CellSize = 400.f;

	/** Set instead of Grid when the level was baked from a Room Level actor. Cell Size is then the size of one tile. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Instanced, Category = "Maze")
	TObjectPtr<URoomLayout> RoomLayout;

	/** With a Room Layout that has more than one floor: how far each floor is above the one below. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Maze")
	float FloorHeight = 320.f;

	/** Store a copy of a grid in this actor. */
	void SetMaze(const UMazeGrid* Source, float InCellSize);

	/** With a Room Layout: the walls are thinner than their tiles, so the map draws them as single lines. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Maze")
	bool bThinWalls = false;

	/** Store a copy of a room layout in this actor. */
	void SetRoomLayout(const URoomLayout* Source, float InTileSize, bool bInThinWalls = false);
};
