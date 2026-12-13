/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "Rooms/RoomLayoutGenerator.h"
#include "Rooms/RoomLayout.h"
#include "Maze/MazeTypes.h"

bool URoomLayoutGenerator::GenerateRoomLayout(URoomLayout* Layout, TSubclassOf<URoomLayoutGenerator> GeneratorClass, const FRoomGenerationSettings& Settings, int32 Seed)
{
	if (!Layout || !GeneratorClass || GeneratorClass->HasAnyClassFlags(CLASS_Abstract))
	{
		return false;
	}

	URoomLayoutGenerator* Generator = NewObject<URoomLayoutGenerator>(GetTransientPackage(), GeneratorClass, NAME_None, RF_Transient);
	const FRandomStream Random(Seed);
	Generator->Generate(Layout, Settings, Random);
	Layout->FinishLayout();
	return Layout->GetNumWalkableTiles() > 0 && Layout->IsFullyConnected();
}

void URoomLayoutGenerator_Scatter::Generate_Implementation(URoomLayout* Layout, const FRoomGenerationSettings& Settings, const FRandomStream& Random)
{
	if (!Layout)
	{
		return;
	}

	// Tidy the settings so nothing below has to worry about odd values.
	const int32 NumRooms = FMath::Clamp(Settings.NumberOfRooms, 1, 100);
	const FIntPoint MinSize(FMath::Clamp(Settings.MinRoomSize.X, 1, 100), FMath::Clamp(Settings.MinRoomSize.Y, 1, 100));
	const FIntPoint MaxSize(FMath::Clamp(Settings.MaxRoomSize.X, MinSize.X, 100), FMath::Clamp(Settings.MaxRoomSize.Y, MinSize.Y, 100));
	const int32 CorridorWidth = FMath::Clamp(Settings.CorridorWidth, 1, FMath::Min(MinSize.X, MinSize.Y));
	const int32 DoorWidth = FMath::Clamp(Settings.DoorWidth, 1, CorridorWidth);

	// Between two rooms there must be space for a wall, a corridor and another wall.
	const int32 Clearance = CorridorWidth + 2;

	// Choose every room's size first, so growing the area below does not change them.
	TArray<FIntPoint> Sizes;
	int64 AreaNeeded = 0;
	int32 Longest = 0;
	for (int32 Index = 0; Index < NumRooms; ++Index)
	{
		const FIntPoint Size(Random.RandRange(MinSize.X, MaxSize.X), Random.RandRange(MinSize.Y, MaxSize.Y));
		Sizes.Add(Size);
		AreaNeeded += (int64)(Size.X + Clearance) * (Size.Y + Clearance);
		Longest = FMath::Max3(Longest, Size.X, Size.Y);
	}

	// Start with a square about twice the area the rooms need. If they do not all fit, make it
	// bigger and try again. It always fits in the end, so the number of rooms asked for is the number made.
	int32 Side = FMath::Max(FMath::CeilToInt32(FMath::Sqrt((double)AreaNeeded * 2.0)), Longest) + Clearance * 2;
	for (int32 Attempt = 0; Attempt < 40; ++Attempt)
	{
		Layout->Initialize(Side, Side);
		bool bAllPlaced = true;
		for (const FIntPoint& Size : Sizes)
		{
			bool bPlaced = false;
			for (int32 Try = 0; Try < 200 && !bPlaced; ++Try)
			{
				const FIntPoint Min(
					Random.RandRange(Clearance, Layout->GetWidth() - Clearance - Size.X),
					Random.RandRange(Clearance, Layout->GetHeight() - Clearance - Size.Y));
				bPlaced = Layout->AddRoom(Min, Size, Clearance) != INDEX_NONE;
			}
			if (!bPlaced)
			{
				bAllPlaced = false;
				break;
			}
		}
		if (bAllPlaced)
		{
			break;
		}
		Side = Side + FMath::Max(Side / 4, Longest);
	}

	const TArray<FRoomArea>& Rooms = Layout->GetRooms();
	const auto Distance = [&Rooms](int32 A, int32 B)
	{
		return FMath::Abs(Rooms[A].Centre.X - Rooms[B].Centre.X) + FMath::Abs(Rooms[A].Centre.Y - Rooms[B].Centre.Y);
	};

	// Join every room to the nearest room that is already joined up (a minimum spanning tree).
	// That reaches every room with the least corridor.
	TArray<bool> bJoined;
	bJoined.Init(false, Rooms.Num());
	TSet<FIntPoint> Connected;
	if (Rooms.Num() > 0)
	{
		bJoined[0] = true;
	}
	for (int32 Count = 1; Count < Rooms.Num(); ++Count)
	{
		int32 BestFrom = INDEX_NONE;
		int32 BestTo = INDEX_NONE;
		int32 BestDistance = MAX_int32;
		for (int32 From = 0; From < Rooms.Num(); ++From)
		{
			if (!bJoined[From])
			{
				continue;
			}
			for (int32 To = 0; To < Rooms.Num(); ++To)
			{
				if (!bJoined[To] && Distance(From, To) < BestDistance)
				{
					BestDistance = Distance(From, To);
					BestFrom = From;
					BestTo = To;
				}
			}
		}
		if (BestTo == INDEX_NONE)
		{
			break;
		}
		bJoined[BestTo] = true;
		if (Layout->ConnectRooms(BestFrom, BestTo, CorridorWidth, DoorWidth))
		{
			Connected.Add(FIntPoint(FMath::Min(BestFrom, BestTo), FMath::Max(BestFrom, BestTo)));
		}
		else
		{
			UE_LOG(LogMaze, Warning, TEXT("Room generator: could not join room %d to room %d."), BestFrom, BestTo);
		}
	}

	// Extra connections: the closest pairs of rooms that are not joined directly yet.
	if (Settings.ExtraConnections > 0 && Rooms.Num() > 2)
	{
		TArray<FIntPoint> Pairs;
		for (int32 A = 0; A < Rooms.Num(); ++A)
		{
			for (int32 B = A + 1; B < Rooms.Num(); ++B)
			{
				if (!Connected.Contains(FIntPoint(A, B)))
				{
					Pairs.Add(FIntPoint(A, B));
				}
			}
		}
		Pairs.StableSort([&Distance](const FIntPoint& Left, const FIntPoint& Right)
		{
			return Distance(Left.X, Left.Y) < Distance(Right.X, Right.Y);
		});
		int32 Added = 0;
		for (const FIntPoint& Pair : Pairs)
		{
			if (Added >= Settings.ExtraConnections)
			{
				break;
			}
			Added += Layout->ConnectRooms(Pair.X, Pair.Y, CorridorWidth, DoorWidth) ? 1 : 0;
		}
	}

	Layout->CropToContent();
}
