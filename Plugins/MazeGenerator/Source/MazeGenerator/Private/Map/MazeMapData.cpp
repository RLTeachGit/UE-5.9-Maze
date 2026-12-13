/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "Map/MazeMapData.h"
#include "Maze/MazeGrid.h"
#include "Rooms/RoomLayout.h"

void AMazeMapData::SetMaze(const UMazeGrid* Source, float InCellSize)
{
	CellSize = InCellSize;
	Grid = NewObject<UMazeGrid>(this, NAME_None, RF_Transactional);
	Grid->CopyFrom(Source);
	Grid->ClearSteps();   // The carving history is not needed and would bloat the level file.
}

void AMazeMapData::SetRoomLayout(const URoomLayout* Source, float InTileSize, bool bInThinWalls)
{
	bThinWalls = bInThinWalls;
	CellSize = InTileSize;
	RoomLayout = NewObject<URoomLayout>(this, NAME_None, RF_Transactional);
	RoomLayout->CopyFrom(Source);
}
