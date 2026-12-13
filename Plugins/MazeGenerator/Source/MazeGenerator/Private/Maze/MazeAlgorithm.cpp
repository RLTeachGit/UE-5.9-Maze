/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "Maze/MazeAlgorithm.h"
#include "Maze/MazeGrid.h"
#include "UObject/Package.h"

void UMazeAlgorithm::Generate_Implementation(UMazeGrid* Grid, const FRandomStream& Random)
{
	// The base class carves nothing. Subclasses do the work.
}

bool UMazeAlgorithm::GenerateMazeGrid(UMazeGrid* Grid, TSubclassOf<UMazeAlgorithm> AlgorithmClass, int32 Seed)
{
	if (!Grid)
	{
		return false;
	}
	Grid->Reset();

	UClass* Class = AlgorithmClass.Get();
	if (!Class || Class->HasAnyClassFlags(CLASS_Abstract))
	{
		UE_LOG(LogMaze, Warning, TEXT("GenerateMazeGrid: no usable algorithm class was given."));
		return false;
	}

	UMazeAlgorithm* Algorithm = NewObject<UMazeAlgorithm>(GetTransientPackage(), Class);
	const FRandomStream Random(Seed);
	Algorithm->Generate(Grid, Random);
	return true;
}

// ------------------------------------------------------ Recursive backtracker

void UMazeAlgorithm_RecursiveBacktracker::Generate_Implementation(UMazeGrid* Grid, const FRandomStream& Random)
{
	if (!Grid || Grid->GetNumCells() == 0)
	{
		return;
	}

	TArray<bool> Visited;
	Visited.Init(false, Grid->GetNumCells());
	const int32 Width = Grid->GetWidth();
	auto IndexOf = [Width](FIntPoint Cell) { return Cell.Y * Width + Cell.X; };

	// An explicit stack instead of real recursion, so huge mazes cannot overflow the call stack.
	TArray<FIntPoint> Stack;
	Stack.Push(Grid->StartCell);
	Visited[IndexOf(Grid->StartCell)] = true;

	TArray<FIntPoint> Choices;
	while (Stack.Num() > 0)
	{
		const FIntPoint Current = Stack.Last();

		Choices.Reset();
		for (const FIntPoint& Neighbour : Grid->GetNeighbours(Current))
		{
			if (!Visited[IndexOf(Neighbour)])
			{
				Choices.Add(Neighbour);
			}
		}

		if (Choices.Num() == 0)
		{
			Stack.Pop();   // Dead end: back up.
			continue;
		}

		const FIntPoint Next = Choices[Random.RandRange(0, Choices.Num() - 1)];
		Grid->CarvePassageBetween(Current, Next);
		Visited[IndexOf(Next)] = true;
		Stack.Push(Next);
	}
}

// ----------------------------------------------------------------------- Prim

void UMazeAlgorithm_Prim::Generate_Implementation(UMazeGrid* Grid, const FRandomStream& Random)
{
	if (!Grid || Grid->GetNumCells() == 0)
	{
		return;
	}

	enum class EState : uint8 { Outside, Frontier, Inside };
	TArray<EState> State;
	State.Init(EState::Outside, Grid->GetNumCells());
	const int32 Width = Grid->GetWidth();
	auto IndexOf = [Width](FIntPoint Cell) { return Cell.Y * Width + Cell.X; };

	// Frontier = cells that are not in the maze yet but touch a cell that is.
	TArray<FIntPoint> Frontier;
	auto AddToMaze = [&](FIntPoint Cell)
	{
		State[IndexOf(Cell)] = EState::Inside;
		for (const FIntPoint& Neighbour : Grid->GetNeighbours(Cell))
		{
			if (State[IndexOf(Neighbour)] == EState::Outside)
			{
				State[IndexOf(Neighbour)] = EState::Frontier;
				Frontier.Add(Neighbour);
			}
		}
	};

	AddToMaze(Grid->StartCell);

	TArray<FIntPoint> Choices;
	while (Frontier.Num() > 0)
	{
		const int32 Pick = Random.RandRange(0, Frontier.Num() - 1);
		const FIntPoint Cell = Frontier[Pick];
		Frontier.RemoveAtSwap(Pick);

		// Join it to a random neighbour that is already part of the maze.
		Choices.Reset();
		for (const FIntPoint& Neighbour : Grid->GetNeighbours(Cell))
		{
			if (State[IndexOf(Neighbour)] == EState::Inside)
			{
				Choices.Add(Neighbour);
			}
		}
		Grid->CarvePassageBetween(Choices[Random.RandRange(0, Choices.Num() - 1)], Cell);
		AddToMaze(Cell);
	}
}

// -------------------------------------------------------------------- Kruskal

void UMazeAlgorithm_Kruskal::Generate_Implementation(UMazeGrid* Grid, const FRandomStream& Random)
{
	if (!Grid || Grid->GetNumCells() == 0)
	{
		return;
	}

	const int32 Width = Grid->GetWidth();
	const int32 Height = Grid->GetHeight();

	// Every wall between two cells, stored as (cell, direction).
	struct FEdge { FIntPoint Cell; EMazeDirection Direction; };
	TArray<FEdge> Edges;
	for (int32 Y = 0; Y < Height; ++Y)
	{
		for (int32 X = 0; X < Width; ++X)
		{
			if (X < Width - 1)  { Edges.Add({ FIntPoint(X, Y), EMazeDirection::East }); }
			if (Y < Height - 1) { Edges.Add({ FIntPoint(X, Y), EMazeDirection::North }); }
		}
	}

	// Shuffle the walls (Fisher-Yates).
	for (int32 Index = Edges.Num() - 1; Index > 0; --Index)
	{
		Edges.Swap(Index, Random.RandRange(0, Index));
	}

	// Union-find: each cell starts in its own set. Parent[i] == i marks the root of a set.
	TArray<int32> Parent;
	Parent.SetNum(Width * Height);
	for (int32 Index = 0; Index < Parent.Num(); ++Index)
	{
		Parent[Index] = Index;
	}
	auto FindRoot = [&Parent](int32 Index)
	{
		while (Parent[Index] != Index)
		{
			Parent[Index] = Parent[Parent[Index]];   // Path halving keeps the trees shallow.
			Index = Parent[Index];
		}
		return Index;
	};

	for (const FEdge& Edge : Edges)
	{
		const FIntPoint Other = Edge.Cell + UMazeGrid::DirectionToOffset(Edge.Direction);
		const int32 RootA = FindRoot(Edge.Cell.Y * Width + Edge.Cell.X);
		const int32 RootB = FindRoot(Other.Y * Width + Other.X);
		if (RootA != RootB)
		{
			// The two cells are not connected yet, so removing this wall cannot create a loop.
			Parent[RootA] = RootB;
			Grid->CarvePassage(Edge.Cell, Edge.Direction);
		}
	}
}
