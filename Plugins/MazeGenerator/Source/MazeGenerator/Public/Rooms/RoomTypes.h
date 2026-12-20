/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "RoomTypes.generated.h"

/**
 * What one square (tile) of a room level is.
 * A tile is addressed by (X, Y). Tiles are one metre across unless the Tile Size is changed.
 */
UENUM(BlueprintType)
enum class ERoomTile : uint8
{
	/** Not walkable. Solid tiles next to a walkable tile are built as walls; the rest are left empty. */
	Solid,
	/** Floor inside a room. */
	Room,
	/** Floor in a corridor. */
	Corridor,
	/** A gap in a wall where a door can go. Walkable. */
	Door,
	/** A wall with an opening to look through. Not walkable. */
	Window,
	/** A hole in an upper floor: no floor to stand on, so whatever walks onto it drops to the floor below. O in a floor plan. */
	Hole,
	/** Stairs up to the next floor, climbing towards +X. ^ in a floor plan. Walkable. */
	StairsPlusX UMETA(DisplayName = "Stairs climbing +X"),
	/** Stairs climbing towards -X. v in a floor plan. */
	StairsMinusX UMETA(DisplayName = "Stairs climbing -X"),
	/** Stairs climbing towards +Y. > in a floor plan. */
	StairsPlusY UMETA(DisplayName = "Stairs climbing +Y"),
	/** Stairs climbing towards -Y. < in a floor plan. */
	StairsMinusY UMETA(DisplayName = "Stairs climbing -Y")
};

/** What a spawn point in a floor plan is for. */
UENUM(BlueprintType)
enum class ERoomSpawnKind : uint8
{
	/** P1, P2, ... in a floor plan. */
	Pickup,
	/** E1, E2, ... in a floor plan. */
	Enemy,
	/** T1, T2, ... in a floor plan: a teleporter to level 1, level 2, ... */
	Teleport
};

/** A place marked in a floor plan where something should be put: P1, P2, ... for pickups and E1, E2, ... for enemies. */
USTRUCT(BlueprintType)
struct MAZEGENERATOR_API FRoomSpawnPoint
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms")
	ERoomSpawnKind Kind = ERoomSpawnKind::Pickup;

	/** The number after the letter: 1 for P1, 2 for P2 and so on. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms")
	int32 Number = 1;

	/** The floor tile it stands on. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms")
	FIntPoint Tile = FIntPoint::ZeroValue;
};

/** One room. Generated rooms are rectangles; rooms in a hand-drawn floor plan can be any shape. */
USTRUCT(BlueprintType)
struct MAZEGENERATOR_API FRoomArea
{
	GENERATED_BODY()

	/** Number of this room, counting from 0. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms")
	int32 RoomId = 0;

	/** The corner tile with the smallest X and Y. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms")
	FIntPoint Min = FIntPoint::ZeroValue;

	/** How many tiles the room covers along X and along Y. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms")
	FIntPoint Size = FIntPoint::ZeroValue;

	/** A floor tile at, or close to, the middle of the room. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms")
	FIntPoint Centre = FIntPoint::ZeroValue;

	FIntPoint Max() const { return Min + Size - FIntPoint(1, 1); }
};

/** A gap in a wall, left open for a door. Windows are described the same way. */
USTRUCT(BlueprintType)
struct MAZEGENERATOR_API FRoomDoorway
{
	GENERATED_BODY()

	/** The doorway's tile with the smallest X and Y. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms")
	FIntPoint Tile = FIntPoint::ZeroValue;

	/** Width of the opening, in tiles. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms")
	int32 Width = 1;

	/** Thickness of the wall the doorway goes through, in tiles. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms")
	int32 Depth = 1;

	/** True if you walk through the doorway along X, false if along Y. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms")
	bool bPassageAlongX = true;

	/** The room on the low X (or low Y) side of the doorway, or -1 if that side is a corridor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms")
	int32 RoomBefore = -1;

	/** The room on the high X (or high Y) side of the doorway, or -1 if that side is a corridor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms")
	int32 RoomAfter = -1;
};

/**
 * One flight of stairs, one tile wide: a line of stair tiles that climbs from this floor to the next one up.
 * Flights drawn side by side make wider stairs.
 */
USTRUCT(BlueprintType)
struct MAZEGENERATOR_API FRoomStairs
{
	GENERATED_BODY()

	/** The lowest tile: where you step on. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms")
	FIntPoint Foot = FIntPoint::ZeroValue;

	/** One tile's step uphill: (1, 0), (-1, 0), (0, 1) or (0, -1). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms")
	FIntPoint Direction = FIntPoint(1, 0);

	/** How many tiles long the flight is. It climbs one whole floor however long it is, so longer is gentler. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms")
	int32 Length = 1;

	/** The highest tile of the flight. */
	FIntPoint Top() const { return Foot + Direction * (Length - 1); }
	/** The tile you step off onto, on the floor above. */
	FIntPoint Landing() const { return Foot + Direction * Length; }
};

/** A rectangle of tiles, used to build floors, walls and roofs from as few pieces as possible. */
USTRUCT(BlueprintType)
struct MAZEGENERATOR_API FRoomRect
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms")
	FIntPoint Min = FIntPoint::ZeroValue;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms")
	FIntPoint Size = FIntPoint(1, 1);
};

/** What a room generator is asked to make. */
USTRUCT(BlueprintType)
struct MAZEGENERATOR_API FRoomGenerationSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms", meta = (ClampMin = "1"))
	int32 NumberOfRooms = 6;

	/** Smallest room, in tiles. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms")
	FIntPoint MinRoomSize = FIntPoint(5, 5);

	/** Largest room, in tiles. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms")
	FIntPoint MaxRoomSize = FIntPoint(10, 10);

	/** Width of the corridors, in tiles. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms", meta = (ClampMin = "1"))
	int32 CorridorWidth = 2;

	/** Width of the doorways, in tiles. Never wider than the corridor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms", meta = (ClampMin = "1"))
	int32 DoorWidth = 1;

	/** Corridors added on top of the ones needed to reach every room, so there is more than one route. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms", meta = (ClampMin = "0"))
	int32 ExtraConnections = 0;
};
