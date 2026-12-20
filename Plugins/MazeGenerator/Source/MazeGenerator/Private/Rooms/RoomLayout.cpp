/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "Rooms/RoomLayout.h"

namespace
{
	const int32 MaxLayoutSize = 1000;

	// The four sides of a room: +X, -X, +Y, -Y.
	const FIntPoint SideSteps[4] = { FIntPoint(1, 0), FIntPoint(-1, 0), FIntPoint(0, 1), FIntPoint(0, -1) };

	/** A place where a corridor can leave a room. */
	struct FDoorSlot
	{
		/** Corner (smallest X and Y) of the square of corridor just outside the room's wall. */
		FIntPoint Anchor = FIntPoint::ZeroValue;
		/** First doorway tile, in the room's wall. */
		FIntPoint FirstDoor = FIntPoint::ZeroValue;
		/** Step from one doorway tile to the next. */
		FIntPoint DoorStep = FIntPoint::ZeroValue;
		int32 NumDoorTiles = 1;
		/** For remembering which slots are in use. */
		FIntPoint Key = FIntPoint::ZeroValue;
	};

	bool IsWalkableKind(uint8 Kind)
	{
		return Kind != (uint8)ERoomTile::Solid && Kind != (uint8)ERoomTile::Window && Kind != (uint8)ERoomTile::Hole;
	}

	/** A1, B7, AA12: how a spreadsheet names a cell. */
	FString CellName(int32 Line, int32 Column)
	{
		FString Letters;
		for (int32 Value = Column + 1; Value > 0; Value = (Value - 1) / 26)
		{
			Letters.InsertAt(0, (TCHAR)(TEXT('A') + (Value - 1) % 26));
		}
		return FString::Printf(TEXT("%s%d"), *Letters, Line + 1);
	}

	const TCHAR* const PlanSymbolHelp = TEXT("Use # for walls, . for floor, : for corridor, D for a doorway, W for a window, S for the start, X for the end, P1 P2 ... for pickups, E1 E2 ... for enemies, T1 T2 ... for teleporters to other levels, O for a hole in an upper floor, and the arrows ^ v < > for stairs up to the next floor, pointing uphill. A row that says FLOOR starts the next floor up.");

	struct FRouteNode
	{
		int32 Cost = 0;
		int32 State = 0;
		bool operator<(const FRouteNode& Other) const { return Cost < Other.Cost; }
	};
}

URoomLayout* URoomLayout::CreateRoomLayout(UObject* WorldContextObject, int32 InWidth, int32 InHeight)
{
	URoomLayout* Layout = NewObject<URoomLayout>(WorldContextObject ? WorldContextObject : GetTransientPackage());
	Layout->Initialize(InWidth, InHeight);
	return Layout;
}

void URoomLayout::Initialize(int32 InWidth, int32 InHeight)
{
	Width = FMath::Clamp(InWidth, 1, MaxLayoutSize);
	Height = FMath::Clamp(InHeight, 1, MaxLayoutSize);
	Tiles.Init((uint8)ERoomTile::Solid, Width * Height);
	TileRooms.Init(INDEX_NONE, Width * Height);
	Rooms.Reset();
	Doorways.Reset();
	Windows.Reset();
	SpawnPoints.Reset();
	UsedDoorSlots.Reset();
	UpperFloors.Reset();
	Stairs.Reset();
	PlanWarnings.Reset();
	PlanOrigin = FIntPoint(-1, -1);
	StartTile = FIntPoint(-1, -1);
	EndTile = FIntPoint(-1, -1);
	StartFloor = 0;
	EndFloor = 0;
	++Revision;
}

URoomLayout* URoomLayout::GetFloor(int32 Floor) const
{
	if (Floor == 0)
	{
		return const_cast<URoomLayout*>(this);
	}
	return UpperFloors.IsValidIndex(Floor - 1) ? UpperFloors[Floor - 1].Get() : nullptr;
}

FIntPoint URoomLayout::GetStairsDirection(ERoomTile Kind)
{
	switch (Kind)
	{
	case ERoomTile::StairsPlusX:  return FIntPoint(1, 0);
	case ERoomTile::StairsMinusX: return FIntPoint(-1, 0);
	case ERoomTile::StairsPlusY:  return FIntPoint(0, 1);
	case ERoomTile::StairsMinusY: return FIntPoint(0, -1);
	default:                      return FIntPoint::ZeroValue;
	}
}

FString URoomLayout::GetCellName(FIntPoint Tile) const
{
	// The top line of a plan is the row furthest along +X.
	return PlanOrigin.X < 0 ? FString() : CellName(PlanOrigin.X + (Width - 1 - Tile.X), PlanOrigin.Y + Tile.Y);
}

void URoomLayout::RebuildStairs()
{
	Stairs.Reset();
	for (int32 Y = 0; Y < Height; ++Y)
	{
		for (int32 X = 0; X < Width; ++X)
		{
			const FIntPoint Tile(X, Y);
			const ERoomTile Kind = GetTile(Tile);
			const FIntPoint Uphill = GetStairsDirection(Kind);
			// A flight starts at a stair tile with no stair tile of the same kind below it.
			if (!IsStairs(Kind) || (IsInside(Tile - Uphill) && GetTile(Tile - Uphill) == Kind))
			{
				continue;
			}
			FRoomStairs& Flight = Stairs.AddDefaulted_GetRef();
			Flight.Foot = Tile;
			Flight.Direction = Uphill;
			Flight.Length = 1;
			while (IsInside(Flight.Landing()) && GetTile(Flight.Landing()) == Kind)
			{
				++Flight.Length;
			}
		}
	}
}

bool URoomLayout::IsWholeLevelReachable() const
{
	const int32 NumFloors = GetNumFloors();
	const int32 PerFloor = Width * Height;
	if (!HasStart() || PerFloor == 0)
	{
		return IsFullyConnected();
	}

	int32 Wanted = 0;
	for (int32 Floor = 0; Floor < NumFloors; ++Floor)
	{
		Wanted += GetFloor(Floor)->GetNumWalkableTiles();
	}

	TArray<bool> bReached;
	bReached.Init(false, PerFloor * NumFloors);
	TArray<FIntVector> Queue;   // X and Y are the tile, Z the floor.
	const auto Visit = [&](int32 Floor, FIntPoint Tile)
	{
		const URoomLayout* Plan = GetFloor(Floor);
		if (Plan && Plan->IsInside(Tile) && Plan->IsWalkable(Tile) && !bReached[Floor * PerFloor + TileIndex(Tile.X, Tile.Y)])
		{
			bReached[Floor * PerFloor + TileIndex(Tile.X, Tile.Y)] = true;
			Queue.Add(FIntVector(Tile.X, Tile.Y, Floor));
		}
	};
	Visit(StartFloor, StartTile);
	int32 Reached = 0;
	for (int32 Head = 0; Head < Queue.Num(); ++Head)
	{
		++Reached;
		const FIntPoint Tile(Queue[Head].X, Queue[Head].Y);
		const int32 Floor = Queue[Head].Z;
		const URoomLayout* Plan = GetFloor(Floor);
		for (const FIntPoint& Step : SideSteps)
		{
			const FIntPoint Next = Tile + Step;
			Visit(Floor, Next);
			// Step into a hole and you land on whatever is below it.
			for (int32 Below = Floor; Below > 0 && GetFloor(Below)->GetTile(Next) == ERoomTile::Hole; --Below)
			{
				Visit(Below - 1, Next);
			}
		}
		// Up the stairs from their top tile, and down them from the landing.
		for (const FRoomStairs& Flight : Plan->GetStairs())
		{
			if (Flight.Top() == Tile)
			{
				Visit(Floor + 1, Flight.Landing());
			}
		}
		if (const URoomLayout* Under = Floor > 0 ? GetFloor(Floor - 1) : nullptr)
		{
			for (const FRoomStairs& Flight : Under->GetStairs())
			{
				if (Flight.Landing() == Tile)
				{
					Visit(Floor - 1, Flight.Top());
				}
			}
		}
	}
	return Reached == Wanted;
}

bool URoomLayout::HasStart() const
{
	const URoomLayout* Floor = GetFloor(StartFloor);
	return Floor && Floor->IsWalkable(StartTile);
}

bool URoomLayout::HasEnd() const
{
	const URoomLayout* Floor = GetFloor(EndFloor);
	return Floor && Floor->IsWalkable(EndTile);
}

ERoomTile URoomLayout::GetTile(FIntPoint Tile) const
{
	return IsInside(Tile) ? (ERoomTile)Tiles[TileIndex(Tile.X, Tile.Y)] : ERoomTile::Solid;
}

void URoomLayout::SetTile(FIntPoint Tile, ERoomTile Kind)
{
	if (IsInside(Tile))
	{
		const int32 Index = TileIndex(Tile.X, Tile.Y);
		Tiles[Index] = (uint8)Kind;
		if (Kind != ERoomTile::Room)
		{
			TileRooms[Index] = INDEX_NONE;
		}
		++Revision;
	}
}

bool URoomLayout::IsWall(FIntPoint Tile) const
{
	if (GetTile(Tile) != ERoomTile::Solid || !IsInside(Tile))
	{
		return false;
	}
	// Diagonals count too, so the corners of a room are filled in.
	for (int32 DX = -1; DX <= 1; ++DX)
	{
		for (int32 DY = -1; DY <= 1; ++DY)
		{
			// A hole needs walls round it as much as floor does.
			const FIntPoint Next = Tile + FIntPoint(DX, DY);
			if ((DX != 0 || DY != 0) && (IsWalkable(Next) || GetTile(Next) == ERoomTile::Hole))
			{
				return true;
			}
		}
	}
	return false;
}

int32 URoomLayout::GetRoomAtTile(FIntPoint Tile) const
{
	return IsInside(Tile) ? TileRooms[TileIndex(Tile.X, Tile.Y)] : INDEX_NONE;
}

int32 URoomLayout::GetNumWalkableTiles() const
{
	int32 Count = 0;
	for (const uint8 Tile : Tiles)
	{
		Count += IsWalkableKind(Tile) ? 1 : 0;
	}
	return Count;
}

// ------------------------------------------------------------------- Rooms

bool URoomLayout::CanPlaceRoom(FIntPoint Min, FIntPoint Size, int32 Clearance) const
{
	Clearance = FMath::Max(Clearance, 1);   // Always leave room for the walls.
	if (Size.X < 1 || Size.Y < 1)
	{
		return false;
	}
	const FIntPoint Max = Min + Size - FIntPoint(1, 1);
	if (Min.X < Clearance || Min.Y < Clearance || Max.X > Width - 1 - Clearance || Max.Y > Height - 1 - Clearance)
	{
		return false;
	}
	for (const FRoomArea& Room : Rooms)
	{
		const FIntPoint OtherMax = Room.Max();
		const bool bApartInX = Min.X > OtherMax.X + Clearance || Room.Min.X > Max.X + Clearance;
		const bool bApartInY = Min.Y > OtherMax.Y + Clearance || Room.Min.Y > Max.Y + Clearance;
		if (!bApartInX && !bApartInY)
		{
			return false;
		}
	}
	return true;
}

int32 URoomLayout::AddRoom(FIntPoint Min, FIntPoint Size, int32 Clearance)
{
	if (!CanPlaceRoom(Min, Size, Clearance))
	{
		return INDEX_NONE;
	}

	FRoomArea Room;
	Room.RoomId = Rooms.Num();
	Room.Min = Min;
	Room.Size = Size;
	Room.Centre = Min + FIntPoint(Size.X / 2, Size.Y / 2);
	Rooms.Add(Room);

	for (int32 Y = Min.Y; Y < Min.Y + Size.Y; ++Y)
	{
		for (int32 X = Min.X; X < Min.X + Size.X; ++X)
		{
			Tiles[TileIndex(X, Y)] = (uint8)ERoomTile::Room;
			TileRooms[TileIndex(X, Y)] = Room.RoomId;
		}
	}
	++Revision;
	return Room.RoomId;
}

bool URoomLayout::ConnectRooms(int32 RoomA, int32 RoomB, int32 CorridorWidth, int32 DoorWidth)
{
	if (!Rooms.IsValidIndex(RoomA) || !Rooms.IsValidIndex(RoomB) || RoomA == RoomB)
	{
		return false;
	}
	const int32 W = FMath::Clamp(CorridorWidth, 1, 20);
	const int32 D = FMath::Clamp(DoorWidth, 1, W);

	// Corridors may not touch a room or the wall round it. Doorways are the only way through.
	TArray<bool> Blocked;
	Blocked.Init(false, Width * Height);
	for (const FRoomArea& Room : Rooms)
	{
		const FIntPoint Max = Room.Max();
		for (int32 Y = FMath::Max(Room.Min.Y - 1, 0); Y <= FMath::Min(Max.Y + 1, Height - 1); ++Y)
		{
			for (int32 X = FMath::Max(Room.Min.X - 1, 0); X <= FMath::Min(Max.X + 1, Width - 1); ++X)
			{
				Blocked[TileIndex(X, Y)] = true;
			}
		}
	}

	// A corridor is drawn by sliding a W x W square along a route. For each position of the square's
	// corner: 0 = cannot go here, 1 = only reuses corridor that already exists, 2 = digs new corridor.
	TArray<uint8> Brush;
	Brush.Init(0, Width * Height);
	for (int32 Y = 1; Y + W <= Height - 1; ++Y)
	{
		for (int32 X = 1; X + W <= Width - 1; ++X)
		{
			uint8 State = 1;
			for (int32 BY = Y; BY < Y + W && State != 0; ++BY)
			{
				for (int32 BX = X; BX < X + W; ++BX)
				{
					const int32 Index = TileIndex(BX, BY);
					const ERoomTile Kind = (ERoomTile)Tiles[Index];
					if (Blocked[Index] || (Kind != ERoomTile::Solid && Kind != ERoomTile::Corridor))
					{
						State = 0;
						break;
					}
					if (Kind == ERoomTile::Solid)
					{
						State = 2;
					}
				}
			}
			Brush[TileIndex(X, Y)] = State;
		}
	}

	const auto MakeSlot = [&](const FRoomArea& Room, int32 Side, const FRoomArea& Towards, FDoorSlot& Slot) -> bool
	{
		const FIntPoint Max = Room.Max();
		const bool bSideFacesX = Side < 2;   // The side faces along X, so positions on it are measured along Y.
		const int32 Low = bSideFacesX ? Room.Min.Y : Room.Min.X;
		const int32 High = bSideFacesX ? Max.Y : Max.X;
		const int32 Length = High - Low + 1;
		const int32 Target = bSideFacesX ? Towards.Centre.Y : Towards.Centre.X;

		// Position of the corridor square along the side: as close to the other room as the side allows.
		// Where the side is long enough, stay one tile clear of the room's corners.
		const int32 Inset = Length >= W + 2 ? 1 : 0;
		int32 Position = Length >= W ? FMath::Clamp(Target - W / 2, Low + Inset, High - W + 1 - Inset) : Low - (W - Length) / 2;

		// Share a doorway that is already close by, rather than cutting two side by side.
		Slot.Key = FIntPoint(Room.RoomId * 4 + Side, 0);
		for (const FIntPoint& Used : UsedDoorSlots)
		{
			if (Used.X == Slot.Key.X && FMath::Abs(Used.Y - Position) <= W)
			{
				Position = Used.Y;
				break;
			}
		}
		Slot.Key.Y = Position;

		Slot.NumDoorTiles = FMath::Min(D, Length);
		const int32 DoorStart = FMath::Clamp(Position + (W - Slot.NumDoorTiles) / 2, Low, High - Slot.NumDoorTiles + 1);

		switch (Side)
		{
		case 0:  Slot.Anchor = FIntPoint(Max.X + 2, Position);          Slot.FirstDoor = FIntPoint(Max.X + 1, DoorStart);      break;
		case 1:  Slot.Anchor = FIntPoint(Room.Min.X - 1 - W, Position); Slot.FirstDoor = FIntPoint(Room.Min.X - 1, DoorStart); break;
		case 2:  Slot.Anchor = FIntPoint(Position, Max.Y + 2);          Slot.FirstDoor = FIntPoint(DoorStart, Max.Y + 1);      break;
		default: Slot.Anchor = FIntPoint(Position, Room.Min.Y - 1 - W); Slot.FirstDoor = FIntPoint(DoorStart, Room.Min.Y - 1); break;
		}
		Slot.DoorStep = bSideFacesX ? FIntPoint(0, 1) : FIntPoint(1, 0);
		return IsInside(Slot.Anchor) && Brush[TileIndex(Slot.Anchor.X, Slot.Anchor.Y)] != 0;
	};

	// Sides to try, starting with the one that faces the other room.
	const auto SidesInOrder = [](const FRoomArea& From, const FRoomArea& To, int32 OutSides[4])
	{
		const FIntPoint Delta = To.Centre - From.Centre;
		const int32 AlongX = Delta.X >= 0 ? 0 : 1;
		const int32 AlongY = Delta.Y >= 0 ? 2 : 3;
		const bool bXFirst = FMath::Abs(Delta.X) >= FMath::Abs(Delta.Y);
		OutSides[0] = bXFirst ? AlongX : AlongY;
		OutSides[1] = bXFirst ? AlongY : AlongX;
		OutSides[2] = bXFirst ? (AlongY ^ 1) : (AlongX ^ 1);
		OutSides[3] = bXFirst ? (AlongX ^ 1) : (AlongY ^ 1);
	};

	int32 SidesA[4];
	int32 SidesB[4];
	SidesInOrder(Rooms[RoomA], Rooms[RoomB], SidesA);
	SidesInOrder(Rooms[RoomB], Rooms[RoomA], SidesB);

	const int32 StepCostNew = 10;
	const int32 StepCostReuse = 4;
	const int32 TurnCost = 12;

	TArray<int32> Cost;
	TArray<int32> Parent;
	TArray<FRouteNode> Open;

	for (int32 TryA = 0; TryA < 4; ++TryA)
	{
		for (int32 TryB = 0; TryB < 4; ++TryB)
		{
			FDoorSlot SlotA;
			FDoorSlot SlotB;
			if (!MakeSlot(Rooms[RoomA], SidesA[TryA], Rooms[RoomB], SlotA) || !MakeSlot(Rooms[RoomB], SidesB[TryB], Rooms[RoomA], SlotB))
			{
				continue;
			}

			// Cheapest route for the square from one doorway to the other. Turning costs extra, which
			// keeps corridors straight, and reusing a corridor is cheap, which makes them join up.
			// A state is a position and the direction the square was moving when it got there.
			Cost.Init(MAX_int32, Width * Height * 4);
			Parent.Init(INDEX_NONE, Width * Height * 4);
			Open.Reset();
			const int32 StartIndex = TileIndex(SlotA.Anchor.X, SlotA.Anchor.Y);
			const int32 GoalIndex = TileIndex(SlotB.Anchor.X, SlotB.Anchor.Y);
			for (int32 Direction = 0; Direction < 4; ++Direction)
			{
				Cost[StartIndex * 4 + Direction] = 0;
				Open.HeapPush(FRouteNode{ 0, StartIndex * 4 + Direction });
			}

			int32 GoalState = INDEX_NONE;
			while (Open.Num() > 0)
			{
				FRouteNode Node;
				Open.HeapPop(Node, EAllowShrinking::No);
				if (Node.Cost > Cost[Node.State])
				{
					continue;   // An old entry: a cheaper way here was found later.
				}
				const int32 Index = Node.State / 4;
				if (Index == GoalIndex)
				{
					GoalState = Node.State;
					break;
				}
				const int32 Direction = Node.State % 4;
				const FIntPoint Position(Index % Width, Index / Width);
				for (int32 NewDirection = 0; NewDirection < 4; ++NewDirection)
				{
					const FIntPoint Next = Position + SideSteps[NewDirection];
					if (!IsInside(Next))
					{
						continue;
					}
					const int32 NextIndex = TileIndex(Next.X, Next.Y);
					if (Brush[NextIndex] == 0)
					{
						continue;
					}
					const int32 NextState = NextIndex * 4 + NewDirection;
					const int32 NextCost = Node.Cost + (Brush[NextIndex] == 2 ? StepCostNew : StepCostReuse) + (NewDirection != Direction ? TurnCost : 0);
					if (NextCost < Cost[NextState])
					{
						Cost[NextState] = NextCost;
						Parent[NextState] = Node.State;
						Open.HeapPush(FRouteNode{ NextCost, NextState });
					}
				}
			}

			if (GoalState == INDEX_NONE)
			{
				continue;   // No way round from these two sides. Try another pair.
			}

			// Dig the corridor.
			for (int32 State = GoalState; State != INDEX_NONE; State = Parent[State])
			{
				const int32 Index = State / 4;
				const FIntPoint Position(Index % Width, Index / Width);
				for (int32 BY = Position.Y; BY < Position.Y + W; ++BY)
				{
					for (int32 BX = Position.X; BX < Position.X + W; ++BX)
					{
						uint8& Tile = Tiles[TileIndex(BX, BY)];
						if (Tile == (uint8)ERoomTile::Solid)
						{
							Tile = (uint8)ERoomTile::Corridor;
						}
					}
				}
			}

			// Cut the doorways.
			for (const FDoorSlot* Slot : { &SlotA, &SlotB })
			{
				for (int32 Step = 0; Step < Slot->NumDoorTiles; ++Step)
				{
					const FIntPoint Door = Slot->FirstDoor + Slot->DoorStep * Step;
					if (IsInside(Door))
					{
						Tiles[TileIndex(Door.X, Door.Y)] = (uint8)ERoomTile::Door;
					}
				}
				UsedDoorSlots.AddUnique(Slot->Key);
			}
			++Revision;
			return true;
		}
	}
	return false;
}

// --------------------------------------------------------------- Finishing

void URoomLayout::DiscoverRooms()
{
	Rooms.Reset();
	TileRooms.Init(INDEX_NONE, Width * Height);

	TArray<FIntPoint> Queue;
	for (int32 Y = 0; Y < Height; ++Y)
	{
		for (int32 X = 0; X < Width; ++X)
		{
			if (Tiles[TileIndex(X, Y)] != (uint8)ERoomTile::Room || TileRooms[TileIndex(X, Y)] != INDEX_NONE)
			{
				continue;
			}

			// Everything that can be reached over room floor from here is one room.
			FRoomArea Room;
			Room.RoomId = Rooms.Num();
			FIntPoint Min(X, Y);
			FIntPoint Max(X, Y);
			Queue.Reset();
			Queue.Add(FIntPoint(X, Y));
			TileRooms[TileIndex(X, Y)] = Room.RoomId;
			for (int32 Head = 0; Head < Queue.Num(); ++Head)
			{
				const FIntPoint Tile = Queue[Head];
				Min = FIntPoint(FMath::Min(Min.X, Tile.X), FMath::Min(Min.Y, Tile.Y));
				Max = FIntPoint(FMath::Max(Max.X, Tile.X), FMath::Max(Max.Y, Tile.Y));
				for (const FIntPoint& Step : SideSteps)
				{
					const FIntPoint Next = Tile + Step;
					if (IsInside(Next) && Tiles[TileIndex(Next.X, Next.Y)] == (uint8)ERoomTile::Room && TileRooms[TileIndex(Next.X, Next.Y)] == INDEX_NONE)
					{
						TileRooms[TileIndex(Next.X, Next.Y)] = Room.RoomId;
						Queue.Add(Next);
					}
				}
			}
			Room.Min = Min;
			Room.Size = Max - Min + FIntPoint(1, 1);

			// The middle of an L-shaped room may be a wall, so use the floor tile nearest the middle.
			const FIntPoint Middle = Min + FIntPoint(Room.Size.X / 2, Room.Size.Y / 2);
			int32 Best = MAX_int32;
			for (const FIntPoint& Tile : Queue)
			{
				const int32 Distance = FMath::Abs(Tile.X - Middle.X) + FMath::Abs(Tile.Y - Middle.Y);
				if (Distance < Best)
				{
					Best = Distance;
					Room.Centre = Tile;
				}
			}
			Rooms.Add(Room);
		}
	}
}

bool URoomLayout::AddSpawnPoint(ERoomSpawnKind Kind, int32 Number, FIntPoint Tile)
{
	const ERoomTile TileKind = GetTile(Tile);
	if (TileKind != ERoomTile::Room && TileKind != ERoomTile::Corridor)
	{
		return false;
	}
	FRoomSpawnPoint Point;
	Point.Kind = Kind;
	Point.Number = FMath::Max(Number, 1);
	Point.Tile = Tile;
	SpawnPoints.Add(Point);
	++Revision;
	return true;
}

void URoomLayout::RebuildDoorways()
{
	FindOpenings(ERoomTile::Door, Doorways);
	FindOpenings(ERoomTile::Window, Windows);
}

void URoomLayout::FindOpenings(ERoomTile OpeningKind, TArray<FRoomDoorway>& OutOpenings) const
{
	OutOpenings.Reset();
	TArray<bool> Seen;
	Seen.Init(false, Width * Height);
	TArray<FIntPoint> Queue;

	const auto IsFloor = [this](FIntPoint Tile)
	{
		const ERoomTile Kind = GetTile(Tile);
		return Kind == ERoomTile::Room || Kind == ERoomTile::Corridor;
	};

	for (int32 Y = 0; Y < Height; ++Y)
	{
		for (int32 X = 0; X < Width; ++X)
		{
			if (Tiles[TileIndex(X, Y)] != (uint8)OpeningKind || Seen[TileIndex(X, Y)])
			{
				continue;
			}

			// Door (or window) tiles that touch each other make one opening.
			FIntPoint Min(X, Y);
			FIntPoint Max(X, Y);
			Queue.Reset();
			Queue.Add(FIntPoint(X, Y));
			Seen[TileIndex(X, Y)] = true;
			for (int32 Head = 0; Head < Queue.Num(); ++Head)
			{
				const FIntPoint Tile = Queue[Head];
				Min = FIntPoint(FMath::Min(Min.X, Tile.X), FMath::Min(Min.Y, Tile.Y));
				Max = FIntPoint(FMath::Max(Max.X, Tile.X), FMath::Max(Max.Y, Tile.Y));
				for (const FIntPoint& Step : SideSteps)
				{
					const FIntPoint Next = Tile + Step;
					if (IsInside(Next) && Tiles[TileIndex(Next.X, Next.Y)] == (uint8)OpeningKind && !Seen[TileIndex(Next.X, Next.Y)])
					{
						Seen[TileIndex(Next.X, Next.Y)] = true;
						Queue.Add(Next);
					}
				}
			}

			// Which way do you walk through it? Look for floor on the low X and high X sides.
			bool bFloorAlongX = false;
			for (int32 CheckY = Min.Y; CheckY <= Max.Y; ++CheckY)
			{
				bFloorAlongX |= IsFloor(FIntPoint(Min.X - 1, CheckY)) || IsFloor(FIntPoint(Max.X + 1, CheckY));
			}

			FRoomDoorway Doorway;
			Doorway.Tile = Min;
			Doorway.bPassageAlongX = bFloorAlongX;
			const FIntPoint Size = Max - Min + FIntPoint(1, 1);
			Doorway.Width = bFloorAlongX ? Size.Y : Size.X;
			Doorway.Depth = bFloorAlongX ? Size.X : Size.Y;

			// The rooms on each side, looking along every row of the doorway in case it is not centred.
			for (int32 Offset = 0; Offset < Doorway.Width; ++Offset)
			{
				const FIntPoint Before = bFloorAlongX ? FIntPoint(Min.X - 1, Min.Y + Offset) : FIntPoint(Min.X + Offset, Min.Y - 1);
				const FIntPoint After = bFloorAlongX ? FIntPoint(Max.X + 1, Min.Y + Offset) : FIntPoint(Min.X + Offset, Max.Y + 1);
				if (Doorway.RoomBefore == INDEX_NONE)
				{
					Doorway.RoomBefore = GetRoomAtTile(Before);
				}
				if (Doorway.RoomAfter == INDEX_NONE)
				{
					Doorway.RoomAfter = GetRoomAtTile(After);
				}
			}
			OutOpenings.Add(Doorway);
		}
	}
}

TArray<int32> URoomLayout::DistancesFrom(FIntPoint From) const
{
	TArray<int32> Distance;
	Distance.Init(INDEX_NONE, Width * Height);
	if (!IsWalkable(From))
	{
		return Distance;
	}

	TArray<FIntPoint> Queue;
	Queue.Add(From);
	Distance[TileIndex(From.X, From.Y)] = 0;
	for (int32 Head = 0; Head < Queue.Num(); ++Head)
	{
		const FIntPoint Tile = Queue[Head];
		const int32 Next = Distance[TileIndex(Tile.X, Tile.Y)] + 1;
		for (const FIntPoint& Step : SideSteps)
		{
			const FIntPoint Neighbour = Tile + Step;
			if (IsWalkable(Neighbour) && Distance[TileIndex(Neighbour.X, Neighbour.Y)] == INDEX_NONE)
			{
				Distance[TileIndex(Neighbour.X, Neighbour.Y)] = Next;
				Queue.Add(Neighbour);
			}
		}
	}
	return Distance;
}

void URoomLayout::FinishLayout()
{
	if (Rooms.Num() == 0)
	{
		DiscoverRooms();
	}
	RebuildDoorways();
	RebuildStairs();

	if (bUpperFloor)
	{
		// An upper floor keeps a start or an end that was drawn on it, and never chooses one: the ground floor's layout does that.
		StartTile = IsWalkable(StartTile) ? StartTile : FIntPoint(-1, -1);
		EndTile = IsWalkable(EndTile) ? EndTile : FIntPoint(-1, -1);
		++Revision;
		return;
	}

	if (!HasStart())
	{
		StartFloor = 0;
		StartTile = FIntPoint(-1, -1);
		if (Rooms.Num() > 0)
		{
			StartTile = Rooms[0].Centre;
		}
		else
		{
			// No rooms at all, only corridors: start on the first floor tile.
			for (int32 Index = 0; Index < Tiles.Num(); ++Index)
			{
				if (IsWalkableKind(Tiles[Index]))
				{
					StartTile = FIntPoint(Index % Width, Index / Width);
					break;
				}
			}
		}
	}

	if (!HasEnd() && StartFloor != 0)
	{
		// The start is upstairs and no end was drawn: the first room on the ground floor will do.
		EndFloor = Rooms.Num() > 0 ? 0 : StartFloor;
		EndTile = Rooms.Num() > 0 ? Rooms[0].Centre : StartTile;
	}
	else if (!HasEnd() && IsWalkable(StartTile))
	{
		EndFloor = 0;
		// The goal is the room that takes longest to walk to.
		const TArray<int32> Distance = DistancesFrom(StartTile);
		EndTile = StartTile;
		int32 Furthest = 0;
		for (const FRoomArea& Room : Rooms)
		{
			const int32 RoomDistance = Distance[TileIndex(Room.Centre.X, Room.Centre.Y)];
			if (RoomDistance > Furthest)
			{
				Furthest = RoomDistance;
				EndTile = Room.Centre;
			}
		}
		if (Furthest == 0)
		{
			// One room, or none: use the furthest tile instead.
			for (int32 Index = 0; Index < Distance.Num(); ++Index)
			{
				if (Distance[Index] > Furthest)
				{
					Furthest = Distance[Index];
					EndTile = FIntPoint(Index % Width, Index / Width);
				}
			}
		}
	}
	++Revision;
}

void URoomLayout::CropToContent()
{
	FIntPoint Min(MAX_int32, MAX_int32);
	FIntPoint Max(-1, -1);
	for (int32 Y = 0; Y < Height; ++Y)
	{
		for (int32 X = 0; X < Width; ++X)
		{
			if (Tiles[TileIndex(X, Y)] != (uint8)ERoomTile::Solid)   // Floor, doorways and windows.
			{
				Min = FIntPoint(FMath::Min(Min.X, X), FMath::Min(Min.Y, Y));
				Max = FIntPoint(FMath::Max(Max.X, X), FMath::Max(Max.Y, Y));
			}
		}
	}
	if (Max.X < 0)
	{
		return;   // Nothing built yet.
	}

	const FIntPoint Offset = Min - FIntPoint(1, 1);
	const int32 NewWidth = Max.X - Min.X + 3;
	const int32 NewHeight = Max.Y - Min.Y + 3;
	if (Offset == FIntPoint::ZeroValue && NewWidth == Width && NewHeight == Height)
	{
		return;
	}

	TArray<uint8> NewTiles;
	TArray<int32> NewTileRooms;
	NewTiles.Init((uint8)ERoomTile::Solid, NewWidth * NewHeight);
	NewTileRooms.Init(INDEX_NONE, NewWidth * NewHeight);
	for (int32 Y = Min.Y; Y <= Max.Y; ++Y)
	{
		for (int32 X = Min.X; X <= Max.X; ++X)
		{
			const int32 NewIndex = (Y - Offset.Y) * NewWidth + (X - Offset.X);
			NewTiles[NewIndex] = Tiles[TileIndex(X, Y)];
			NewTileRooms[NewIndex] = TileRooms[TileIndex(X, Y)];
		}
	}
	Tiles = MoveTemp(NewTiles);
	TileRooms = MoveTemp(NewTileRooms);
	Width = NewWidth;
	Height = NewHeight;

	for (FRoomArea& Room : Rooms)
	{
		Room.Min -= Offset;
		Room.Centre -= Offset;
	}
	for (FRoomDoorway& Doorway : Doorways)
	{
		Doorway.Tile -= Offset;
	}
	for (FRoomDoorway& Window : Windows)
	{
		Window.Tile -= Offset;
	}
	for (FRoomSpawnPoint& Point : SpawnPoints)
	{
		Point.Tile -= Offset;
	}
	for (FIntPoint& Slot : UsedDoorSlots)
	{
		Slot.Y -= (Slot.X % 4) < 2 ? Offset.Y : Offset.X;
	}
	if (StartTile.X >= 0)
	{
		StartTile -= Offset;
	}
	if (EndTile.X >= 0)
	{
		EndTile -= Offset;
	}
	++Revision;
}

// ----------------------------------------------------------------- Queries

bool URoomLayout::IsFullyConnected() const
{
	for (int32 Index = 0; Index < Tiles.Num(); ++Index)
	{
		if (IsWalkableKind(Tiles[Index]))
		{
			const TArray<int32> Distance = DistancesFrom(FIntPoint(Index % Width, Index / Width));
			int32 Reached = 0;
			for (const int32 Value : Distance)
			{
				Reached += Value != INDEX_NONE ? 1 : 0;
			}
			return Reached == GetNumWalkableTiles();
		}
	}
	return false;
}

TArray<FIntPoint> URoomLayout::FindPath(FIntPoint From, FIntPoint To) const
{
	TArray<FIntPoint> Path;
	if (!IsWalkable(From) || !IsWalkable(To))
	{
		return Path;
	}

	// Measure from the far end, then walk downhill from the near end.
	const TArray<int32> Distance = DistancesFrom(To);
	if (Distance[TileIndex(From.X, From.Y)] == INDEX_NONE)
	{
		return Path;
	}
	FIntPoint Tile = From;
	Path.Add(Tile);
	while (Tile != To)
	{
		const int32 Here = Distance[TileIndex(Tile.X, Tile.Y)];
		for (const FIntPoint& Step : SideSteps)
		{
			const FIntPoint Next = Tile + Step;
			if (IsInside(Next) && Distance[TileIndex(Next.X, Next.Y)] == Here - 1)
			{
				Tile = Next;
				break;
			}
		}
		Path.Add(Tile);
	}
	return Path;
}

void URoomLayout::CopyFrom(const URoomLayout* Other)
{
	if (!Other || Other == this)
	{
		return;
	}
	Width = Other->Width;
	Height = Other->Height;
	Tiles = Other->Tiles;
	TileRooms = Other->TileRooms;
	Rooms = Other->Rooms;
	Doorways = Other->Doorways;
	Windows = Other->Windows;
	SpawnPoints = Other->SpawnPoints;
	UsedDoorSlots = Other->UsedDoorSlots;
	StartTile = Other->StartTile;
	EndTile = Other->EndTile;
	StartFloor = Other->StartFloor;
	EndFloor = Other->EndFloor;
	bUpperFloor = Other->bUpperFloor;
	Stairs = Other->Stairs;
	PlanWarnings = Other->PlanWarnings;
	PlanOrigin = Other->PlanOrigin;
	UpperFloors.Reset();
	for (const URoomLayout* Upper : Other->UpperFloors)
	{
		URoomLayout* Copy = NewObject<URoomLayout>(this);
		Copy->CopyFrom(Upper);
		UpperFloors.Add(Copy);
	}
	++Revision;
}

// -------------------------------------------------------------- Floor plan

bool URoomLayout::ParsePlanCell(const FString& Token, FPlanCell& OutCell)
{
	OutCell = FPlanCell();
	const FString Symbol = Token.TrimStartAndEnd().ToUpper();
	if (Symbol == TEXT("#"))
	{
		return true;
	}
	if (Symbol == TEXT("."))
	{
		OutCell.Kind = ERoomTile::Room;
		return true;
	}
	if (Symbol == TEXT(":"))
	{
		OutCell.Kind = ERoomTile::Corridor;
		return true;
	}
	if (Symbol == TEXT("D"))
	{
		OutCell.Kind = ERoomTile::Door;
		return true;
	}
	if (Symbol == TEXT("W"))
	{
		OutCell.Kind = ERoomTile::Window;
		return true;
	}
	if (Symbol == TEXT("O"))
	{
		OutCell.Kind = ERoomTile::Hole;
		return true;
	}
	// Stairs: an arrow pointing uphill. Up the sheet is +X and to the right is +Y.
	if (Symbol == TEXT("^") || Symbol == TEXT("V") || Symbol == TEXT(">") || Symbol == TEXT("<"))
	{
		OutCell.Kind = Symbol == TEXT("^") ? ERoomTile::StairsPlusX : Symbol == TEXT("V") ? ERoomTile::StairsMinusX
			: Symbol == TEXT(">") ? ERoomTile::StairsPlusY : ERoomTile::StairsMinusY;
		return true;
	}

	// Everything else stands on floor.
	OutCell.Kind = ERoomTile::Room;
	if (Symbol == TEXT("S"))
	{
		OutCell.bStart = true;
		return true;
	}
	// E on its own was the end before enemies were added, so it still is.
	if (Symbol == TEXT("X") || Symbol == TEXT("E"))
	{
		OutCell.bEnd = true;
		return true;
	}
	if (Symbol.Len() >= 1 && Symbol.Len() <= 4 && (Symbol[0] == TEXT('P') || Symbol[0] == TEXT('E') || Symbol[0] == TEXT('T')))
	{
		const FString Digits = Symbol.Mid(1);
		if (Digits.IsEmpty() || (Digits.IsNumeric() && !Digits.Contains(TEXT(".")) && !Digits.Contains(TEXT("-")) && !Digits.Contains(TEXT("+"))))
		{
			const int32 Number = Digits.IsEmpty() ? 1 : FCString::Atoi(*Digits);
			if (Number >= 1)
			{
				(Symbol[0] == TEXT('P') ? OutCell.PickupNumber : Symbol[0] == TEXT('E') ? OutCell.EnemyNumber : OutCell.TeleportNumber) = Number;
				return true;
			}
		}
	}
	return false;
}

bool URoomLayout::IsSpreadsheetText(const FString& Text, TCHAR& OutDelimiter)
{
	// Excel writes commas, or semicolons in countries that use a comma as the decimal point.
	// Cells copied and pasted from a spreadsheet are separated by tabs.
	int32 Commas = 0;
	int32 Semicolons = 0;
	int32 Tabs = 0;
	for (const TCHAR Character : Text)
	{
		Commas += Character == TEXT(',') ? 1 : 0;
		Semicolons += Character == TEXT(';') ? 1 : 0;
		Tabs += Character == TEXT('\t') ? 1 : 0;
	}
	OutDelimiter = TEXT(',');
	if (Tabs > Commas && Tabs >= Semicolons)
	{
		OutDelimiter = TEXT('\t');
	}
	else if (Semicolons > Commas)
	{
		OutDelimiter = TEXT(';');
	}
	return Commas + Semicolons + Tabs > 0;
}

bool URoomLayout::IsFloorMarkerLine(const FString& Line)
{
	// FLOOR, or FLOOR 2, in one cell and nothing else on the line.
	static const TCHAR* const FloorMarkerDelimiters[] = { TEXT(","), TEXT(";"), TEXT("\t") };
	FString Only;
	TArray<FString> Cells;
	Line.Replace(TEXT("\""), TEXT("")).ParseIntoArray(Cells, FloorMarkerDelimiters, UE_ARRAY_COUNT(FloorMarkerDelimiters), true);
	if (Cells.Num() == 0)
	{
		Cells.Add(Line);
	}
	for (const FString& Cell : Cells)
	{
		const FString Written = Cell.TrimStartAndEnd();
		if (!Written.IsEmpty())
		{
			if (!Only.IsEmpty())
			{
				return false;
			}
			Only = Written.ToUpper();
		}
	}
	if (!Only.RemoveFromStart(TEXT("FLOOR")))
	{
		return false;
	}
	Only.TrimStartAndEndInline();
	return Only.IsEmpty() || Only.IsNumeric();
}

bool URoomLayout::ReadCsvPlan(const FString& Text, TArray<TArray<FPlanCell>>& OutRows, FString& Error, int32 FirstLine, const FIntRect* Forced, FIntRect* OutRange)
{
	TCHAR Delimiter = TEXT(',');
	IsSpreadsheetText(Text, Delimiter);

	// What each cell of the sheet holds.
	enum ECellState : uint8 { Empty, Symbol, Other };
	struct FSheetCell
	{
		ECellState State = Empty;
		FPlanCell Plan;
		FString Written;
		int32 Group = INDEX_NONE;
	};

	TArray<FString> Lines;
	Text.ParseIntoArrayLines(Lines, false);
	TArray<TArray<FSheetCell>> Sheet;
	int32 NumColumns = 0;
	for (const FString& Line : Lines)
	{
		TArray<FSheetCell>& Row = Sheet.AddDefaulted_GetRef();
		FString Current;
		bool bInQuotes = false;
		const auto EndCell = [&Row, &Current]()
		{
			FSheetCell& Cell = Row.AddDefaulted_GetRef();
			Cell.Written = Current.TrimStartAndEnd();
			if (!Cell.Written.IsEmpty())
			{
				Cell.State = ParsePlanCell(Cell.Written, Cell.Plan) ? Symbol : Other;
			}
			Current.Reset();
		};
		for (const TCHAR Character : Line)
		{
			if (Character == TEXT('"'))
			{
				bInQuotes = !bInQuotes;   // Quotes go round cells that contain the separator, such as a title with a comma in it.
			}
			else if (Character == Delimiter && !bInQuotes)
			{
				EndCell();
			}
			else
			{
				Current.AppendChar(Character);
			}
		}
		EndCell();
		NumColumns = FMath::Max(NumColumns, Row.Num());
	}
	for (TArray<FSheetCell>& Row : Sheet)
	{
		Row.SetNum(NumColumns);
	}

	// Symbols that touch each other (corners count) are one group. A group at least 3 by 3 is part
	// of the plan. Anything smaller is a legend or a stray note, and is ignored.
	FIntPoint Min(MAX_int32, MAX_int32);
	FIntPoint Max(-1, -1);
	int32 NumGroups = 0;
	TArray<bool> bGroupKept;
	TArray<FIntPoint> Queue;
	for (int32 Line = 0; Line < Sheet.Num(); ++Line)
	{
		for (int32 Column = 0; Column < NumColumns; ++Column)
		{
			if (Sheet[Line][Column].State != Symbol || Sheet[Line][Column].Group != INDEX_NONE)
			{
				continue;
			}
			const int32 Group = NumGroups++;
			FIntPoint GroupMin(Line, Column);
			FIntPoint GroupMax(Line, Column);
			Queue.Reset();
			Queue.Add(FIntPoint(Line, Column));
			Sheet[Line][Column].Group = Group;
			for (int32 Head = 0; Head < Queue.Num(); ++Head)
			{
				const FIntPoint Cell = Queue[Head];
				GroupMin = FIntPoint(FMath::Min(GroupMin.X, Cell.X), FMath::Min(GroupMin.Y, Cell.Y));
				GroupMax = FIntPoint(FMath::Max(GroupMax.X, Cell.X), FMath::Max(GroupMax.Y, Cell.Y));
				for (int32 DL = -1; DL <= 1; ++DL)
				{
					for (int32 DC = -1; DC <= 1; ++DC)
					{
						const FIntPoint Next = Cell + FIntPoint(DL, DC);
						if (Sheet.IsValidIndex(Next.X) && Next.Y >= 0 && Next.Y < NumColumns
							&& Sheet[Next.X][Next.Y].State == Symbol && Sheet[Next.X][Next.Y].Group == INDEX_NONE)
						{
							Sheet[Next.X][Next.Y].Group = Group;
							Queue.Add(Next);
						}
					}
				}
			}
			const bool bKept = GroupMax.X - GroupMin.X >= 2 && GroupMax.Y - GroupMin.Y >= 2;
			bGroupKept.Add(bKept);
			if (bKept)
			{
				Min = FIntPoint(FMath::Min(Min.X, GroupMin.X), FMath::Min(Min.Y, GroupMin.Y));
				Max = FIntPoint(FMath::Max(Max.X, GroupMax.X), FMath::Max(Max.Y, GroupMax.Y));
			}
		}
	}
	if (Max.X < 0)
	{
		Error = FString(TEXT("No floor plan was found in the spreadsheet. Put one symbol in each cell. ")) + PlanSymbolHelp;
		return false;
	}

	const auto IsInPlan = [&](int32 Line, int32 Column)
	{
		return Sheet.IsValidIndex(Line) && Column >= 0 && Column < NumColumns
			&& Sheet[Line][Column].State == Symbol && bGroupKept[Sheet[Line][Column].Group];
	};

	// Something that is not a symbol, right up against the plan, is most likely a typing mistake.
	for (int32 Line = Min.X - 1; Line <= Max.X + 1; ++Line)
	{
		for (int32 Column = Min.Y - 1; Column <= Max.Y + 1; ++Column)
		{
			if (!Sheet.IsValidIndex(Line) || Column < 0 || Column >= NumColumns || Sheet[Line][Column].State != Other)
			{
				continue;
			}
			for (int32 DL = -1; DL <= 1; ++DL)
			{
				for (int32 DC = -1; DC <= 1; ++DC)
				{
					if (IsInPlan(Line + DL, Column + DC))
					{
						Error = FString::Printf(TEXT("Cell %s: '%s' is not a floor plan symbol. %s Keep titles and notes at least one empty cell away from the plan."),
							*CellName(Line + FirstLine, Column), *Sheet[Line][Column].Written.Left(20), PlanSymbolHelp);
						return false;
					}
				}
			}
		}
	}

	if (OutRange)
	{
		*OutRange = FIntRect(Min, Max);
	}
	if (Forced)
	{
		Min = Forced->Min;
		Max = Forced->Max;
	}
	OutRows.Reset();
	for (int32 Line = Min.X; Line <= Max.X; ++Line)
	{
		TArray<FPlanCell>& Row = OutRows.AddDefaulted_GetRef();
		for (int32 Column = Min.Y; Column <= Max.Y; ++Column)
		{
			Row.Add(IsInPlan(Line, Column) ? Sheet[Line][Column].Plan : FPlanCell());
		}
	}
	return true;
}

bool URoomLayout::ReadTextPlan(const FString& Text, TArray<TArray<FPlanCell>>& OutRows, FString& Error)
{
	TArray<FString> Lines;
	Text.ParseIntoArrayLines(Lines, false);
	for (FString& Line : Lines)
	{
		Line.TrimEndInline();
	}
	// Blank lines above and below the plan are not part of it.
	while (Lines.Num() > 0 && Lines[0].IsEmpty())
	{
		Lines.RemoveAt(0);
	}
	while (Lines.Num() > 0 && Lines.Last().IsEmpty())
	{
		Lines.Pop();
	}

	int32 Longest = 0;
	for (const FString& Line : Lines)
	{
		Longest = FMath::Max(Longest, Line.Len());
	}
	if (Lines.Num() == 0 || Longest == 0)
	{
		Error = TEXT("The floor plan is empty.");
		return false;
	}

	OutRows.Reset();
	for (int32 LineIndex = 0; LineIndex < Lines.Num(); ++LineIndex)
	{
		const FString& Line = Lines[LineIndex];
		TArray<FPlanCell>& Row = OutRows.AddDefaulted_GetRef();
		Row.SetNum(Longest);
		for (int32 Index = 0; Index < Line.Len(); ++Index)
		{
			if (Line[Index] != TEXT(' ') && !ParsePlanCell(FString::Chr(Line[Index]), Row[Index]))
			{
				Error = FString::Printf(TEXT("Line %d, character %d: '%c' is not a floor plan character. Use # for walls, . for floor, : for corridor, D for a doorway, W for a window, S for the start and X for the end."),
					LineIndex + 1, Index + 1, Line[Index]);
				return false;
			}
		}
	}
	return true;
}

bool URoomLayout::LooksLikeFloorPlan(const FString& Text)
{
	// Deliberately forgiving: a plan with a typing mistake in it is still a floor plan, and should be
	// reported as one with a mistake rather than passed off as some other kind of file.
	int32 Symbols = 0;
	int32 Others = 0;
	bool bAnyFloor = false;
	const auto Count = [&](const FString& Written)
	{
		FPlanCell Cell;
		if (ParsePlanCell(Written, Cell))
		{
			++Symbols;
			bAnyFloor |= IsWalkableKind((uint8)Cell.Kind);
		}
		else
		{
			++Others;
		}
	};

	TCHAR Delimiter = TEXT(',');
	const bool bSpreadsheet = IsSpreadsheetText(Text, Delimiter);
	TArray<FString> Lines;
	Text.ParseIntoArrayLines(Lines, true);
	for (const FString& Line : Lines)
	{
		if (IsFloorMarkerLine(Line))
		{
			continue;
		}
		if (bSpreadsheet)
		{
			TArray<FString> Cells;
			Line.ParseIntoArray(Cells, *FString::Chr(Delimiter), true);
			for (const FString& Cell : Cells)
			{
				if (!Cell.TrimStartAndEnd().IsEmpty())
				{
					Count(Cell);
				}
			}
		}
		else
		{
			for (const TCHAR Character : Line)
			{
				if (!FChar::IsWhitespace(Character))
				{
					Count(FString::Chr(Character));
				}
			}
		}
	}
	// Mostly symbols, enough of them to be a room, and some floor.
	return bAnyFloor && Symbols >= 9 && Symbols >= Others * 2;
}

bool URoomLayout::FromFloorPlanText(const FString& Text, FString& Error)
{
	Error.Reset();

	// Read and check everything before changing anything, so a bad plan leaves the old layout alone.
	TCHAR Delimiter;
	const bool bSpreadsheet = IsSpreadsheetText(Text, Delimiter);

	// A line that says FLOOR ends one floor and starts the next one up.
	TArray<FString> Lines;
	Text.ParseIntoArrayLines(Lines, false);
	TArray<FString> Sections;
	TArray<int32> FirstLines;
	Sections.AddDefaulted();
	FirstLines.Add(0);
	for (int32 Index = 0; Index < Lines.Num(); ++Index)
	{
		if (IsFloorMarkerLine(Lines[Index]))
		{
			Sections.AddDefaulted();
			FirstLines.Add(Index + 1);
		}
		else
		{
			Sections.Last() += Lines[Index];
			Sections.Last().AppendChar(TEXT('\n'));
		}
	}
	const auto IsBlank = [](const FString& Section)
	{
		for (const TCHAR Character : Section)
		{
			if (!FChar::IsWhitespace(Character) && Character != TEXT(',') && Character != TEXT(';') && Character != TEXT('"'))
			{
				return false;
			}
		}
		return true;
	};
	// FLOOR above the first floor is allowed, and so is one left at the very bottom of the sheet.
	if (Sections.Num() > 1 && IsBlank(Sections[0]))
	{
		Sections.RemoveAt(0);
		FirstLines.RemoveAt(0);
	}
	if (Sections.Num() > 1 && IsBlank(Sections.Last()))
	{
		Sections.Pop();
		FirstLines.Pop();
	}
	const int32 NumFloors = Sections.Num();
	const auto Named = [NumFloors](int32 Floor, const FString& Message)
	{
		return NumFloors > 1 ? FString::Printf(TEXT("Floor %d: %s"), Floor + 1, *Message) : Message;
	};

	TArray<TArray<TArray<FPlanCell>>> Floors;
	Floors.SetNum(NumFloors);
	TArray<FIntRect> Ranges;
	Ranges.SetNum(NumFloors);
	for (int32 Floor = 0; Floor < NumFloors; ++Floor)
	{
		if (NumFloors > 1 && IsBlank(Sections[Floor]))
		{
			Error = FString::Printf(TEXT("Floor %d is empty: there is nothing drawn between two FLOOR rows."), Floor + 1);
			return false;
		}
		FString Problem;
		if (!(bSpreadsheet ? ReadCsvPlan(Sections[Floor], Floors[Floor], Problem, FirstLines[Floor], nullptr, &Ranges[Floor]) : ReadTextPlan(Sections[Floor], Floors[Floor], Problem)))
		{
			Error = Named(Floor, Problem);
			return false;
		}
	}
	FIntRect WholeRange;
	if (bSpreadsheet && NumFloors > 1)
	{
		// Read the floors again over the same lines and columns, so that a cell is the same place on every floor:
		// column A is column A, and the first row under FLOOR is the first row of the sheet.
		FIntRect& Whole = WholeRange;
		Whole = Ranges[0];
		for (const FIntRect& Range : Ranges)
		{
			Whole.Min = FIntPoint(FMath::Min(Whole.Min.X, Range.Min.X), FMath::Min(Whole.Min.Y, Range.Min.Y));
			Whole.Max = FIntPoint(FMath::Max(Whole.Max.X, Range.Max.X), FMath::Max(Whole.Max.Y, Range.Max.Y));
		}
		for (int32 Floor = 0; Floor < NumFloors; ++Floor)
		{
			FString Problem;
			ReadCsvPlan(Sections[Floor], Floors[Floor], Problem, FirstLines[Floor], &Whole);
		}
	}

	// Every floor is the same size, so they stack.
	int32 NewWidth = 0;
	int32 NewHeight = 0;
	for (const TArray<TArray<FPlanCell>>& Rows : Floors)
	{
		NewWidth = FMath::Max(NewWidth, Rows.Num());
		NewHeight = FMath::Max(NewHeight, Rows.Num() > 0 ? Rows[0].Num() : 0);
	}
	if (NewWidth > MaxLayoutSize || NewHeight > MaxLayoutSize)
	{
		Error = FString::Printf(TEXT("The floor plan is too big. The limit is %d by %d."), MaxLayoutSize, MaxLayoutSize);
		return false;
	}

	for (TArray<TArray<FPlanCell>>& Rows : Floors)
	{
		Rows.SetNum(NewWidth);
		for (TArray<FPlanCell>& Row : Rows)
		{
			Row.SetNum(NewHeight);
		}
	}
	// Where each floor's top left cell is on the sheet, so problems can name the cell.
	TArray<FIntPoint> Origins;
	for (int32 Floor = 0; Floor < NumFloors; ++Floor)
	{
		const FIntPoint Corner = (bSpreadsheet && NumFloors > 1) ? WholeRange.Min : Ranges[Floor].Min;
		Origins.Add(bSpreadsheet ? FIntPoint(FirstLines[Floor] + Corner.X, Corner.Y) : FIntPoint(-1, -1));
	}

	// Stairs open the floor above them, whatever was drawn there. On the top floor they have nowhere to go.
	TArray<FString> Warnings;
	for (int32 Line = 0; Line < NewWidth; ++Line)
	{
		for (int32 Column = 0; Column < NewHeight; ++Column)
		{
			FPlanCell& Top = Floors[NumFloors - 1][Line][Column];
			if (IsStairs(Top.Kind))
			{
				Top.Kind = ERoomTile::Room;
				if (Warnings.Num() == 0)
				{
					const FString Where = bSpreadsheet ? FString::Printf(TEXT(" (cell %s)"), *CellName(Origins.Last().X + Line, Origins.Last().Y + Column)) : FString();
					Warnings.Add(NumFloors > 1
						? FString::Printf(TEXT("There are stairs on the top floor%s, with no floor above for them to reach. They were left as plain floor."), *Where)
						: FString::Printf(TEXT("There are stairs%s but only one floor. Add a row that says FLOOR and draw the next floor under it. They were left as plain floor."), *Where));
				}
			}
			for (int32 Floor = 0; Floor + 1 < NumFloors; ++Floor)
			{
				if (IsStairs(Floors[Floor][Line][Column].Kind))
				{
					FPlanCell Open;
					Open.Kind = ERoomTile::Hole;
					Floors[Floor + 1][Line][Column] = Open;
				}
			}
		}
	}

	int32 NumStarts = 0;
	int32 NumEnds = 0;
	for (int32 Floor = 0; Floor < NumFloors; ++Floor)
	{
		TArray<TArray<FPlanCell>>& Rows = Floors[Floor];
		bool bAnyFloor = false;
		for (TArray<FPlanCell>& Row : Rows)
		{
			for (FPlanCell& Cell : Row)
			{
				if (Floor == 0 && Cell.Kind == ERoomTile::Hole)
				{
					Cell.Kind = ERoomTile::Room;   // There is nothing under the ground floor to drop to.
				}
				NumStarts += Cell.bStart ? 1 : 0;
				NumEnds += Cell.bEnd ? 1 : 0;
				bAnyFloor |= IsWalkableKind((uint8)Cell.Kind);
			}
		}
		if (!bAnyFloor)
		{
			Error = Named(Floor, TEXT("The floor plan has no floor. Use . for floor tiles."));
			return false;
		}
	}
	if (NumStarts > 1 || NumEnds > 1)
	{
		Error = FString::Printf(TEXT("There is more than one %s in the floor plan. Only one is allowed%s."), NumStarts > 1 ? TEXT("S (start)") : TEXT("X (end)"),
			NumFloors > 1 ? TEXT(", counting every floor") : TEXT(""));
		return false;
	}

	bUpperFloor = false;
	Initialize(NewWidth, NewHeight);
	PlanOrigin = Origins[0];
	ApplyPlanRows(Floors[0]);
	for (int32 Floor = 1; Floor < NumFloors; ++Floor)
	{
		URoomLayout* Upper = NewObject<URoomLayout>(this);
		Upper->bUpperFloor = true;
		Upper->Initialize(NewWidth, NewHeight);
		Upper->PlanOrigin = Origins[Floor];
		Upper->ApplyPlanRows(Floors[Floor]);
		UpperFloors.Add(Upper);
		// A start or an end drawn upstairs replaces the one the ground floor chose for itself.
		if (Upper->IsWalkable(Upper->StartTile))
		{
			StartTile = Upper->StartTile;
			StartFloor = Floor;
		}
		if (Upper->IsWalkable(Upper->EndTile))
		{
			EndTile = Upper->EndTile;
			EndFloor = Floor;
		}
	}

	// Stairs need floor to step on at the bottom and floor to step off onto at the top.
	for (int32 Floor = 0; Floor + 1 < NumFloors; ++Floor)
	{
		const URoomLayout* Plan = GetFloor(Floor);
		const URoomLayout* Above = GetFloor(Floor + 1);
		for (const FRoomStairs& Flight : Plan->GetStairs())
		{
			const FString Cell = Plan->GetCellName(Flight.Foot);
			const FString Where = FString::Printf(TEXT("The stairs on floor %d%s"), Floor + 1, Cell.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(" starting at cell %s"), *Cell));
			if (!Above->IsWalkable(Flight.Landing()))
			{
				Warnings.Add(FString::Printf(TEXT("%s have no floor to step off onto at the top. Floor %d needs floor in the cell just past the last arrow."), *Where, Floor + 2));
			}
			const FIntPoint Before = Flight.Foot - Flight.Direction;
			if (!Plan->IsWalkable(Before) || IsStairs(Plan->GetTile(Before)))
			{
				Warnings.Add(FString::Printf(TEXT("%s have no floor to step on from at the bottom. Put floor in the cell just before the first arrow."), *Where));
			}
		}
	}
	PlanWarnings = Warnings;
	++Revision;
	return true;
}

void URoomLayout::ApplyPlanRows(const TArray<TArray<FPlanCell>>& Rows)
{
	const int32 NewWidth = Width;
	const int32 NewHeight = Height;
	TArray<FIntPoint> MarkerTiles;
	for (int32 Line = 0; Line < NewWidth; ++Line)
	{
		const int32 X = NewWidth - 1 - Line;   // The top line is furthest along +X.
		for (int32 Y = 0; Y < NewHeight; ++Y)
		{
			const FPlanCell& Cell = Rows[Line][Y];
			Tiles[TileIndex(X, Y)] = (uint8)Cell.Kind;
			if (Cell.bStart)
			{
				StartTile = FIntPoint(X, Y);
			}
			if (Cell.bEnd)
			{
				EndTile = FIntPoint(X, Y);
			}
			if (Cell.bStart || Cell.bEnd || Cell.PickupNumber > 0 || Cell.EnemyNumber > 0 || Cell.TeleportNumber > 0)
			{
				MarkerTiles.Add(FIntPoint(X, Y));
			}
		}
	}

	// S, X, P and E were read as room floor. One standing in a corridor should be corridor floor instead.
	for (const FIntPoint& Marker : MarkerTiles)
	{
		bool bTouchesCorridor = false;
		bool bTouchesRoom = false;
		for (const FIntPoint& Step : SideSteps)
		{
			const FIntPoint Next = Marker + Step;
			const ERoomTile Kind = GetTile(Next);
			bTouchesCorridor |= Kind == ERoomTile::Corridor;
			bTouchesRoom |= Kind == ERoomTile::Room && !MarkerTiles.Contains(Next);
		}
		if (bTouchesCorridor && !bTouchesRoom)
		{
			Tiles[TileIndex(Marker.X, Marker.Y)] = (uint8)ERoomTile::Corridor;
		}
	}

	for (int32 Line = 0; Line < NewWidth; ++Line)
	{
		for (int32 Y = 0; Y < NewHeight; ++Y)
		{
			const FPlanCell& Cell = Rows[Line][Y];
			const FIntPoint Tile(NewWidth - 1 - Line, Y);
			if (Cell.PickupNumber > 0)
			{
				AddSpawnPoint(ERoomSpawnKind::Pickup, Cell.PickupNumber, Tile);
			}
			if (Cell.EnemyNumber > 0)
			{
				AddSpawnPoint(ERoomSpawnKind::Enemy, Cell.EnemyNumber, Tile);
			}
			if (Cell.TeleportNumber > 0)
			{
				AddSpawnPoint(ERoomSpawnKind::Teleport, Cell.TeleportNumber, Tile);
			}
		}
	}

	FinishLayout();
}

FString URoomLayout::ToFloorPlanText() const
{
	FString Text;
	Text.Reserve((Height + 1) * Width);
	for (int32 X = Width - 1; X >= 0; --X)
	{
		for (int32 Y = 0; Y < Height; ++Y)
		{
			TCHAR Character = TEXT('#');
			switch ((ERoomTile)Tiles[TileIndex(X, Y)])
			{
			case ERoomTile::Room:     Character = TEXT('.'); break;
			case ERoomTile::Corridor: Character = TEXT(':'); break;
			case ERoomTile::Door:     Character = TEXT('D'); break;
			case ERoomTile::Window:   Character = TEXT('W'); break;
			case ERoomTile::Hole:     Character = TEXT('O'); break;
			case ERoomTile::StairsPlusX:  Character = TEXT('^'); break;
			case ERoomTile::StairsMinusX: Character = TEXT('v'); break;
			case ERoomTile::StairsPlusY:  Character = TEXT('>'); break;
			case ERoomTile::StairsMinusY: Character = TEXT('<'); break;
			default: break;
			}
			if (FIntPoint(X, Y) == StartTile && (bUpperFloor || StartFloor == 0))
			{
				Character = TEXT('S');
			}
			else if (FIntPoint(X, Y) == EndTile && (bUpperFloor || EndFloor == 0))
			{
				Character = TEXT('X');
			}
			Text.AppendChar(Character);
		}
		Text.AppendChar(TEXT('\n'));
	}
	for (const URoomLayout* Upper : UpperFloors)
	{
		Text += TEXT("FLOOR\n") + Upper->ToFloorPlanText();
	}
	return Text;
}

FString URoomLayout::ToFloorPlanCsv() const
{
	const FIntPoint None(-1, -1);
	FString Text;
	for (int32 Floor = 0; Floor < GetNumFloors(); ++Floor)
	{
		if (Floor > 0)
		{
			Text += FString::Printf(TEXT("FLOOR %d\n"), Floor + 1);
		}
		Text += GetFloor(Floor)->FloorToCsv(StartFloor == Floor ? StartTile : None, EndFloor == Floor ? EndTile : None);
	}
	return Text;
}

FString URoomLayout::FloorToCsv(FIntPoint Start, FIntPoint End) const
{
	TMap<FIntPoint, FString> Markers;
	// A pickup, enemy or teleporter on the end tile is kept: the end is only a guess unless it was drawn.
	Markers.Add(End, TEXT("X"));
	for (const FRoomSpawnPoint& Point : SpawnPoints)
	{
		Markers.Add(Point.Tile, FString::Printf(TEXT("%s%d"), Point.Kind == ERoomSpawnKind::Pickup ? TEXT("P") : Point.Kind == ERoomSpawnKind::Enemy ? TEXT("E") : TEXT("T"), Point.Number));
	}
	Markers.Add(Start, TEXT("S"));

	FString Text;
	for (int32 X = Width - 1; X >= 0; --X)
	{
		for (int32 Y = 0; Y < Height; ++Y)
		{
			if (Y > 0)
			{
				Text.AppendChar(TEXT(','));
			}
			const FIntPoint Tile(X, Y);
			if (const FString* Marker = Markers.Find(Tile))
			{
				Text += *Marker;
				continue;
			}
			switch ((ERoomTile)Tiles[TileIndex(X, Y)])
			{
			case ERoomTile::Room:     Text.AppendChar(TEXT('.')); break;
			case ERoomTile::Corridor: Text.AppendChar(TEXT(':')); break;
			case ERoomTile::Door:     Text.AppendChar(TEXT('D')); break;
			case ERoomTile::Window:   Text.AppendChar(TEXT('W')); break;
			case ERoomTile::Hole:     Text.AppendChar(TEXT('O')); break;
			case ERoomTile::StairsPlusX:  Text.AppendChar(TEXT('^')); break;
			case ERoomTile::StairsMinusX: Text.AppendChar(TEXT('v')); break;
			case ERoomTile::StairsPlusY:  Text.AppendChar(TEXT('>')); break;
			case ERoomTile::StairsMinusY: Text.AppendChar(TEXT('<')); break;
			default:
				// Only the walls are written, which leaves the sheet easy to read.
				if (IsWall(Tile))
				{
					Text.AppendChar(TEXT('#'));
				}
				break;
			}
		}
		Text.AppendChar(TEXT('\n'));
	}
	return Text;
}

// ---------------------------------------------------------------- Geometry

FVector URoomLayout::TileToLocalLocation(FIntPoint Tile, float TileSize)
{
	return FVector(Tile.X * TileSize, Tile.Y * TileSize, 0.f);
}

FIntPoint URoomLayout::LocalLocationToTile(FVector LocalLocation, float TileSize)
{
	if (TileSize <= 0.f)
	{
		return FIntPoint::ZeroValue;
	}
	return FIntPoint(FMath::RoundToInt32(LocalLocation.X / TileSize), FMath::RoundToInt32(LocalLocation.Y / TileSize));
}

FVector URoomLayout::RectToLocalLocation(const FRoomRect& Rect, float TileSize)
{
	return FVector((Rect.Min.X + (Rect.Size.X - 1) * 0.5) * TileSize, (Rect.Min.Y + (Rect.Size.Y - 1) * 0.5) * TileSize, 0.0);
}

FVector URoomLayout::DoorwayToLocalLocation(const FRoomDoorway& Doorway, float TileSize)
{
	FRoomRect Rect;
	Rect.Min = Doorway.Tile;
	Rect.Size = Doorway.bPassageAlongX ? FIntPoint(Doorway.Depth, Doorway.Width) : FIntPoint(Doorway.Width, Doorway.Depth);
	return RectToLocalLocation(Rect, TileSize);
}

float URoomLayout::GetDoorwayYaw(const FRoomDoorway& Doorway)
{
	// Point out of the room. A doorway between two rooms, or two corridors, points the positive way.
	const bool bPointBack = Doorway.RoomAfter != INDEX_NONE && Doorway.RoomBefore == INDEX_NONE;
	if (Doorway.bPassageAlongX)
	{
		return bPointBack ? 180.f : 0.f;
	}
	return bPointBack ? -90.f : 90.f;
}

TArray<FRoomRect> URoomLayout::MergeIntoRects(TFunctionRef<bool(FIntPoint)> Wanted) const
{
	TArray<FRoomRect> Rects;
	// Rectangles that reached the previous row, keyed by where they start and end along Y.
	TMap<FIntPoint, int32> Growing;
	TMap<FIntPoint, int32> GrowingNext;

	for (int32 X = 0; X < Width; ++X)
	{
		GrowingNext.Reset();
		int32 RunStart = INDEX_NONE;
		for (int32 Y = 0; Y <= Height; ++Y)
		{
			const bool bWanted = Y < Height && Wanted(FIntPoint(X, Y));
			if (bWanted && RunStart == INDEX_NONE)
			{
				RunStart = Y;
			}
			else if (!bWanted && RunStart != INDEX_NONE)
			{
				const FIntPoint Key(RunStart, Y - 1);
				if (const int32* Existing = Growing.Find(Key))
				{
					// The same run as the row before: make that rectangle one row longer.
					++Rects[*Existing].Size.X;
					GrowingNext.Add(Key, *Existing);
				}
				else
				{
					FRoomRect Rect;
					Rect.Min = FIntPoint(X, RunStart);
					Rect.Size = FIntPoint(1, Y - RunStart);
					GrowingNext.Add(Key, Rects.Add(Rect));
				}
				RunStart = INDEX_NONE;
			}
		}
		Swap(Growing, GrowingNext);
	}
	return Rects;
}

TArray<FRoomRect> URoomLayout::GetFloorRects() const
{
	return MergeIntoRects([this](FIntPoint Tile) { return IsWalkable(Tile); });
}

TArray<FRoomRect> URoomLayout::GetWallRects() const
{
	return MergeIntoRects([this](FIntPoint Tile) { return IsWall(Tile); });
}

bool URoomLayout::IsWallLine(FIntPoint Tile) const
{
	const ERoomTile Kind = GetTile(Tile);
	return Kind == ERoomTile::Door || Kind == ERoomTile::Window || IsWall(Tile);
}

FVector URoomLayout::GetOpeningLocalSize(const FRoomDoorway& Doorway, float TileSize, float WallThickness)
{
	const float Thickness = FMath::Clamp(WallThickness, 0.f, TileSize);
	const float Through = (FMath::Max(Doorway.Depth, 1) - 1) * TileSize + Thickness;
	const float Across = FMath::Max(Doorway.Width, 1) * TileSize;
	return Doorway.bPassageAlongX ? FVector(Through, Across, 0.0) : FVector(Across, Through, 0.0);
}

TArray<FBox2D> URoomLayout::GetThinWallBoxes(float Thickness) const
{
	Thickness = FMath::Clamp(Thickness, 0.01f, 1.f);
	const float Margin = (1.f - Thickness) * 0.5f;

	// Each tile is cut into 3 x 3 pieces: a middle the thickness of the wall, an arm towards each side
	// and four corners. The middle of a wall tile is always solid. An arm is solid if the wall carries on
	// that way. A corner is solid only inside a block of wall, so thick walls come out solid, not hollow.
	const int32 SubWidth = Width * 3;
	const int32 SubHeight = Height * 3;
	TArray<bool> Solid;
	Solid.Init(false, SubWidth * SubHeight);
	for (int32 X = 0; X < Width; ++X)
	{
		for (int32 Y = 0; Y < Height; ++Y)
		{
			const FIntPoint Tile(X, Y);
			if (!IsWall(Tile))
			{
				continue;
			}
			for (int32 I = 0; I < 3; ++I)
			{
				for (int32 J = 0; J < 3; ++J)
				{
					const FIntPoint Step(I - 1, J - 1);
					bool bSolid = true;
					if (Step.X != 0)
					{
						bSolid &= IsWallLine(Tile + FIntPoint(Step.X, 0));
					}
					if (Step.Y != 0)
					{
						bSolid &= IsWallLine(Tile + FIntPoint(0, Step.Y));
					}
					if (Step.X != 0 && Step.Y != 0)
					{
						bSolid &= IsWallLine(Tile + Step);
					}
					Solid[(X * 3 + I) * SubHeight + (Y * 3 + J)] = bSolid;
				}
			}
		}
	}

	// Where piece number Index starts, in tile units.
	const auto Edge = [Margin](int32 Index)
	{
		const int32 Part = Index % 3;
		return (Index / 3) - 0.5f + (Part == 0 ? 0.f : Part == 1 ? Margin : 1.f - Margin);
	};

	// Join the pieces into long boxes, the same way whole tiles are joined.
	TArray<FBox2D> Boxes;
	TMap<FIntPoint, int32> Growing;
	TMap<FIntPoint, int32> GrowingNext;
	for (int32 X = 0; X < SubWidth; ++X)
	{
		GrowingNext.Reset();
		int32 RunStart = INDEX_NONE;
		for (int32 Y = 0; Y <= SubHeight; ++Y)
		{
			const bool bWanted = Y < SubHeight && Solid[X * SubHeight + Y];
			if (bWanted && RunStart == INDEX_NONE)
			{
				RunStart = Y;
			}
			else if (!bWanted && RunStart != INDEX_NONE)
			{
				const FIntPoint Key(RunStart, Y);
				if (const int32* Existing = Growing.Find(Key))
				{
					Boxes[*Existing].Max.X = Edge(X + 1);
					GrowingNext.Add(Key, *Existing);
				}
				else
				{
					GrowingNext.Add(Key, Boxes.Add(FBox2D(FVector2D(Edge(X), Edge(RunStart)), FVector2D(Edge(X + 1), Edge(Y)))));
				}
				RunStart = INDEX_NONE;
			}
		}
		Swap(Growing, GrowingNext);
	}
	return Boxes;
}

TArray<FRoomRect> URoomLayout::GetRoofRects() const
{
	return MergeIntoRects([this](FIntPoint Tile) { return IsWalkable(Tile) || IsWall(Tile) || GetTile(Tile) == ERoomTile::Window || GetTile(Tile) == ERoomTile::Hole; });
}

TArray<FRoomRect> URoomLayout::GetSlabRects() const
{
	return MergeIntoRects([this](FIntPoint Tile) { return IsWalkable(Tile) || IsWall(Tile) || GetTile(Tile) == ERoomTile::Window; });
}

TArray<FRoomRect> URoomLayout::GetOpenRoofRects(const URoomLayout* Above) const
{
	return MergeIntoRects([this, Above](FIntPoint Tile)
	{
		const ERoomTile Kind = GetTile(Tile);
		const bool bNeedsRoof = IsWalkable(Tile) || IsWall(Tile) || Kind == ERoomTile::Window || Kind == ERoomTile::Hole;
		// Solid and not a wall means the floor above has nothing here at all.
		return bNeedsRoof && (!Above || (Above->GetTile(Tile) == ERoomTile::Solid && !Above->IsWall(Tile)));
	});
}

TArray<FIntPoint> URoomLayout::GetLightTiles(int32 Spacing) const
{
	Spacing = FMath::Max(Spacing, 1);
	TArray<FIntPoint> Result;
	for (const FRoomArea& Room : Rooms)
	{
		Result.Add(Room.Centre);
	}

	// Along the corridors: take a tile whenever there is no corridor light near it yet.
	const int32 FirstCorridorLight = Result.Num();
	for (int32 Y = 0; Y < Height; ++Y)
	{
		for (int32 X = 0; X < Width; ++X)
		{
			if (Tiles[TileIndex(X, Y)] != (uint8)ERoomTile::Corridor)
			{
				continue;
			}
			bool bLit = false;
			for (int32 Index = FirstCorridorLight; Index < Result.Num() && !bLit; ++Index)
			{
				bLit = FMath::Abs(Result[Index].X - X) < Spacing && FMath::Abs(Result[Index].Y - Y) < Spacing;
			}
			if (!bLit)
			{
				Result.Add(FIntPoint(X, Y));
			}
		}
	}
	return Result;
}
