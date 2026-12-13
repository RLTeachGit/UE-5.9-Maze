/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "Maze/MazeGrid.h"
#include "UObject/Package.h"

DEFINE_LOG_CATEGORY(LogMaze);

namespace
{
	const EMazeDirection AllDirections[4] =
	{
		EMazeDirection::North, EMazeDirection::East, EMazeDirection::South, EMazeDirection::West
	};
}

// ---------------------------------------------------------------- FMazeCell

bool FMazeCell::IsOpen(EMazeDirection Direction) const
{
	switch (Direction)
	{
	case EMazeDirection::North: return bOpenNorth;
	case EMazeDirection::East:  return bOpenEast;
	case EMazeDirection::South: return bOpenSouth;
	default:                    return bOpenWest;
	}
}

void FMazeCell::SetOpen(EMazeDirection Direction, bool bOpen)
{
	switch (Direction)
	{
	case EMazeDirection::North: bOpenNorth = bOpen; break;
	case EMazeDirection::East:  bOpenEast = bOpen; break;
	case EMazeDirection::South: bOpenSouth = bOpen; break;
	default:                    bOpenWest = bOpen; break;
	}
}

int32 FMazeCell::NumOpenSides() const
{
	return (bOpenNorth ? 1 : 0) + (bOpenEast ? 1 : 0) + (bOpenSouth ? 1 : 0) + (bOpenWest ? 1 : 0);
}

// ---------------------------------------------------------------- UMazeGrid

UMazeGrid* UMazeGrid::CreateMazeGrid(UObject* WorldContextObject, int32 InWidth, int32 InHeight)
{
	UObject* Outer = WorldContextObject ? WorldContextObject : static_cast<UObject*>(GetTransientPackage());
	UMazeGrid* Grid = NewObject<UMazeGrid>(Outer);
	Grid->Initialize(InWidth, InHeight);
	return Grid;
}

void UMazeGrid::Initialize(int32 InWidth, int32 InHeight)
{
	Width = FMath::Clamp(InWidth, 1, 1000);
	Height = FMath::Clamp(InHeight, 1, 1000);
	StartCell = FIntPoint(0, 0);
	EndCell = FIntPoint(Width - 1, Height - 1);
	Reset();
}

void UMazeGrid::Reset()
{
	Cells.Reset(Width * Height);
	Cells.SetNum(Width * Height);
	for (int32 Y = 0; Y < Height; ++Y)
	{
		for (int32 X = 0; X < Width; ++X)
		{
			Cells[Y * Width + X].Coord = FIntPoint(X, Y);
		}
	}
	Steps.Reset();
}

void UMazeGrid::CopyFrom(const UMazeGrid* Other)
{
	if (!Other || Other == this)
	{
		return;
	}
	Width = Other->Width;
	Height = Other->Height;
	Cells = Other->Cells;
	Steps = Other->Steps;
	StartCell = Other->StartCell;
	EndCell = Other->EndCell;
}

bool UMazeGrid::IsValidCell(FIntPoint Cell) const
{
	return Cell.X >= 0 && Cell.Y >= 0 && Cell.X < Width && Cell.Y < Height;
}

FMazeCell UMazeGrid::GetCell(FIntPoint Cell) const
{
	if (IsValidCell(Cell))
	{
		return Cells[CellIndex(Cell)];
	}
	FMazeCell Closed;
	Closed.Coord = Cell;
	return Closed;
}

bool UMazeGrid::HasWall(FIntPoint Cell, EMazeDirection Direction) const
{
	return !IsValidCell(Cell) || !Cells[CellIndex(Cell)].IsOpen(Direction);
}

bool UMazeGrid::IsVisited(FIntPoint Cell) const
{
	return IsValidCell(Cell) && Cells[CellIndex(Cell)].NumOpenSides() > 0;
}

FIntPoint UMazeGrid::DirectionToOffset(EMazeDirection Direction)
{
	switch (Direction)
	{
	case EMazeDirection::North: return FIntPoint(0, 1);
	case EMazeDirection::East:  return FIntPoint(1, 0);
	case EMazeDirection::South: return FIntPoint(0, -1);
	default:                    return FIntPoint(-1, 0);
	}
}

EMazeDirection UMazeGrid::OppositeDirection(EMazeDirection Direction)
{
	switch (Direction)
	{
	case EMazeDirection::North: return EMazeDirection::South;
	case EMazeDirection::East:  return EMazeDirection::West;
	case EMazeDirection::South: return EMazeDirection::North;
	default:                    return EMazeDirection::East;
	}
}

bool UMazeGrid::GetNeighbour(FIntPoint Cell, EMazeDirection Direction, FIntPoint& Neighbour) const
{
	Neighbour = Cell + DirectionToOffset(Direction);
	return IsValidCell(Cell) && IsValidCell(Neighbour);
}

TArray<FIntPoint> UMazeGrid::GetNeighbours(FIntPoint Cell) const
{
	TArray<FIntPoint> Result;
	FIntPoint Neighbour;
	for (EMazeDirection Direction : AllDirections)
	{
		if (GetNeighbour(Cell, Direction, Neighbour))
		{
			Result.Add(Neighbour);
		}
	}
	return Result;
}

TArray<FIntPoint> UMazeGrid::GetUnvisitedNeighbours(FIntPoint Cell) const
{
	TArray<FIntPoint> Result;
	FIntPoint Neighbour;
	for (EMazeDirection Direction : AllDirections)
	{
		if (GetNeighbour(Cell, Direction, Neighbour) && !IsVisited(Neighbour))
		{
			Result.Add(Neighbour);
		}
	}
	return Result;
}

TArray<FIntPoint> UMazeGrid::GetOpenNeighbours(FIntPoint Cell) const
{
	TArray<FIntPoint> Result;
	FIntPoint Neighbour;
	for (EMazeDirection Direction : AllDirections)
	{
		if (GetNeighbour(Cell, Direction, Neighbour) && !HasWall(Cell, Direction))
		{
			Result.Add(Neighbour);
		}
	}
	return Result;
}

bool UMazeGrid::GetDirectionBetween(FIntPoint From, FIntPoint To, EMazeDirection& Direction)
{
	const FIntPoint Delta = To - From;
	for (EMazeDirection Candidate : AllDirections)
	{
		if (DirectionToOffset(Candidate) == Delta)
		{
			Direction = Candidate;
			return true;
		}
	}
	Direction = EMazeDirection::North;
	return false;
}

bool UMazeGrid::CarvePassage(FIntPoint Cell, EMazeDirection Direction)
{
	FIntPoint Neighbour;
	if (!GetNeighbour(Cell, Direction, Neighbour) || !HasWall(Cell, Direction))
	{
		return false;
	}

	Cells[CellIndex(Cell)].SetOpen(Direction, true);
	Cells[CellIndex(Neighbour)].SetOpen(OppositeDirection(Direction), true);

	FMazeStep& Step = Steps.AddDefaulted_GetRef();
	Step.From = Cell;
	Step.To = Neighbour;
	Step.Direction = Direction;
	return true;
}

bool UMazeGrid::CarvePassageBetween(FIntPoint From, FIntPoint To)
{
	EMazeDirection Direction;
	return GetDirectionBetween(From, To, Direction) && CarvePassage(From, Direction);
}

bool UMazeGrid::AddWall(FIntPoint Cell, EMazeDirection Direction)
{
	FIntPoint Neighbour;
	if (!GetNeighbour(Cell, Direction, Neighbour) || HasWall(Cell, Direction))
	{
		return false;
	}
	Cells[CellIndex(Cell)].SetOpen(Direction, false);
	Cells[CellIndex(Neighbour)].SetOpen(OppositeDirection(Direction), false);
	return true;
}

TArray<FIntPoint> UMazeGrid::GetDeadEnds() const
{
	TArray<FIntPoint> Result;
	for (const FMazeCell& Cell : Cells)
	{
		if (Cell.NumOpenSides() == 1)
		{
			Result.Add(Cell.Coord);
		}
	}
	return Result;
}

TArray<FIntPoint> UMazeGrid::FindPath(FIntPoint Start, FIntPoint End) const
{
	TArray<FIntPoint> Path;
	if (!IsValidCell(Start) || !IsValidCell(End))
	{
		return Path;
	}

	// Breadth-first search outwards from Start, remembering which cell each cell was reached from.
	TArray<int32> CameFrom;
	CameFrom.Init(INDEX_NONE, Cells.Num());
	TArray<FIntPoint> Queue;
	Queue.Add(Start);
	CameFrom[CellIndex(Start)] = CellIndex(Start);

	for (int32 Head = 0; Head < Queue.Num(); ++Head)
	{
		const FIntPoint Current = Queue[Head];
		if (Current == End)
		{
			break;
		}
		for (EMazeDirection Direction : AllDirections)
		{
			FIntPoint Neighbour;
			if (GetNeighbour(Current, Direction, Neighbour) && !HasWall(Current, Direction) && CameFrom[CellIndex(Neighbour)] == INDEX_NONE)
			{
				CameFrom[CellIndex(Neighbour)] = CellIndex(Current);
				Queue.Add(Neighbour);
			}
		}
	}

	if (CameFrom[CellIndex(End)] == INDEX_NONE)
	{
		return Path;
	}

	// Walk backwards from End to Start, then flip the result.
	for (int32 Index = CellIndex(End); ; Index = CameFrom[Index])
	{
		Path.Add(Cells[Index].Coord);
		if (CameFrom[Index] == Index)
		{
			break;
		}
	}
	Algo::Reverse(Path);
	return Path;
}

bool UMazeGrid::IsFullyConnected() const
{
	if (Cells.Num() == 0)
	{
		return false;
	}

	TArray<bool> Seen;
	Seen.Init(false, Cells.Num());
	TArray<FIntPoint> Queue;
	Queue.Add(FIntPoint(0, 0));
	Seen[0] = true;

	for (int32 Head = 0; Head < Queue.Num(); ++Head)
	{
		for (const FIntPoint& Neighbour : GetOpenNeighbours(Queue[Head]))
		{
			if (!Seen[CellIndex(Neighbour)])
			{
				Seen[CellIndex(Neighbour)] = true;
				Queue.Add(Neighbour);
			}
		}
	}
	return Queue.Num() == Cells.Num();
}

int32 UMazeGrid::GetNumPassages() const
{
	int32 Count = 0;
	for (const FMazeCell& Cell : Cells)
	{
		// Count each passage once by only looking north and east.
		Count += (Cell.bOpenNorth ? 1 : 0) + (Cell.bOpenEast ? 1 : 0);
	}
	return Count;
}

FVector UMazeGrid::CellToLocalLocation(FIntPoint Cell, float CellSize)
{
	return FVector(Cell.X * CellSize, Cell.Y * CellSize, 0.f);
}

FIntPoint UMazeGrid::LocalLocationToCell(FVector LocalLocation, float CellSize)
{
	if (CellSize <= 0.f)
	{
		return FIntPoint::ZeroValue;
	}
	return FIntPoint(FMath::FloorToInt32(LocalLocation.X / CellSize + 0.5), FMath::FloorToInt32(LocalLocation.Y / CellSize + 0.5));
}

TArray<FMazeWallSegment> UMazeGrid::GetWallSegments(float CellSize, float WallThickness) const
{
	TArray<FMazeWallSegment> Segments;
	const float Length = FMath::Max(CellSize - WallThickness, 1.f);
	const float Half = CellSize * 0.5f;

	auto AddSegment = [&](FIntPoint Cell, EMazeDirection Side)
	{
		FMazeWallSegment& Segment = Segments.AddDefaulted_GetRef();
		Segment.Cell = Cell;
		Segment.Side = Side;
		Segment.Length = Length;
		const FIntPoint Offset = DirectionToOffset(Side);
		Segment.Location = CellToLocalLocation(Cell, CellSize) + FVector(Offset.X * Half, Offset.Y * Half, 0.f);
		const bool bRunsAlongX = (Side == EMazeDirection::North || Side == EMazeDirection::South);
		Segment.Rotation = FRotator(0.f, bRunsAlongX ? 0.f : 90.f, 0.f);
	};

	for (const FMazeCell& Cell : Cells)
	{
		// South and west walls belong to this cell. North and east walls belong to the
		// neighbour on that side, except on the outer edge where there is no neighbour.
		if (!Cell.bOpenSouth) { AddSegment(Cell.Coord, EMazeDirection::South); }
		if (!Cell.bOpenWest)  { AddSegment(Cell.Coord, EMazeDirection::West); }
		if (Cell.Coord.Y == Height - 1 && !Cell.bOpenNorth) { AddSegment(Cell.Coord, EMazeDirection::North); }
		if (Cell.Coord.X == Width - 1 && !Cell.bOpenEast)   { AddSegment(Cell.Coord, EMazeDirection::East); }
	}
	return Segments;
}

TArray<FVector> UMazeGrid::GetPostLocations(float CellSize) const
{
	TArray<FVector> Posts;

	// Wall running along X on the south side of cell (CellX, Y). Y may equal Height (the top edge).
	auto HasWallAlongX = [this](int32 CellX, int32 Y)
	{
		if (CellX < 0 || CellX >= Width) { return false; }
		if (Y == 0 || Y == Height) { return true; }
		return HasWall(FIntPoint(CellX, Y), EMazeDirection::South);
	};
	// Wall running along Y on the west side of cell (X, CellY). X may equal Width (the right edge).
	auto HasWallAlongY = [this](int32 X, int32 CellY)
	{
		if (CellY < 0 || CellY >= Height) { return false; }
		if (X == 0 || X == Width) { return true; }
		return HasWall(FIntPoint(X, CellY), EMazeDirection::West);
	};

	for (int32 Y = 0; Y <= Height; ++Y)
	{
		for (int32 X = 0; X <= Width; ++X)
		{
			if (HasWallAlongX(X - 1, Y) || HasWallAlongX(X, Y) || HasWallAlongY(X, Y - 1) || HasWallAlongY(X, Y))
			{
				Posts.Add(FVector((X - 0.5f) * CellSize, (Y - 0.5f) * CellSize, 0.f));
			}
		}
	}
	return Posts;
}

void UMazeGrid::SetCellOpenMask(FIntPoint Cell, uint8 Mask)
{
	if (IsValidCell(Cell))
	{
		FMazeCell& Target = Cells[CellIndex(Cell)];
		Target.bOpenNorth = (Mask & 1) != 0;
		Target.bOpenEast = (Mask & 2) != 0;
		Target.bOpenSouth = (Mask & 4) != 0;
		Target.bOpenWest = (Mask & 8) != 0;
	}
}

uint8 UMazeGrid::GetCellOpenMask(FIntPoint Cell) const
{
	if (!IsValidCell(Cell))
	{
		return 0;
	}
	const FMazeCell& Source = Cells[CellIndex(Cell)];
	return (Source.bOpenNorth ? 1 : 0) | (Source.bOpenEast ? 2 : 0) | (Source.bOpenSouth ? 4 : 0) | (Source.bOpenWest ? 8 : 0);
}

void UMazeGrid::Normalize()
{
	for (FMazeCell& Cell : Cells)
	{
		for (EMazeDirection Direction : AllDirections)
		{
			FIntPoint Neighbour;
			if (!GetNeighbour(Cell.Coord, Direction, Neighbour))
			{
				// Nothing may open onto the outer edge.
				Cell.SetOpen(Direction, false);
			}
			else if (Cell.IsOpen(Direction))
			{
				// If one side says open, both sides are open.
				Cells[CellIndex(Neighbour)].SetOpen(OppositeDirection(Direction), true);
			}
		}
	}
	StartCell = FIntPoint(FMath::Clamp(StartCell.X, 0, Width - 1), FMath::Clamp(StartCell.Y, 0, Height - 1));
	EndCell = FIntPoint(FMath::Clamp(EndCell.X, 0, Width - 1), FMath::Clamp(EndCell.Y, 0, Height - 1));
}
