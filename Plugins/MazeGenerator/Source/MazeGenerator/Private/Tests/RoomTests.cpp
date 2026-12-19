/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Engine/TargetPoint.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "GameFramework/DefaultPawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Character.h"
#include "Rooms/RoomLayout.h"
#include "Rooms/RoomLayoutGenerator.h"
#include "Rooms/RoomLevelActor.h"
#include "LockAndKey/MazePickup.h"
#include "LockAndKey/MazeKey.h"
#include "Enemies/MazeEnemy.h"
#include "Rooms/RoomFloorPlan.h"
#include "Rooms/RoomTeleporter.h"
#include "Level/LevelMarker.h"
#include "Level/LevelSetup.h"
#include "Map/MazeMapData.h"
#include "MazeCombatTestTypes.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	const EAutomationTestFlags RoomTestFlags = EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter;

	URoomLayout* MakeLayout(const FRoomGenerationSettings& Settings, int32 Seed, bool* bOutOk = nullptr)
	{
		URoomLayout* Layout = URoomLayout::CreateRoomLayout(nullptr, 1, 1);
		const bool bOk = URoomLayoutGenerator::GenerateRoomLayout(Layout, URoomLayoutGenerator_Scatter::StaticClass(), Settings, Seed);
		if (bOutOk)
		{
			*bOutOk = bOk;
		}
		return Layout;
	}

	UInstancedStaticMeshComponent* FindInstances(const AActor* Actor, const TCHAR* Name)
	{
		TArray<UInstancedStaticMeshComponent*> Parts;
		Actor->GetComponents<UInstancedStaticMeshComponent>(Parts);
		for (UInstancedStaticMeshComponent* Part : Parts)
		{
			if (Part->GetName() == Name)
			{
				return Part;
			}
		}
		return nullptr;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRoomGenerateTest, "Maze.Rooms.Generate", RoomTestFlags)
bool FRoomGenerateTest::RunTest(const FString& Parameters)
{
	const int32 RoomCounts[] = { 1, 2, 6, 20, 45 };
	for (const int32 NumRooms : RoomCounts)
	{
		for (int32 CorridorWidth = 1; CorridorWidth <= 3; ++CorridorWidth)
		{
			for (int32 Seed = 1; Seed <= 4; ++Seed)
			{
				FRoomGenerationSettings Settings;
				Settings.NumberOfRooms = NumRooms;
				Settings.CorridorWidth = CorridorWidth;
				Settings.DoorWidth = FMath::Min(Seed, CorridorWidth);
				Settings.ExtraConnections = Seed - 1;
				const FString What = FString::Printf(TEXT("%d rooms, corridor %d, seed %d"), NumRooms, CorridorWidth, Seed);

				bool bOk = false;
				const URoomLayout* Layout = MakeLayout(Settings, Seed, &bOk);
				TestTrue(What + TEXT(": generated"), bOk);
				TestEqual(What + TEXT(": number of rooms"), Layout->GetNumRooms(), NumRooms);
				TestTrue(What + TEXT(": everything can be reached"), Layout->IsFullyConnected());

				// Rooms are the right size, do not overlap, and have their walls and a corridor's width between them.
				bool bSizesOk = true;
				bool bApart = true;
				bool bFloorOk = true;
				const TArray<FRoomArea>& Rooms = Layout->GetRooms();
				for (int32 A = 0; A < Rooms.Num(); ++A)
				{
					const FRoomArea& Room = Rooms[A];
					bSizesOk &= Room.Size.X >= Settings.MinRoomSize.X && Room.Size.Y >= Settings.MinRoomSize.Y
						&& Room.Size.X <= Settings.MaxRoomSize.X && Room.Size.Y <= Settings.MaxRoomSize.Y;
					for (int32 Y = Room.Min.Y; Y <= Room.Max().Y; ++Y)
					{
						for (int32 X = Room.Min.X; X <= Room.Max().X; ++X)
						{
							bFloorOk &= Layout->GetTile(FIntPoint(X, Y)) == ERoomTile::Room && Layout->GetRoomAtTile(FIntPoint(X, Y)) == A;
						}
					}
					for (int32 B = A + 1; B < Rooms.Num(); ++B)
					{
						const int32 GapX = FMath::Max(Rooms[B].Min.X - Room.Max().X, Room.Min.X - Rooms[B].Max().X) - 1;
						const int32 GapY = FMath::Max(Rooms[B].Min.Y - Room.Max().Y, Room.Min.Y - Rooms[B].Max().Y) - 1;
						bApart &= FMath::Max(GapX, GapY) >= CorridorWidth + 2;
					}
				}
				TestTrue(What + TEXT(": room sizes are within the limits"), bSizesOk);
				TestTrue(What + TEXT(": rooms are filled with room floor"), bFloorOk);
				TestTrue(What + TEXT(": rooms are kept apart"), bApart);

				// Every room is walled in: the only walkable tiles round its edge are doorways.
				bool bWalledIn = true;
				for (const FRoomArea& Room : Rooms)
				{
					for (int32 Y = Room.Min.Y - 1; Y <= Room.Max().Y + 1; ++Y)
					{
						for (int32 X = Room.Min.X - 1; X <= Room.Max().X + 1; ++X)
						{
							const bool bOnEdge = X < Room.Min.X || X > Room.Max().X || Y < Room.Min.Y || Y > Room.Max().Y;
							const ERoomTile Kind = Layout->GetTile(FIntPoint(X, Y));
							bWalledIn &= !bOnEdge || Kind == ERoomTile::Solid || Kind == ERoomTile::Door;
						}
					}
				}
				TestTrue(What + TEXT(": rooms are only open at doorways"), bWalledIn);

				// Doorways are the width asked for, one wall thick, and each leads out of a room.
				bool bDoorsOk = true;
				TSet<int32> RoomsWithDoors;
				for (const FRoomDoorway& Doorway : Layout->GetDoorways())
				{
					bDoorsOk &= Doorway.Width == Settings.DoorWidth && Doorway.Depth == 1;
					bDoorsOk &= (Doorway.RoomBefore != INDEX_NONE) != (Doorway.RoomAfter != INDEX_NONE);
					RoomsWithDoors.Add(Doorway.RoomBefore != INDEX_NONE ? Doorway.RoomBefore : Doorway.RoomAfter);
				}
				TestTrue(What + TEXT(": doorways are the right size and each belongs to one room"), bDoorsOk);
				TestEqual(What + TEXT(": every room has a doorway"), RoomsWithDoors.Num(), NumRooms > 1 ? NumRooms : 0);

				// Start and end are on room floor, and there is a route between them.
				TestTrue(What + TEXT(": start is in the first room"), Layout->GetRoomAtTile(Layout->StartTile) == 0);
				TestTrue(What + TEXT(": end is in a room"), Layout->GetRoomAtTile(Layout->EndTile) != INDEX_NONE);
				const TArray<FIntPoint> Path = Layout->FindPath(Layout->StartTile, Layout->EndTile);
				TestTrue(What + TEXT(": start to end has a route"), Path.Num() > 0 && Path[0] == Layout->StartTile && Path.Last() == Layout->EndTile);
				if (NumRooms > 1)
				{
					TestTrue(What + TEXT(": the end is in a different room from the start"), Layout->GetRoomAtTile(Layout->EndTile) != 0);
				}

				// The layout is trimmed to a one tile border.
				bool bBorderSolid = true;
				for (int32 X = 0; X < Layout->GetWidth(); ++X)
				{
					bBorderSolid &= !Layout->IsWalkable(FIntPoint(X, 0)) && !Layout->IsWalkable(FIntPoint(X, Layout->GetHeight() - 1));
				}
				for (int32 Y = 0; Y < Layout->GetHeight(); ++Y)
				{
					bBorderSolid &= !Layout->IsWalkable(FIntPoint(0, Y)) && !Layout->IsWalkable(FIntPoint(Layout->GetWidth() - 1, Y));
				}
				TestTrue(What + TEXT(": the outside edge is solid"), bBorderSolid);

				// The pieces the geometry is built from cover exactly the right tiles, with no overlaps.
				int32 FloorArea = 0;
				for (const FRoomRect& Rect : Layout->GetFloorRects())
				{
					FloorArea += Rect.Size.X * Rect.Size.Y;
				}
				TestEqual(What + TEXT(": floor pieces cover every walkable tile once"), FloorArea, Layout->GetNumWalkableTiles());
			}
		}
	}

	// Extra connections add doorways.
	FRoomGenerationSettings Settings;
	Settings.NumberOfRooms = 8;
	const int32 TreeDoors = MakeLayout(Settings, 7)->GetDoorways().Num();
	Settings.ExtraConnections = 4;
	const int32 LoopDoors = MakeLayout(Settings, 7)->GetDoorways().Num();
	TestTrue(TEXT("extra connections add doorways"), LoopDoors > TreeDoors);

	// The smallest room is honoured when it is the only size allowed.
	Settings = FRoomGenerationSettings();
	Settings.MinRoomSize = FIntPoint(5, 5);
	Settings.MaxRoomSize = FIntPoint(5, 5);
	for (const FRoomArea& Room : MakeLayout(Settings, 3)->GetRooms())
	{
		TestEqual(TEXT("fixed size room"), Room.Size, FIntPoint(5, 5));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRoomSeedTest, "Maze.Rooms.SeedIsRepeatable", RoomTestFlags)
bool FRoomSeedTest::RunTest(const FString& Parameters)
{
	FRoomGenerationSettings Settings;
	Settings.NumberOfRooms = 10;
	Settings.ExtraConnections = 2;
	const FString A = MakeLayout(Settings, 1234)->ToFloorPlanText();
	const FString B = MakeLayout(Settings, 1234)->ToFloorPlanText();
	const FString C = MakeLayout(Settings, 1235)->ToFloorPlanText();
	TestEqual(TEXT("same seed, same level"), A, B);
	TestNotEqual(TEXT("different seed, different level"), A, C);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRoomFloorPlanTest, "Maze.Rooms.FloorPlan", RoomTestFlags)
bool FRoomFloorPlanTest::RunTest(const FString& Parameters)
{
	// A generated level survives being written out and read back.
	FRoomGenerationSettings Settings;
	Settings.NumberOfRooms = 7;
	Settings.ExtraConnections = 1;
	const URoomLayout* Generated = MakeLayout(Settings, 99);
	const FString Text = Generated->ToFloorPlanText();

	URoomLayout* Loaded = URoomLayout::CreateRoomLayout(nullptr, 1, 1);
	FString Error;
	TestTrue(TEXT("generated plan loads"), Loaded->FromFloorPlanText(Text, Error));
	TestEqual(TEXT("round trip gives the same text"), Loaded->ToFloorPlanText(), Text);
	TestEqual(TEXT("round trip keeps the rooms"), Loaded->GetNumRooms(), Generated->GetNumRooms());
	TestEqual(TEXT("round trip keeps the doorways"), Loaded->GetDoorways().Num(), Generated->GetDoorways().Num());
	TestEqual(TEXT("round trip keeps the start"), Loaded->StartTile, Generated->StartTile);
	TestEqual(TEXT("round trip keeps the end"), Loaded->EndTile, Generated->EndTile);
	TestEqual(TEXT("round trip keeps the size"), FIntPoint(Loaded->GetWidth(), Loaded->GetHeight()), FIntPoint(Generated->GetWidth(), Generated->GetHeight()));

	// A plan drawn by hand: two rooms sharing a wall with a doorway in it, and a third below reached through another.
	// The last two lines are indented with spaces, which count as wall.
	const FString HandDrawn =
		TEXT("\n")
		TEXT("###########\n")
		TEXT("#.....#..E#\n")
		TEXT("#.....D...#\n")
		TEXT("#.....#...#\n")
		TEXT("###dd######\n")
		TEXT("  #...#\r\n")
		TEXT("  #.S.#   \n")
		TEXT("  #####\n")
		TEXT("\n");
	URoomLayout* Plan = URoomLayout::CreateRoomLayout(nullptr, 1, 1);
	TestTrue(TEXT("hand-drawn plan loads"), Plan->FromFloorPlanText(HandDrawn, Error));
	TestEqual(TEXT("plan: lines become X"), Plan->GetWidth(), 8);
	TestEqual(TEXT("plan: characters become Y"), Plan->GetHeight(), 11);
	TestEqual(TEXT("plan: three rooms found"), Plan->GetNumRooms(), 3);
	TestTrue(TEXT("plan: everything can be reached"), Plan->IsFullyConnected());
	// The top line is X = 7, so S on the seventh line is X = 1, and it is the fifth character: Y = 4.
	TestEqual(TEXT("plan: start"), Plan->StartTile, FIntPoint(1, 4));
	TestEqual(TEXT("plan: end"), Plan->EndTile, FIntPoint(6, 9));
	TestEqual(TEXT("plan: two doorways"), Plan->GetDoorways().Num(), 2);
	for (const FRoomDoorway& Doorway : Plan->GetDoorways())
	{
		if (Doorway.Width == 2)
		{
			// The lower doorway: two tiles wide, walked through along X (up and down the page).
			TestTrue(TEXT("plan: wide doorway runs along X"), Doorway.bPassageAlongX);
			TestEqual(TEXT("plan: wide doorway tile"), Doorway.Tile, FIntPoint(3, 3));
			TestTrue(TEXT("plan: wide doorway joins two rooms"), Doorway.RoomBefore != INDEX_NONE && Doorway.RoomAfter != INDEX_NONE && Doorway.RoomBefore != Doorway.RoomAfter);
			TestEqual(TEXT("plan: wide doorway centre"), URoomLayout::DoorwayToLocalLocation(Doorway, 100.f), FVector(300.0, 350.0, 0.0));
		}
		else
		{
			TestEqual(TEXT("plan: narrow doorway width"), Doorway.Width, 1);
			TestFalse(TEXT("plan: narrow doorway runs along Y"), Doorway.bPassageAlongX);
			TestEqual(TEXT("plan: narrow doorway tile"), Doorway.Tile, FIntPoint(5, 6));
			TestEqual(TEXT("plan: narrow doorway faces +Y"), URoomLayout::GetDoorwayYaw(Doorway), 90.f);
		}
	}
	TestTrue(TEXT("plan: walls are found next to floor"), Plan->IsWall(FIntPoint(7, 0)) && Plan->IsWall(FIntPoint(4, 6)));
	TestFalse(TEXT("plan: empty space is not wall"), Plan->IsWall(FIntPoint(0, 10)));

	// Mistakes are explained, and leave the layout as it was.
	const FString Before = Plan->ToFloorPlanText();
	TestFalse(TEXT("unknown character is refused"), Plan->FromFloorPlanText(TEXT("###\n#q#\n###"), Error));
	TestTrue(TEXT("the error says where"), Error.Contains(TEXT("Line 2, character 2")));
	TestFalse(TEXT("two starts are refused"), Plan->FromFloorPlanText(TEXT("#####\n#S.S#\n#####"), Error));
	TestFalse(TEXT("no floor is refused"), Plan->FromFloorPlanText(TEXT("###\n###"), Error));
	TestFalse(TEXT("empty text is refused"), Plan->FromFloorPlanText(TEXT("  \n\n"), Error));
	TestEqual(TEXT("a refused plan changes nothing"), Plan->ToFloorPlanText(), Before);

	// A plan with a room that cannot be reached still loads, but says so.
	TestTrue(TEXT("split plan loads"), Plan->FromFloorPlanText(TEXT("#######\n#..#..#\n#######"), Error));
	TestFalse(TEXT("split plan is not fully connected"), Plan->IsFullyConnected());

	// Students can build a layout by hand too.
	URoomLayout* Manual = URoomLayout::CreateRoomLayout(nullptr, 30, 30);
	const int32 First = Manual->AddRoom(FIntPoint(4, 4), FIntPoint(5, 5), 4);
	const int32 Second = Manual->AddRoom(FIntPoint(18, 16), FIntPoint(6, 5), 4);
	TestTrue(TEXT("manual: rooms added"), First == 0 && Second == 1);
	TestEqual(TEXT("manual: overlapping room refused"), Manual->AddRoom(FIntPoint(6, 6), FIntPoint(5, 5), 4), (int32)INDEX_NONE);
	TestEqual(TEXT("manual: room too close to the edge refused"), Manual->AddRoom(FIntPoint(1, 20), FIntPoint(5, 5), 4), (int32)INDEX_NONE);
	TestTrue(TEXT("manual: rooms connect"), Manual->ConnectRooms(First, Second, 2, 1));
	Manual->FinishLayout();
	TestTrue(TEXT("manual: everything can be reached"), Manual->IsFullyConnected());
	TestEqual(TEXT("manual: two doorways"), Manual->GetDoorways().Num(), 2);
	TestTrue(TEXT("manual: connecting twice reuses the doorways"), Manual->ConnectRooms(Second, First, 2, 1));
	Manual->FinishLayout();
	TestEqual(TEXT("manual: still two doorways"), Manual->GetDoorways().Num(), 2);
	return true;
}

namespace
{
	// A plan as Excel saves it: a title, an empty row, the plan, and a legend off to the right.
	const TCHAR* const SpreadsheetPlan =
		TEXT("\"Game Level, 4 Rooms (1 cell = 1 m)\",,,,,,,,,,,,,,,,,,,,,,,,,,,,\r\n")
		TEXT(",,,,,,,,,,,,,,,,,,,,,,,,,,,,\r\n")
		TEXT("#,#,#,#,#,#,#,#,#,#,#,#,#,#,#,#,#,#,#,#,#,#,#,#,#,,,Legend,\r\n")
		TEXT("#,.,.,.,.,.,.,.,#,.,.,.,.,.,.,.,#,.,.,.,.,.,.,.,#,,,#,Wall\r\n")
		TEXT("#,.,.,.,.,.,.,.,#,.,.,.,.,.,.,.,#,.,.,.,.,.,.,.,#,,,.,Floor\r\n")
		TEXT("#,.,.,.,.,.,.,.,D,.,.,.,.,.,.,.,D,.,.,.,.,.,.,.,#,,,D,Door\r\n")
		TEXT("#,.,.,.,.,.,.,.,#,.,.,.,.,.,.,.,#,.,.,.,.,.,.,.,#,,,S,Start\r\n")
		TEXT("#,.,.,.,.,.,.,.,#,.,.,.,.,.,.,.,#,.,.,.,.,.,.,.,#,,,,\r\n")
		TEXT("#,#,#,#,D,#,#,#,#,#,#,#,#,#,#,#,#,#,#,#,D,#,#,#,#,,,Rooms,\r\n")
		TEXT(",,,#,.,#,,,#,.,.,.,.,.,.,.,.,.,.,.,.,.,.,.,#,,,Room 1: 7x5 m (top-left),\r\n")
		TEXT(",,,#,.,#,,,#,.,.,.,.,.,.,.,.,.,.,.,.,.,.,.,#,,,Room 2: 7x5 m (top-middle),\r\n")
		TEXT(",,,#,.,#,,,#,.,.,.,.,.,.,.,.,.,.,.,.,.,.,.,#,,,Room 3: 7x5 m (top-right),\r\n")
		TEXT(",,,#,S,#,,,#,.,.,.,.,.,.,.,.,.,.,.,.,.,.,.,#,,,\"Room 4: 15x4 m (bottom hall)\",\r\n")
		TEXT(",,,#,#,#,,,#,#,#,#,#,#,#,#,#,#,#,#,#,#,#,#,#,,,,\r\n")
		TEXT(",,,,,,,,,,,,,,,,,,,,,,,,,,,,\r\n");

	// A corridor with two teleporters.
	const TCHAR* const TeleportPlan =
		TEXT("#,#,#,#,#\n")
		TEXT("#,S,T,t2,#\n")
		TEXT("#,#,#,#,#\n");

	// One room with a two-tile window, two pickups, an enemy, a start and an end.
	const TCHAR* const FurnishedPlan =
		TEXT("#,#,W,W,#,#,#\n")
		TEXT("#,.,.,P1,.,E2,#\n")
		TEXT("#,S,.,.,P2,.,#\n")
		TEXT("#,.,.,X,.,.,#\n")
		TEXT("#,#,#,#,#,#,#\n");
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRoomSpreadsheetTest, "Maze.Rooms.Spreadsheet", RoomTestFlags)
bool FRoomSpreadsheetTest::RunTest(const FString& Parameters)
{
	FString Error;

	// A real spreadsheet: the title and the legend are ignored.
	URoomLayout* Plan = URoomLayout::CreateRoomLayout(nullptr, 1, 1);
	TestTrue(TEXT("spreadsheet plan loads"), Plan->FromFloorPlanText(SpreadsheetPlan, Error));
	TestEqual(TEXT("spreadsheet: rows become X"), Plan->GetWidth(), 12);
	TestEqual(TEXT("spreadsheet: columns become Y"), Plan->GetHeight(), 25);
	TestEqual(TEXT("spreadsheet: start"), Plan->StartTile, FIntPoint(1, 4));
	TestEqual(TEXT("spreadsheet: three rooms, the entrance passage and the hall"), Plan->GetNumRooms(), 5);
	TestEqual(TEXT("spreadsheet: four doorways"), Plan->GetDoorways().Num(), 4);
	TestTrue(TEXT("spreadsheet: everything can be reached"), Plan->IsFullyConnected());
	TestTrue(TEXT("spreadsheet: the legend is not part of the plan"), Plan->GetNumWalkableTiles() == 3 * 35 + 4 + 60 + 4);
	TestTrue(TEXT("spreadsheet: recognised as a floor plan"), URoomLayout::LooksLikeFloorPlan(SpreadsheetPlan));
	TestFalse(TEXT("an ordinary table is not a floor plan"), URoomLayout::LooksLikeFloorPlan(TEXT("Name,Health,Speed\nOrc,10,2.5\nElf,7,4\nDog,3,6\n")));

	// Windows, pickups and enemies.
	URoomLayout* Furnished = URoomLayout::CreateRoomLayout(nullptr, 1, 1);
	TestTrue(TEXT("furnished plan loads"), Furnished->FromFloorPlanText(FurnishedPlan, Error));
	TestEqual(TEXT("furnished: size"), FIntPoint(Furnished->GetWidth(), Furnished->GetHeight()), FIntPoint(5, 7));
	TestEqual(TEXT("furnished: start"), Furnished->StartTile, FIntPoint(2, 1));
	TestEqual(TEXT("furnished: end"), Furnished->EndTile, FIntPoint(1, 3));
	TestEqual(TEXT("furnished: one room"), Furnished->GetNumRooms(), 1);
	TestEqual(TEXT("furnished: one window"), Furnished->GetWindows().Num(), 1);
	if (Furnished->GetWindows().Num() == 1)
	{
		const FRoomDoorway& Window = Furnished->GetWindows()[0];
		TestEqual(TEXT("window tile"), Window.Tile, FIntPoint(4, 2));
		TestEqual(TEXT("window width"), Window.Width, 2);
		TestTrue(TEXT("window is looked through along X"), Window.bPassageAlongX);
		TestEqual(TEXT("window faces out of the room"), URoomLayout::GetDoorwayYaw(Window), 0.f);
	}
	TestFalse(TEXT("windows cannot be walked through"), Furnished->IsWalkable(FIntPoint(4, 2)));
	TestFalse(TEXT("windows are not plain wall"), Furnished->IsWall(FIntPoint(4, 2)));
	TestEqual(TEXT("furnished: three spawn points"), Furnished->GetSpawnPoints().Num(), 3);
	int32 Found = 0;
	for (const FRoomSpawnPoint& Point : Furnished->GetSpawnPoints())
	{
		Found += (Point.Kind == ERoomSpawnKind::Pickup && Point.Number == 1 && Point.Tile == FIntPoint(3, 3)) ? 1 : 0;
		Found += (Point.Kind == ERoomSpawnKind::Pickup && Point.Number == 2 && Point.Tile == FIntPoint(2, 4)) ? 1 : 0;
		Found += (Point.Kind == ERoomSpawnKind::Enemy && Point.Number == 2 && Point.Tile == FIntPoint(3, 5)) ? 1 : 0;
		TestTrue(TEXT("spawn points stand on floor"), Furnished->GetRoomAtTile(Point.Tile) == 0);
	}
	TestEqual(TEXT("P1, P2 and E2 are where they were drawn"), Found, 3);

	// Thin walls run through the middle of the wall tiles: here a ring a quarter of a tile thick around the room.
	{
		const TArray<FBox2D> Boxes = Furnished->GetThinWallBoxes(0.25f);
		FBox2D Bounds(ForceInit);
		double Area = 0.0;
		bool bThin = true;
		bool bWindowOpen = true;
		const FBox2D WindowHole(FVector2D(3.9, 1.5), FVector2D(4.1, 3.5));
		for (const FBox2D& Box : Boxes)
		{
			Bounds += Box;
			Area += Box.GetArea();
			bThin &= FMath::IsNearlyEqual(FMath::Min(Box.GetSize().X, Box.GetSize().Y), 0.25, 0.001);
			const FBox2D Shared = Box.Overlap(WindowHole);
			bWindowOpen &= !Shared.bIsValid || Shared.GetArea() < 0.0001;
		}
		TestTrue(TEXT("thin walls: every piece is the asked thickness"), bThin);
		TestTrue(TEXT("thin walls: the outline is centred on the wall tiles"),
			Bounds.Min.Equals(FVector2D(-0.125, -0.125), 0.001) && Bounds.Max.Equals(FVector2D(4.125, 6.125), 0.001));
		// The centre line is 20 tiles round, less the 2 tiles of window, a quarter of a tile wide.
		TestTrue(TEXT("thin walls: the right amount of wall"), FMath::IsNearlyEqual(Area, 18.0 * 0.25, 0.001));
		TestTrue(TEXT("thin walls: the window is left open"), bWindowOpen);
		TestEqual(TEXT("thin walls: joined into long pieces"), Boxes.Num(), 5);
		TestEqual(TEXT("thin walls: the window is as deep as the wall"), URoomLayout::GetOpeningLocalSize(Furnished->GetWindows()[0], 100.f, 25.f), FVector(25.0, 200.0, 0.0));

		// A block of wall two tiles thick is solid, not two skins with a gap.
		URoomLayout* Thick = URoomLayout::CreateRoomLayout(nullptr, 1, 1);
		TestTrue(TEXT("thick plan loads"), Thick->FromFloorPlanText(TEXT("#####\n#...#\n#####\n#####\n#...#\n#####\n"), Error));
		double ThickArea = 0.0;
		for (const FBox2D& Box : Thick->GetThinWallBoxes(0.25f))
		{
			ThickArea += Box.GetArea();
		}
		// Two rings of 12 tiles of centre line (3 each), joined by a slab 1.25 by 4.25 that swallows one side of each ring.
		TestTrue(TEXT("thin walls: a double wall is filled in"), FMath::IsNearlyEqual(ThickArea, 3.0 + 3.0 + 1.25 * 4.25 - 2 * 0.25 * 4.25, 0.001));
	}

	// Teleporters: T2 goes to level 2, and T on its own is T1.
	{
		URoomLayout* Portal = URoomLayout::CreateRoomLayout(nullptr, 1, 1);
		TestTrue(TEXT("teleport plan loads"), Portal->FromFloorPlanText(TeleportPlan, Error));
		int32 Teleports = 0;
		for (const FRoomSpawnPoint& Point : Portal->GetSpawnPoints())
		{
			Teleports += (Point.Kind == ERoomSpawnKind::Teleport && Point.Number == 2 && Point.Tile == FIntPoint(1, 3)) ? 1 : 0;
			Teleports += (Point.Kind == ERoomSpawnKind::Teleport && Point.Number == 1 && Point.Tile == FIntPoint(1, 2)) ? 10 : 0;
		}
		TestEqual(TEXT("T and T2 are where they were drawn"), Teleports, 11);
		TestTrue(TEXT("teleporters stand on floor"), Portal->IsWalkable(FIntPoint(1, 3)));
		TestEqual(TEXT("teleporters are written back out"), Portal->ToFloorPlanCsv(), FString(TEXT("#,#,#,#,#\n#,S,T1,T2,#\n#,#,#,#,#\n")));
	}

	// Written out as a spreadsheet and read back, nothing is lost.
	const FString Csv = Furnished->ToFloorPlanCsv();
	TestEqual(TEXT("csv export"), Csv, FString(FurnishedPlan));
	URoomLayout* Again = URoomLayout::CreateRoomLayout(nullptr, 1, 1);
	TestTrue(TEXT("exported csv loads"), Again->FromFloorPlanText(Csv, Error));
	TestEqual(TEXT("csv round trip"), Again->ToFloorPlanCsv(), Csv);
	// Plain text keeps the window but has no room for P1 and E2.
	TestTrue(TEXT("text export has the window"), Furnished->ToFloorPlanText().StartsWith(TEXT("##WW###\n")));

	// A generated level survives the trip through a spreadsheet as well.
	FRoomGenerationSettings Settings;
	Settings.NumberOfRooms = 8;
	const URoomLayout* Generated = MakeLayout(Settings, 21);
	TestTrue(TEXT("generated csv loads"), Again->FromFloorPlanText(Generated->ToFloorPlanCsv(), Error));
	TestEqual(TEXT("generated csv keeps the plan"), Again->ToFloorPlanText(), Generated->ToFloorPlanText());

	// Semicolons (Excel in much of Europe) and tabs (cells pasted from a spreadsheet) work too.
	TestTrue(TEXT("semicolons"), Again->FromFloorPlanText(FString(FurnishedPlan).Replace(TEXT(","), TEXT(";")), Error));
	TestEqual(TEXT("semicolons give the same plan"), Again->ToFloorPlanCsv(), Csv);
	TestTrue(TEXT("tabs"), Again->FromFloorPlanText(FString(FurnishedPlan).Replace(TEXT(","), TEXT("\t")), Error));
	TestEqual(TEXT("tabs give the same plan"), Again->ToFloorPlanCsv(), Csv);

	// Mistakes are reported by cell name, the way a spreadsheet shows them.
	TestFalse(TEXT("typing mistake refused"), Again->FromFloorPlanText(TEXT("#,#,#\n#,Q,#\n#,.,#\n#,#,#\n"), Error));
	TestTrue(TEXT("the error names the cell"), Error.Contains(TEXT("Cell B2")));
	TestFalse(TEXT("two starts refused"), Again->FromFloorPlanText(TEXT("#,#,#,#\n#,S,S,#\n#,#,#,#\n"), Error));
	TestFalse(TEXT("a sheet with no plan refused"), Again->FromFloorPlanText(TEXT("Name,Health\nOrc,10\n"), Error));
	TestEqual(TEXT("a refused sheet changes nothing"), Again->ToFloorPlanCsv(), Csv);
	TestTrue(TEXT("a plan with a mistake is still recognised as a floor plan"), URoomLayout::LooksLikeFloorPlan(TEXT("#,#,#\n#,Q,#\n#,.,#\n#,#,#\n")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRoomActorTest, "Maze.Rooms.Actor", RoomTestFlags)
bool FRoomActorTest::RunTest(const FString& Parameters)
{
	// This test feeds the actor bad floor plans on purpose, which it reports in the log.
	AddExpectedMessage(TEXT("is not a floor plan character"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 0);
	AddExpectedMessage(TEXT("Could not read the floor plan file"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 0);

	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);

	ARoomLevelActor* Rooms = World->SpawnActor<ARoomLevelActor>(FVector(1000.0, 2000.0, 50.0), FRotator::ZeroRotator);
	TestNotNull(TEXT("actor spawned"), Rooms);
	if (Rooms)
	{
		const URoomLayout* Layout = Rooms->GetLayout();
		TestNotNull(TEXT("built when placed"), Layout);
		UInstancedStaticMeshComponent* Walls = FindInstances(Rooms, TEXT("WallInstances"));
		UInstancedStaticMeshComponent* Floors = FindInstances(Rooms, TEXT("FloorInstances"));
		UInstancedStaticMeshComponent* Roof = FindInstances(Rooms, TEXT("RoofInstances"));
		TestTrue(TEXT("components exist"), Walls && Floors && Roof);

		if (Layout && Walls && Floors && Roof)
		{
			TestEqual(TEXT("default number of rooms"), Layout->GetNumRooms(), 6);
			TestEqual(TEXT("one wall piece per wall strip and doorway top"), Walls->GetInstanceCount(), Layout->GetThinWallBoxes(0.25f).Num() + Layout->GetDoorways().Num());
			TestEqual(TEXT("the floor carries on under thin walls"), Floors->GetInstanceCount(), Layout->GetRoofRects().Num());
			TestTrue(TEXT("walls are a quarter of a tile thick by default"), Rooms->HasThinWalls() && Rooms->GetWallThickness() == 25.f);

			// Walls as thick as their tiles: the old look.
			Rooms->WallThickness = 100.f;
			Rooms->OnConstruction(Rooms->GetActorTransform());
			TestEqual(TEXT("thick walls: one piece per wall strip and doorway top"), Walls->GetInstanceCount(), Layout->GetWallRects().Num() + Layout->GetDoorways().Num());
			TestEqual(TEXT("thick walls: floor only where you can walk"), Floors->GetInstanceCount(), Layout->GetFloorRects().Num());
			TestEqual(TEXT("thick walls: doorways are a tile deep"), Rooms->GetDoorwaySize(0), FVector(100.0, 100.0, 220.0));
			Rooms->WallThickness = 500.f;
			TestTrue(TEXT("walls are never thicker than a tile"), Rooms->GetWallThickness() == 100.f && !Rooms->HasThinWalls());
			Rooms->WallThickness = 25.f;
			Rooms->OnConstruction(Rooms->GetActorTransform());
			TestEqual(TEXT("no roof by default"), Roof->GetInstanceCount(), 0);

			// The floor's top surface is at the actor's height and the walls stand on it.
			FTransform Piece;
			Floors->GetInstanceTransform(0, Piece, true);
			TestTrue(TEXT("floor is just under the actor"), FMath::IsNearlyEqual(Piece.GetLocation().Z, 50.0 - 10.0, 0.5));
			Walls->GetInstanceTransform(0, Piece, true);
			TestTrue(TEXT("walls are centred half their height up"), FMath::IsNearlyEqual(Piece.GetLocation().Z, 50.0 + 150.0, 0.5));

			// Moving the actor does not change the level; changing a setting does.
			const FString Before = Layout->ToFloorPlanText();
			Rooms->SetActorLocation(FVector(0.0, 0.0, 0.0));
			Rooms->OnConstruction(Rooms->GetActorTransform());
			TestTrue(TEXT("moving keeps the same layout object"), Rooms->GetLayout() == Layout);
			Rooms->Seed = 777;
			Rooms->OnConstruction(Rooms->GetActorTransform());
			TestNotEqual(TEXT("a new seed gives a new level"), Rooms->GetLayout()->ToFloorPlanText(), Before);
			Layout = Rooms->GetLayout();

			// Queries.
			const FVector Start = Rooms->GetPlayerStartTransform().GetLocation();
			TestEqual(TEXT("player starts on the start tile"), Start, FVector(Layout->StartTile.X * 100.0, Layout->StartTile.Y * 100.0, 100.0));
			TestEqual(TEXT("start is in room 0"), Rooms->GetRoomAtWorldLocation(Start), 0);
			FIntPoint Tile;
			TestTrue(TEXT("tile lookup"), Rooms->GetTileAtWorldLocation(Rooms->GetTileWorldLocation(FIntPoint(3, 2)), Tile) && Tile == FIntPoint(3, 2));
			TestFalse(TEXT("outside the level"), Rooms->GetTileAtWorldLocation(FVector(-5000.0, 0.0, 0.0), Tile));
			TestEqual(TEXT("room location is in that room"), Rooms->GetRoomAtWorldLocation(Rooms->GetRoomWorldLocation(3)), 3);

			// Doorways: in the wall line, the size asked for, facing out of the room.
			TestTrue(TEXT("there are doorways"), Rooms->GetNumDoorways() >= 5);
			bool bDoorwaysOk = Rooms->GetNumDoorways() > 0;
			for (int32 Index = 0; Index < Rooms->GetNumDoorways(); ++Index)
			{
				const FTransform Doorway = Rooms->GetDoorwayTransform(Index);
				const FVector Ahead = Doorway.GetLocation() + Doorway.GetRotation().GetForwardVector() * 100.0;
				const FVector Behind = Doorway.GetLocation() - Doorway.GetRotation().GetForwardVector() * 100.0;
				FIntPoint DoorTile;
				bDoorwaysOk &= Rooms->GetTileAtWorldLocation(Doorway.GetLocation(), DoorTile) && Layout->GetTile(DoorTile) == ERoomTile::Door;
				bDoorwaysOk &= Rooms->GetRoomAtWorldLocation(Behind) != INDEX_NONE;   // The room is behind...
				bDoorwaysOk &= Rooms->GetTileAtWorldLocation(Ahead, DoorTile) && Layout->GetTile(DoorTile) == ERoomTile::Corridor;   // ...and the corridor ahead.
				bDoorwaysOk &= Rooms->GetDoorwaySize(Index) == FVector(25.0, 100.0, 220.0);
			}
			TestTrue(TEXT("doorways are in the walls and face out of their rooms"), bDoorwaysOk);

			// Doors are made from Door Class, one per doorway, and replaced when the level is rebuilt.
			Rooms->DoorClass = ATargetPoint::StaticClass();
			Rooms->SpawnDoors();
			const TArray<AActor*> Doors = Rooms->GetSpawnedDoors();
			TestEqual(TEXT("one door per doorway"), Doors.Num(), Rooms->GetNumDoorways());
			TestTrue(TEXT("door is in its doorway"), Doors.Num() > 0 && Doors[0] && Doors[0]->GetActorLocation().Equals(Rooms->GetDoorwayTransform(0).GetLocation(), 1.0));
			Rooms->DoorClass = nullptr;
			Rooms->SpawnDoors();
			TestEqual(TEXT("doors are removed"), Rooms->GetSpawnedDoors().Num(), 0);
			TestTrue(TEXT("old door actors are destroyed"), Doors.Num() > 0 && !IsValid(Doors[0]));

			// A door is stretched to fill its doorway: here a 50 cube half in the floor becomes 25 x 100 x 220 standing on it.
			Rooms->DoorClass = AMazeTestDoor::StaticClass();
			Rooms->SpawnDoors();
			AMazeTestDoor* Fitted = Rooms->GetSpawnedDoors().Num() > 0 ? Cast<AMazeTestDoor>(Rooms->GetSpawnedDoors()[0]) : nullptr;
			if (TestNotNull(TEXT("a lock can be the door"), Fitted))
			{
				FBox Box = Fitted->GetPanelBox();
				TestTrue(TEXT("door fills the doorway"), Box.Min.Equals(FVector(-12.5, -50.0, 0.0), 0.5) && Box.Max.Equals(FVector(12.5, 50.0, 220.0), 0.5));
				TestTrue(TEXT("touch area is not stretched"), Fitted->GetTouchAreaScale().Equals(FVector::OneVector, 0.001));
				TestTrue(TEXT("door actor stays in its doorway"), Fitted->GetActorLocation().Equals(Rooms->GetDoorwayTransform(0).GetLocation(), 1.0));
				// A wider, lower opening in a thicker wall: width and height follow, a thin door is not made fatter.
				TestTrue(TEXT("fits again"), ARoomLevelActor::FitDoorToOpening(Fitted, FVector(200.0, 300.0, 100.0)));
				Box = Fitted->GetPanelBox();
				TestTrue(TEXT("door fills the new opening"), Box.Min.Equals(FVector(-12.5, -150.0, 0.0), 0.5) && Box.Max.Equals(FVector(12.5, 150.0, 100.0), 0.5));
			}
			TestFalse(TEXT("no door"), ARoomLevelActor::FitDoorToOpening(nullptr, FVector(25.0, 100.0, 220.0)));
			// Switched off, the door is left as its Blueprint made it.
			Rooms->bFitDoorsToDoorways = false;
			Rooms->SpawnDoors();
			Fitted = Rooms->GetSpawnedDoors().Num() > 0 ? Cast<AMazeTestDoor>(Rooms->GetSpawnedDoors()[0]) : nullptr;
			TestTrue(TEXT("door left alone when fitting is off"), Fitted && Fitted->GetPanelBox().GetSize().Equals(FVector(50.0), 0.5));
			// A door with no Visuals is stretched as a whole. A target point has nothing to measure.
			Rooms->bFitDoorsToDoorways = true;
			Rooms->DoorClass = ATargetPoint::StaticClass();
			Rooms->SpawnDoors();
			TestTrue(TEXT("a door with no mesh is left alone"), Rooms->GetSpawnedDoors().Num() > 0 && Rooms->GetSpawnedDoors()[0]->GetActorScale3D().Equals(FVector::OneVector));
			Rooms->DoorClass = nullptr;
			Rooms->SpawnDoors();

			// Roof and the lights under it.
			Rooms->bRoof = true;
			Rooms->GenerateLevel();
			Layout = Rooms->GetLayout();
			TestEqual(TEXT("roof pieces"), Roof->GetInstanceCount(), Layout->GetRoofRects().Num());
			Roof->GetInstanceTransform(0, Piece, true);
			TestTrue(TEXT("roof sits on top of the walls"), FMath::IsNearlyEqual(Piece.GetLocation().Z, 300.0 + 10.0, 0.5));
			TArray<UPointLightComponent*> Lights;
			Rooms->GetComponents<UPointLightComponent>(Lights);
			TestTrue(TEXT("a light in every room"), Lights.Num() >= Layout->GetNumRooms());
			Rooms->bLightsUnderRoof = false;
			Rooms->GenerateLevel();
			Rooms->GetComponents<UPointLightComponent>(Lights);
			TestEqual(TEXT("lights can be switched off"), Lights.Num(), 0);
			Rooms->bRoof = false;
			Rooms->GenerateLevel();
			TestEqual(TEXT("roof can be taken off"), Roof->GetInstanceCount(), 0);

			// Taller doorways than walls means no piece above them.
			Rooms->DoorHeight = 0.f;
			Rooms->GenerateLevel();
			TestEqual(TEXT("open-topped doorways"), Walls->GetInstanceCount(), Rooms->GetLayout()->GetThinWallBoxes(0.25f).Num());
			TestEqual(TEXT("open-topped doorway height"), Rooms->GetDoorwaySize(0).Z, 300.0);

			// Floor plans: text, then a file, then a broken one.
			TestTrue(TEXT("floor plan text is used"), Rooms->BuildFromFloorPlanText(TEXT("#######\n#S.D.E#\n#######")));
			TestTrue(TEXT("use floor plan is switched on"), Rooms->bUseFloorPlan);
			TestEqual(TEXT("plan size"), FIntPoint(Rooms->GetLayout()->GetWidth(), Rooms->GetLayout()->GetHeight()), FIntPoint(3, 7));
			TestEqual(TEXT("plan doorway"), Rooms->GetNumDoorways(), 1);
			TestEqual(TEXT("plan start"), Rooms->GetPlayerStartTransform().GetLocation(), FVector(100.0, 100.0, 100.0));
			Rooms->OnConstruction(Rooms->GetActorTransform());
			TestEqual(TEXT("the plan survives a rebuild"), Rooms->GetNumDoorways(), 1);

			FString FullPath;
			const FString FileName = TEXT("AutomationTest/RoomPlan");
			TestTrue(TEXT("plan exported"), Rooms->ExportFloorPlan(FileName, FullPath));
			TestTrue(TEXT("exported to Saved/Rooms"), FullPath.Contains(TEXT("Saved/Rooms/AutomationTest/RoomPlan.csv")));
			Rooms->RandomizeSeed();
			TestFalse(TEXT("randomize goes back to generated rooms"), Rooms->bUseFloorPlan);
			TestEqual(TEXT("generated again"), Rooms->GetLayout()->GetNumRooms(), 6);
			TestTrue(TEXT("plan loaded from file"), Rooms->LoadFloorPlan(FileName));
			TestEqual(TEXT("loaded plan doorway"), Rooms->GetNumDoorways(), 1);
			IFileManager::Get().Delete(*FullPath);
			IFileManager::Get().DeleteDirectory(*FPaths::GetPath(FullPath));

			TestFalse(TEXT("bad plan refused"), Rooms->BuildFromFloorPlanText(TEXT("#?#")));
			TestFalse(TEXT("the problem is reported"), Rooms->FloorPlanProblem.IsEmpty());
			TestEqual(TEXT("bad plan leaves the level alone"), Rooms->GetNumDoorways(), 1);
			TestFalse(TEXT("missing file refused"), Rooms->LoadFloorPlan(TEXT("AutomationTest/NoSuchPlan")));

			// A plan typed into the Details panel with a mistake falls back to a generated level and says why.
			Rooms->FloorPlanText = TEXT("#?#");
			Rooms->OnConstruction(Rooms->GetActorTransform());
			TestEqual(TEXT("broken text falls back to generated rooms"), Rooms->GetLayout()->GetNumRooms(), 6);
			TestTrue(TEXT("and explains"), Rooms->FloorPlanProblem.Contains(TEXT("Line 1, character 2")));
			Rooms->bUseFloorPlan = false;
			Rooms->GenerateLevel();
			TestTrue(TEXT("problem cleared"), Rooms->FloorPlanProblem.IsEmpty());

			// Windows, pickups and enemies from a spreadsheet plan.
			Rooms->DoorHeight = 220.f;
			Rooms->PickupClasses = { AMazePickup::StaticClass(), AMazeKey::StaticClass() };
			Rooms->EnemyClasses = { nullptr, AMazeEnemy::StaticClass() };
			TestTrue(TEXT("spreadsheet plan is used"), Rooms->BuildFromFloorPlanText(FurnishedPlan));
			UInstancedStaticMeshComponent* Blockers = FindInstances(Rooms, TEXT("WindowBlockers"));
			UInstancedStaticMeshComponent* PickupMarkers = FindInstances(Rooms, TEXT("PickupMarkers"));
			UInstancedStaticMeshComponent* EnemyMarkers = FindInstances(Rooms, TEXT("EnemyMarkers"));
			TestTrue(TEXT("window and marker components exist"), Blockers && PickupMarkers && EnemyMarkers);
			if (Blockers && PickupMarkers && EnemyMarkers)
			{
				TestEqual(TEXT("a window is a piece of wall below and a piece above"), Walls->GetInstanceCount(), Rooms->GetLayout()->GetThinWallBoxes(0.25f).Num() + 2);
				TestEqual(TEXT("the opening is blocked"), Blockers->GetInstanceCount(), 1);
				TestTrue(TEXT("the blocker is never drawn but does block"), !Blockers->IsVisible() && Blockers->GetCollisionEnabled() != ECollisionEnabled::NoCollision);
				Blockers->GetInstanceTransform(0, Piece, true);
				TestTrue(TEXT("the blocker fills the opening"), Piece.GetLocation().Equals(FVector(400.0, 250.0, 160.0), 0.5));
				TestEqual(TEXT("pickup markers"), PickupMarkers->GetInstanceCount(), 2);
				TestEqual(TEXT("enemy markers"), EnemyMarkers->GetInstanceCount(), 1);
				TestTrue(TEXT("markers are for the editor only and never block"), PickupMarkers->bHiddenInGame && EnemyMarkers->bHiddenInGame
					&& PickupMarkers->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
				Rooms->bBlockWindows = false;
				Rooms->GenerateLevel();
				TestEqual(TEXT("windows can be left open"), Blockers->GetInstanceCount(), 0);
			}
			TestEqual(TEXT("window transform"), Rooms->GetWindowTransform(0).GetLocation(), FVector(400.0, 250.0, 0.0));
			TestEqual(TEXT("spawn points"), Rooms->GetSpawnPoints().Num(), 3);

			Rooms->SpawnPickupsAndEnemies();
			TArray<AActor*> Spawned = Rooms->GetSpawnedPickupsAndEnemies();
			TestEqual(TEXT("two pickups and an enemy are made"), Spawned.Num(), 3);
			bool bPlaced = Spawned.Num() == 3;
			for (int32 Index = 0; Index < Spawned.Num() && Index < Rooms->GetSpawnPoints().Num(); ++Index)
			{
				const bool bPickup = Rooms->GetSpawnPoints()[Index].Kind == ERoomSpawnKind::Pickup;
				bPlaced &= Spawned[Index]->GetActorLocation().Equals(Rooms->GetSpawnPointWorldLocation(Index) + FVector(0.0, 0.0, bPickup ? 0.0 : 100.0), 1.0);
			}
			TestTrue(TEXT("pickups are on the floor of their tiles and enemies just above theirs"), bPlaced);
			Rooms->PickupClasses.Reset();
			Rooms->EnemyClasses.Reset();
			AddExpectedMessage(TEXT("nothing is set for them in Pickup Classes or Enemy Classes"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 2);   // Here, and after the teleport further down.
			Rooms->SpawnPickupsAndEnemies();
			TestEqual(TEXT("with no classes set, nothing is made"), Rooms->GetSpawnedPickupsAndEnemies().Num(), 0);
			TestTrue(TEXT("and the old ones are removed"), Spawned.Num() > 0 && !IsValid(Spawned[0]));

			// A Floor Plan asset wins over everything else, and changing it rebuilds the level.
			URoomFloorPlan* Asset = NewObject<URoomFloorPlan>();
			Asset->Text = SpreadsheetPlan;
			Rooms->FloorPlan = Asset;
			Rooms->OnConstruction(Rooms->GetActorTransform());
			TestEqual(TEXT("the asset's plan is built"), Rooms->GetNumDoorways(), 4);
			TestTrue(TEXT("no problem reported"), Rooms->FloorPlanProblem.IsEmpty());
			Asset->Text = FurnishedPlan;
			Asset->NotifyChanged();
			TestEqual(TEXT("changing the asset rebuilds the level"), Rooms->GetWindows().Num(), 1);
			FString CsvPath;
			TestTrue(TEXT("csv exported"), Rooms->ExportFloorPlan(TEXT("AutomationTest/Furnished"), CsvPath));
			Rooms->RandomizeSeed();
			TestTrue(TEXT("randomize lets go of the asset"), Rooms->FloorPlan == nullptr && Rooms->GetLayout()->GetNumRooms() == 6);
			TestTrue(TEXT("csv loaded from file"), Rooms->LoadFloorPlan(TEXT("AutomationTest/Furnished")));
			TestEqual(TEXT("the file kept the pickups and enemies"), Rooms->GetSpawnPoints().Num(), 3);
			IFileManager::Get().Delete(*CsvPath);
			IFileManager::Get().DeleteDirectory(*FPaths::GetPath(CsvPath));
			Rooms->bUseFloorPlan = false;
			Rooms->GenerateLevel();

			// A flying player is swapped for a walking character on the start tile.
			APlayerController* Player = World->SpawnActor<APlayerController>();
			APawn* Flyer = World->SpawnActor<ADefaultPawn>(FVector(0.0, 0.0, 5000.0), FRotator::ZeroRotator);
			Player->Possess(Flyer);
			ACharacter* Walker = Rooms->GivePlayerMazeCharacter(Player);
			TestTrue(TEXT("player given a character on the start tile"), Walker && Player->GetPawn() == Walker
				&& Walker->GetActorLocation().Equals(Rooms->GetPlayerStartTransform().GetLocation(), 60.0));

			// Teleporters: one is made on each T tile, and using it builds the next level here with the player at its start.
			URoomFloorPlan* LevelOne = NewObject<URoomFloorPlan>(GetTransientPackage(), TEXT("level_1"));
			LevelOne->Text = TeleportPlan;
			URoomFloorPlan* LevelTwo = NewObject<URoomFloorPlan>(GetTransientPackage(), TEXT("level_2"));
			LevelTwo->Text = FurnishedPlan;
			Rooms->GoToFloorPlan(LevelOne);
			TestTrue(TEXT("teleport: level 1 is built"), Rooms->FloorPlan == LevelOne && Rooms->GetLayout()->StartTile == FIntPoint(1, 1));
			TestTrue(TEXT("teleport: the player is at its start"), Walker && Walker->GetActorLocation().Equals(Rooms->GetPlayerStartTransform().GetLocation(), 60.0));
			// The game is not running in this test, so the pads are asked for by hand.
			Rooms->SpawnPickupsAndEnemies();
			TestEqual(TEXT("teleport: T2 looks for a level named after this one"), Rooms->GetTeleportLevelName(2), FString(TEXT("level_2")));
			TestEqual(TEXT("teleport: the name can be chosen"), ARoomLevelActor::RemoveNumberFromEnd(TEXT("Stage12")), FString(TEXT("Stage")));
			int32 TeleportersFound = 0;
			ARoomTeleporter* ToLevelTwo = nullptr;
			for (AActor* Made : Rooms->GetSpawnedPickupsAndEnemies())
			{
				if (ARoomTeleporter* Teleporter = Cast<ARoomTeleporter>(Made))
				{
					++TeleportersFound;
					TestTrue(TEXT("teleport: the pad knows its Room Level"), Teleporter->Rooms == Rooms);
					if (Teleporter->Number == 2)
					{
						ToLevelTwo = Teleporter;
						TestTrue(TEXT("teleport: the pad is on its tile"), Teleporter->GetActorLocation().Equals(Rooms->GetTileWorldLocation(FIntPoint(1, 3)), 1.0));
					}
				}
			}
			TestEqual(TEXT("teleport: a pad on each T tile"), TeleportersFound, 2);
			UInstancedStaticMeshComponent* TeleportMarkers = FindInstances(Rooms, TEXT("TeleportMarkers"));
			TestTrue(TEXT("teleport: editor markers"), TeleportMarkers && TeleportMarkers->GetInstanceCount() == 2 && TeleportMarkers->bHiddenInGame);

			TestTrue(TEXT("teleport: nothing set for T2 yet"), Rooms->FindTeleportFloorPlan(2) == nullptr);
			AddExpectedMessage(TEXT("has nowhere to go"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
			TestTrue(TEXT("teleport: pads are ignored for a moment after arriving"), Rooms->TeleportToLevel(2) && Rooms->FloorPlan == LevelOne);
			Rooms->TeleportCooldown = 0.f;
			TestFalse(TEXT("teleport: nowhere to go is reported"), Rooms->TeleportToLevel(2));
			Rooms->TeleportFloorPlans = { nullptr, LevelTwo };
			TestTrue(TEXT("teleport: T2 uses the second entry"), Rooms->FindTeleportFloorPlan(2) == LevelTwo && Rooms->FindTeleportFloorPlan(1) == nullptr);
			if (ToLevelTwo && Walker)
			{
				TestTrue(TEXT("teleport: accepted"), Rooms->TeleportToLevel(2));
				TestTrue(TEXT("teleport: the level changes on the next frame, not inside the pad"), Rooms->FloorPlan == LevelOne && IsValid(ToLevelTwo));
				++GFrameCounter;   // Timers only run once a frame, so pretend the next frame has come.
				World->GetTimerManager().Tick(0.016f);
				TestTrue(TEXT("teleport: level 2 is built"), Rooms->FloorPlan == LevelTwo && Rooms->GetWindows().Num() == 1);
				TestTrue(TEXT("teleport: the player is at the new start"), Walker->GetActorLocation().Equals(Rooms->GetPlayerStartTransform().GetLocation(), 60.0)
					&& URoomLayout::LocalLocationToTile(Rooms->GetActorTransform().InverseTransformPosition(Walker->GetActorLocation()), 100.f) == FIntPoint(2, 1));
				// In a running game the new level's pickups, enemies and pads are made by themselves; here by hand.
				Rooms->SpawnPickupsAndEnemies();
				TestTrue(TEXT("teleport: the old pads are gone"), !IsValid(ToLevelTwo));
			}

			// Baked levels keep the layout for the map.
			AMazeMapData* MapData = World->SpawnActor<AMazeMapData>();
			MapData->SetRoomLayout(Rooms->GetLayout(), 100.f);
			TestTrue(TEXT("map data keeps the layout"), MapData->RoomLayout && MapData->RoomLayout->ToFloorPlanText() == Rooms->GetLayout()->ToFloorPlanText());
			TestEqual(TEXT("map data keeps the doorways"), MapData->RoomLayout->GetDoorways().Num(), Rooms->GetNumDoorways());
		}
	}

	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLevelMarkerTest, "Maze.Level.Markers", RoomTestFlags)
bool FLevelMarkerTest::RunTest(const FString& Parameters)
{
	// A level built by hand: markers do the job the letters do in a floor plan.
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);

	const auto Place = [World](ELevelMarkerKind Kind, int32 Number, const FVector& Location, float Yaw = 0.f)
	{
		ALevelMarker* Marker = World->SpawnActor<ALevelMarker>(Location, FRotator(0.f, Yaw, 0.f));
		Marker->Kind = Kind;
		Marker->Number = Number;
		Marker->UpdateMarker();
		return Marker;
	};
	ALevelMarker* Start = Place(ELevelMarkerKind::Start, 1, FVector(100.0, 200.0, 0.0), 90.f);
	ALevelMarker* Goal = Place(ELevelMarkerKind::End, 1, FVector(900.0, 0.0, 0.0));
	ALevelMarker* Coin = Place(ELevelMarkerKind::Pickup, 1, FVector(300.0, 0.0, 0.0));
	ALevelMarker* Gem = Place(ELevelMarkerKind::Pickup, 2, FVector(400.0, 0.0, 0.0));
	ALevelMarker* Guard = Place(ELevelMarkerKind::Enemy, 2, FVector(500.0, 0.0, 0.0), 180.f);
	ALevelMarker* Portal = Place(ELevelMarkerKind::Teleporter, 3, FVector(600.0, 0.0, 0.0));
	ALevelMarker* Unset = Place(ELevelMarkerKind::Enemy, 5, FVector(700.0, 0.0, 0.0));

	TestEqual(TEXT("symbols match the floor plan letters"), Start->GetSymbol() + Goal->GetSymbol() + Gem->GetSymbol() + Guard->GetSymbol() + Portal->GetSymbol(), FString(TEXT("SXP2E2T3")));
	TestTrue(TEXT("first start is found"), ALevelMarker::FindFirst(World, ELevelMarkerKind::Start) == Start);
	TestTrue(TEXT("no setup until one is placed or the game starts"), ALevelSetup::Find(World) == nullptr);

	ALevelSetup* Setup = World->SpawnActor<ALevelSetup>();
	TestTrue(TEXT("setup is found"), ALevelSetup::Find(World, true) == Setup);
	Setup->PickupClasses = { AMazePickup::StaticClass() };               // P1 only
	Setup->EnemyClasses = { nullptr, AMazeEnemy::StaticClass() };        // E2 only
	Setup->TeleportLevelPrefix = TEXT("Stage_");
	Gem->ActorClass = ADefaultPawn::StaticClass();                        // P2 says for itself what it is

	TestEqual(TEXT("markers are listed by kind"), Setup->GetMarkers(ELevelMarkerKind::Pickup).Num(), 2);
	TestTrue(TEXT("has a start"), Setup->HasStart());
	const FTransform StartAt = Setup->GetPlayerStartTransform();
	TestTrue(TEXT("the player starts just above the S marker, facing its way"),
		StartAt.GetLocation().Equals(FVector(100.0, 200.0, 100.0), 0.1) && FMath::IsNearlyEqual(StartAt.Rotator().Yaw, 90.0, 0.1));

	AddExpectedMessage(TEXT("the level has markers for E5"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	Setup->SpawnPickupsAndEnemies();
	const TArray<AActor*> Made = Setup->GetSpawnedPickupsAndEnemies();
	TestEqual(TEXT("P1, P2, E2 and T3 are made, E5 is not"), Made.Num(), 4);
	int32 Right = 0;
	for (AActor* Actor : Made)
	{
		const FVector At = Actor->GetActorLocation();
		Right += (Actor->IsA<AMazePickup>() && At.Equals(Coin->GetActorLocation(), 1.0)) ? 1 : 0;                      // P1 from the list, on the floor
		Right += (Actor->IsA<ADefaultPawn>() && At.Equals(Gem->GetActorLocation(), 1.0)) ? 1 : 0;                       // P2 from its own class
		Right += (Actor->IsA<AMazeEnemy>() && At.Equals(Guard->GetActorLocation() + FVector(0.0, 0.0, 100.0), 1.0)
			&& FMath::IsNearlyEqual(FMath::Abs(Actor->GetActorRotation().Yaw), 180.0, 0.1)) ? 1 : 0;                      // E2 raised, facing the marker's way
		if (const ARoomTeleporter* Teleporter = Cast<ARoomTeleporter>(Actor))
		{
			Right += (Teleporter->Number == 3 && Teleporter->LevelPrefix == TEXT("Stage_") && At.Equals(Portal->GetActorLocation(), 1.0)) ? 1 : 0;
		}
	}
	TestEqual(TEXT("each is the right thing in the right place"), Right, 4);
	TestEqual(TEXT("the teleporter's map is named from the prefix"), Setup->GetTeleportLevelName(3), FString(TEXT("Stage_3")));
	AddExpectedMessage(TEXT("has nowhere to go"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	TestFalse(TEXT("a map that does not exist is reported"), Setup->TeleportToLevel(3));

	// A flying player becomes a walking character on the start; one that already walks is just moved.
	APlayerController* Player = World->SpawnActor<APlayerController>();
	Player->Possess(World->SpawnActor<ADefaultPawn>(FVector(0.0, 0.0, 5000.0), FRotator::ZeroRotator));
	ACharacter* Walker = Setup->GivePlayerMazeCharacter(Player);
	TestTrue(TEXT("player given a character on the start"), Walker && Player->GetPawn() == Walker && Walker->GetActorLocation().Equals(StartAt.GetLocation(), 60.0));
	if (Walker)
	{
		Walker->SetActorLocation(FVector(5000.0, 5000.0, 500.0));
		TestTrue(TEXT("a walking player is not swapped again"), Setup->GivePlayerMazeCharacter(Player) == nullptr);
		Setup->MovePlayersToStart();
		TestTrue(TEXT("players can be sent back to the start"), Walker->GetActorLocation().Equals(StartAt.GetLocation(), 60.0));
	}
	(void)Unset;

	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
