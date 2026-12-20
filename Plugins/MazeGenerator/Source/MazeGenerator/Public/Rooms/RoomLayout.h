/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Rooms/RoomTypes.h"
#include "RoomLayout.generated.h"

/**
 * The plan of a room level: a grid of tiles, plus the rooms and doorways found in it.
 *
 * Tile (0, 0) is one corner. Width is the number of tiles along X and Height the number along Y.
 * It holds no meshes: the Room Level actor turns it into walls, floors and a roof.
 */
UCLASS(BlueprintType)
class MAZEGENERATOR_API URoomLayout : public UObject
{
	GENERATED_BODY()

public:
	/** Make an empty layout of the given size. */
	UFUNCTION(BlueprintCallable, Category = "Rooms", meta = (WorldContext = "WorldContextObject", DefaultToSelf = "WorldContextObject"))
	static URoomLayout* CreateRoomLayout(UObject* WorldContextObject, int32 Width = 40, int32 Height = 40);

	/** Clear everything and start again with every tile solid. */
	UFUNCTION(BlueprintCallable, Category = "Rooms")
	void Initialize(int32 InWidth, int32 InHeight);

	UFUNCTION(BlueprintPure, Category = "Rooms")
	int32 GetWidth() const { return Width; }

	UFUNCTION(BlueprintPure, Category = "Rooms")
	int32 GetHeight() const { return Height; }

	UFUNCTION(BlueprintPure, Category = "Rooms")
	bool IsInside(FIntPoint Tile) const { return Tile.X >= 0 && Tile.Y >= 0 && Tile.X < Width && Tile.Y < Height; }

	/** What is at a tile. Anything outside the layout counts as solid. */
	UFUNCTION(BlueprintPure, Category = "Rooms")
	ERoomTile GetTile(FIntPoint Tile) const;

	/** Change one tile. Call Finish Layout when you have finished making changes. */
	UFUNCTION(BlueprintCallable, Category = "Rooms")
	void SetTile(FIntPoint Tile, ERoomTile Kind);

	/** True for room floor, corridor floor and doorways. */
	UFUNCTION(BlueprintPure, Category = "Rooms")
	bool IsWalkable(FIntPoint Tile) const { const ERoomTile Kind = GetTile(Tile); return Kind != ERoomTile::Solid && Kind != ERoomTile::Window && Kind != ERoomTile::Hole; }

	/** True for a solid tile that touches a walkable one, which is where a wall is built. Windows are not counted. */
	UFUNCTION(BlueprintPure, Category = "Rooms")
	bool IsWall(FIntPoint Tile) const;

	// -------------------------------------------------------------- Floors
	/**
	 * How many floors the level has, one above another. A floor plan with a row that says FLOOR has more than one:
	 * what is drawn under that row is the next floor up. Everything else in this class describes one floor.
	 */
	UFUNCTION(BlueprintPure, Category = "Rooms|Floors")
	int32 GetNumFloors() const { return 1 + UpperFloors.Num(); }

	/** The plan of one floor. 0 is the ground floor, which is this layout itself. Nothing if there is no such floor. */
	UFUNCTION(BlueprintPure, Category = "Rooms|Floors")
	URoomLayout* GetFloor(int32 Floor) const;

	/** The floor the start tile is on. 0 is the ground floor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms|Floors")
	int32 StartFloor = 0;

	/** The floor the end tile is on. 0 is the ground floor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms|Floors")
	int32 EndFloor = 0;

	/** True if the start tile is somewhere a player can stand, on the floor it is said to be on. */
	UFUNCTION(BlueprintPure, Category = "Rooms|Floors")
	bool HasStart() const;

	/** True if the end tile is somewhere a player can stand, on the floor it is said to be on. */
	UFUNCTION(BlueprintPure, Category = "Rooms|Floors")
	bool HasEnd() const;

	/** True for any of the four kinds of stairs. */
	UFUNCTION(BlueprintPure, Category = "Rooms|Floors")
	static bool IsStairs(ERoomTile Kind) { return Kind >= ERoomTile::StairsPlusX && Kind <= ERoomTile::StairsMinusY; }

	/** One tile's step uphill for a kind of stairs. Zero for anything else. */
	UFUNCTION(BlueprintPure, Category = "Rooms|Floors")
	static FIntPoint GetStairsDirection(ERoomTile Kind);

	/** The flights of stairs that climb from this floor to the next one up. */
	UFUNCTION(BlueprintPure, Category = "Rooms|Floors")
	const TArray<FRoomStairs>& GetStairs() const { return Stairs; }

	/**
	 * Can every bit of floor on every floor be reached from the start, by walking, climbing stairs
	 * and dropping through holes? With one floor this is the same as Is Fully Connected.
	 */
	UFUNCTION(BlueprintPure, Category = "Rooms|Floors")
	bool IsWholeLevelReachable() const;

	/**
	 * Things about the last floor plan read that will not work as drawn, but did not stop it being used:
	 * stairs that end in a wall, stairs on the top floor, and so on. Empty if there are none.
	 */
	UFUNCTION(BlueprintPure, Category = "Rooms|Floors")
	const TArray<FString>& GetPlanWarnings() const { return PlanWarnings; }

	/** How a spreadsheet names the cell a tile was drawn in, such as D7. Empty if the plan was not a spreadsheet. */
	UFUNCTION(BlueprintPure, Category = "Rooms|Floors")
	FString GetCellName(FIntPoint Tile) const;

	// --------------------------------------------------------------- Rooms

	/**
	 * Can a rectangular room go here?
	 * @param Clearance  Solid tiles to keep between this room and every other room, and the edge of the layout.
	 */
	UFUNCTION(BlueprintPure, Category = "Rooms")
	bool CanPlaceRoom(FIntPoint Min, FIntPoint Size, int32 Clearance = 4) const;

	/** Add a rectangular room. Returns its room number, or -1 if it does not fit. */
	UFUNCTION(BlueprintCallable, Category = "Rooms")
	int32 AddRoom(FIntPoint Min, FIntPoint Size, int32 Clearance = 4);

	/**
	 * Join two rooms with a corridor, cutting a doorway into each. The corridor goes round other rooms.
	 * Rooms need at least Corridor Width + 2 solid tiles around them for this to work, which is
	 * what the Clearance on Add Room is for.
	 */
	UFUNCTION(BlueprintCallable, Category = "Rooms")
	bool ConnectRooms(int32 RoomA, int32 RoomB, int32 CorridorWidth = 2, int32 DoorWidth = 1);

	UFUNCTION(BlueprintPure, Category = "Rooms")
	const TArray<FRoomArea>& GetRooms() const { return Rooms; }

	UFUNCTION(BlueprintPure, Category = "Rooms")
	int32 GetNumRooms() const { return Rooms.Num(); }

	/** The number of the room a tile is in, or -1 for corridors, doorways and solid tiles. */
	UFUNCTION(BlueprintPure, Category = "Rooms")
	int32 GetRoomAtTile(FIntPoint Tile) const;

	// ------------------------------------------------------------ Doorways

	UFUNCTION(BlueprintPure, Category = "Rooms")
	const TArray<FRoomDoorway>& GetDoorways() const { return Doorways; }

	/** Every window. Each is described like a doorway: Width along the wall, and Passage Along X says which way you look through it. */
	UFUNCTION(BlueprintPure, Category = "Rooms")
	const TArray<FRoomDoorway>& GetWindows() const { return Windows; }

	// -------------------------------------------------------- Spawn points

	/** The places marked P1, P2, ... and E1, E2, ... in a floor plan. */
	UFUNCTION(BlueprintPure, Category = "Rooms")
	const TArray<FRoomSpawnPoint>& GetSpawnPoints() const { return SpawnPoints; }

	/** Mark a floor tile as the place for a pickup or an enemy. Returns false if the tile is not floor. */
	UFUNCTION(BlueprintCallable, Category = "Rooms")
	bool AddSpawnPoint(ERoomSpawnKind Kind, int32 Number, FIntPoint Tile);

	// ----------------------------------------------------------- Finishing

	/**
	 * Call once after building or changing a layout. It finds the doorways, and picks a start tile
	 * (the middle of the first room) and an end tile (the room furthest away) if they are not set.
	 */
	UFUNCTION(BlueprintCallable, Category = "Rooms")
	void FinishLayout();

	/** Trim away unused space round the outside, leaving a one tile border for the outer walls. */
	UFUNCTION(BlueprintCallable, Category = "Rooms")
	void CropToContent();

	/** Where the player starts. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms")
	FIntPoint StartTile = FIntPoint(-1, -1);

	/** The goal. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms")
	FIntPoint EndTile = FIntPoint(-1, -1);

	// ------------------------------------------------------------- Queries

	/** True if every walkable tile can be reached from every other. */
	UFUNCTION(BlueprintPure, Category = "Rooms")
	bool IsFullyConnected() const;

	/** The shortest walkable route between two tiles, including both ends. Empty if there is none. */
	UFUNCTION(BlueprintPure, Category = "Rooms")
	TArray<FIntPoint> FindPath(FIntPoint From, FIntPoint To) const;

	UFUNCTION(BlueprintPure, Category = "Rooms")
	int32 GetNumWalkableTiles() const;

	/** Goes up every time the layout changes. Used to notice when the map needs redrawing. */
	int32 GetRevision() const { return Revision; }

	void CopyFrom(const URoomLayout* Other);

	// ---------------------------------------------------------- Floor plan

	/**
	 * The layout as plain text, one character per tile:
	 * # solid, . room floor, : corridor floor, D doorway, W window, S start, X end.
	 * The top line is the row furthest along +X, so the text is the same way up as the on-screen map.
	 * Pickups and enemies do not fit in one character, so they are left out: use To Floor Plan Csv to keep them.
	 */
	UFUNCTION(BlueprintPure, Category = "Rooms|Floor Plan")
	FString ToFloorPlanText() const;

	/**
	 * The layout as a spreadsheet (CSV), one cell per tile, including P1, P2, ... and E1, E2, ...
	 * Open it in Excel, edit it, and load it again.
	 */
	UFUNCTION(BlueprintPure, Category = "Rooms|Floor Plan")
	FString ToFloorPlanCsv() const;

	/**
	 * Replace this layout with one read from a floor plan. Two kinds of text are understood:
	 *
	 * A spreadsheet saved as CSV (or cells pasted straight from Excel), one cell per tile:
	 *   # wall, . floor, : corridor floor, D doorway, W window, S start, X end,
	 *   P1 P2 ... pickups, E1 E2 ... enemies. Empty cells are nothing.
	 *   Titles and notes are ignored as long as an empty row or column separates them from the plan.
	 *
	 * Plain text, one character per tile, using the same symbols apart from pickups and enemies.
	 *
	 * Returns false and explains why in Error if the text cannot be used.
	 */
	UFUNCTION(BlueprintCallable, Category = "Rooms|Floor Plan")
	bool FromFloorPlanText(const FString& Text, FString& Error);

	/** True if this text would be read as a floor plan. Used to tell floor plan CSV files from other CSV files. */
	UFUNCTION(BlueprintPure, Category = "Rooms|Floor Plan")
	static bool LooksLikeFloorPlan(const FString& Text);

	// ------------------------------------------------------------ Geometry

	/** Centre of a tile at floor level, relative to the layout's origin (the centre of tile 0, 0). */
	UFUNCTION(BlueprintPure, Category = "Rooms")
	static FVector TileToLocalLocation(FIntPoint Tile, float TileSize = 100.f);

	UFUNCTION(BlueprintPure, Category = "Rooms")
	static FIntPoint LocalLocationToTile(FVector LocalLocation, float TileSize = 100.f);

	/** Centre of a rectangle of tiles at floor level, relative to the layout's origin. */
	UFUNCTION(BlueprintPure, Category = "Rooms")
	static FVector RectToLocalLocation(const FRoomRect& Rect, float TileSize = 100.f);

	/** Centre of a doorway at floor level, relative to the layout's origin. */
	UFUNCTION(BlueprintPure, Category = "Rooms")
	static FVector DoorwayToLocalLocation(const FRoomDoorway& Doorway, float TileSize = 100.f);

	/** The way out of the room through a doorway: 0 is +X, 90 is +Y, 180 is -X, -90 is -Y. */
	UFUNCTION(BlueprintPure, Category = "Rooms")
	static float GetDoorwayYaw(const FRoomDoorway& Doorway);

	/** Every walkable tile, joined into as few rectangles as possible. */
	UFUNCTION(BlueprintPure, Category = "Rooms")
	TArray<FRoomRect> GetFloorRects() const;

	/** Every wall tile, joined into as few rectangles as possible. */
	UFUNCTION(BlueprintPure, Category = "Rooms")
	TArray<FRoomRect> GetWallRects() const;

	/**
	 * The walls as thin boxes running through the middle of the wall tiles, instead of filling them.
	 * Thickness is a fraction of a tile: 0.25 is a quarter of a tile. Doorways and windows are left open.
	 * The boxes are in tile units: tile (x, y) covers x - 0.5 to x + 0.5 and y - 0.5 to y + 0.5.
	 */
	UFUNCTION(BlueprintPure, Category = "Rooms")
	TArray<FBox2D> GetThinWallBoxes(float Thickness = 0.25f) const;

	/** Is this tile part of a line of wall: a wall, a doorway or a window? */
	UFUNCTION(BlueprintPure, Category = "Rooms")
	bool IsWallLine(FIntPoint Tile) const;

	/**
	 * Size of the hole a doorway or window makes, in the layout's own X and Y, for walls of the given thickness.
	 * Z is left at zero.
	 */
	UFUNCTION(BlueprintPure, Category = "Rooms")
	static FVector GetOpeningLocalSize(const FRoomDoorway& Doorway, float TileSize = 100.f, float WallThickness = 100.f);

	/** Everything a roof has to cover: the floor and the walls. */
	UFUNCTION(BlueprintPure, Category = "Rooms")
	TArray<FRoomRect> GetRoofRects() const;

	/** Everything an upper floor's slab has to cover: the floor and the walls, but not the holes. */
	UFUNCTION(BlueprintPure, Category = "Rooms")
	TArray<FRoomRect> GetSlabRects() const;

	/** The part of this floor's roof that the floor above does not already cover with its own slab, walls or holes. */
	UFUNCTION(BlueprintPure, Category = "Rooms")
	TArray<FRoomRect> GetOpenRoofRects(const URoomLayout* Above) const;

	/** Good places for ceiling lights: the middle of each room, and spots along the corridors about Spacing tiles apart. */
	UFUNCTION(BlueprintPure, Category = "Rooms")
	TArray<FIntPoint> GetLightTiles(int32 Spacing = 6) const;

private:
	int32 TileIndex(int32 X, int32 Y) const { return Y * Width + X; }
	void RebuildDoorways();
	void RebuildStairs();
	/** Group touching tiles of one kind (doors or windows) into openings. */
	void FindOpenings(ERoomTile Kind, TArray<FRoomDoorway>& OutOpenings) const;

	/** One cell of a floor plan, whichever kind of text it came from. */
	struct FPlanCell
	{
		ERoomTile Kind = ERoomTile::Solid;
		bool bStart = false;
		bool bEnd = false;
		/** 0 for none, otherwise the number after P or E. */
		int32 PickupNumber = 0;
		int32 EnemyNumber = 0;
		int32 TeleportNumber = 0;
	};
	/** Turn what is written in one cell into a tile. Returns false if it is not a floor plan symbol. */
	static bool ParsePlanCell(const FString& Token, FPlanCell& OutCell);
	/** Read a spreadsheet into a grid of cells: [line][column]. Cells with nothing in them come back as solid. */
	/**
	 * @param FirstLine  The sheet line this text starts on, so mistakes are reported with the right cell name.
	 * @param Forced     Lines (X) and columns (Y) to read instead of the plan's own edges, so floors line up.
	 * @param OutRange   The plan's own edges: lines in X, columns in Y, both ends included.
	 */
	static bool ReadCsvPlan(const FString& Text, TArray<TArray<FPlanCell>>& OutRows, FString& Error, int32 FirstLine = 0, const FIntRect* Forced = nullptr, FIntRect* OutRange = nullptr);
	/** True for a line of a plan that says FLOOR and nothing else: what follows is the next floor up. */
	static bool IsFloorMarkerLine(const FString& Line);
	/** Fill this floor from a grid of cells that has already been checked, and finish it. */
	void ApplyPlanRows(const TArray<TArray<FPlanCell>>& Rows);
	/** One floor of To Floor Plan Csv. */
	FString FloorToCsv(FIntPoint Start, FIntPoint End) const;
	static bool ReadTextPlan(const FString& Text, TArray<TArray<FPlanCell>>& OutRows, FString& Error);
	static bool IsSpreadsheetText(const FString& Text, TCHAR& OutDelimiter);
	/** Find rooms in a layout that has none listed, by grouping touching room tiles. */
	void DiscoverRooms();
	TArray<FRoomRect> MergeIntoRects(TFunctionRef<bool(FIntPoint)> Wanted) const;
	/** Steps from a tile to every tile that can be reached from it. -1 where it cannot be reached. */
	TArray<int32> DistancesFrom(FIntPoint From) const;

	UPROPERTY()
	int32 Width = 0;

	UPROPERTY()
	int32 Height = 0;

	UPROPERTY()
	TArray<uint8> Tiles;

	/** Room number for each tile, or -1. */
	UPROPERTY()
	TArray<int32> TileRooms;

	UPROPERTY()
	TArray<FRoomArea> Rooms;

	UPROPERTY()
	TArray<FRoomDoorway> Doorways;

	UPROPERTY()
	TArray<FRoomDoorway> Windows;

	UPROPERTY()
	TArray<FRoomSpawnPoint> SpawnPoints;

	UPROPERTY()
	TArray<FRoomStairs> Stairs;
	UPROPERTY()
	TArray<FString> PlanWarnings;
	/** The sheet line (X) and column (Y) of the plan's top left cell, or -1 if it was not a spreadsheet. */
	UPROPERTY()
	FIntPoint PlanOrigin = FIntPoint(-1, -1);
	/** The floors above this one, lowest first. Only the ground floor's layout has any. */
	UPROPERTY()
	TArray<TObjectPtr<URoomLayout>> UpperFloors;
	/** True for a layout that is one of another layout's upper floors. It never chooses a start or an end for itself. */
	UPROPERTY()
	bool bUpperFloor = false;
	/** Door positions already used on each side of each room, so corridors share them: X = room * 4 + side, Y = position. */
	TArray<FIntPoint> UsedDoorSlots;

	int32 Revision = 0;
};
