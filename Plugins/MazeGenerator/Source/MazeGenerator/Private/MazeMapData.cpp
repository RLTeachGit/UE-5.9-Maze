#include "MazeMapData.h"
#include "MazeGrid.h"

void AMazeMapData::SetMaze(const UMazeGrid* Source, float InCellSize)
{
	CellSize = InCellSize;
	Grid = NewObject<UMazeGrid>(this, NAME_None, RF_Transactional);
	Grid->CopyFrom(Source);
	Grid->ClearSteps();   // The carving history is not needed and would bloat the level file.
}
