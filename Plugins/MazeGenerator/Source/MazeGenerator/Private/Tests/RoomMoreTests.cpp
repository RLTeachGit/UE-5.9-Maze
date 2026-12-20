/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

// Tests for the room layout's smaller helpers and for the Room Level's files, places, teleporters and tags.

#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/TargetPoint.h"
#include "TimerManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Rooms/RoomLayout.h"
#include "Rooms/RoomFloorPlan.h"
#include "Rooms/RoomLevelActor.h"
#include "Rooms/RoomTeleporter.h"
#include "LockAndKey/MazePickup.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	const EAutomationTestFlags MoreRoomTestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	/** The tag the Room Level puts on itself to say which layout it is showing, or nothing. */
	FString AreaTagOf(const AActor* Actor, int32* OutCount = nullptr)
	{
		FString Found;
		int32 Count = 0;
		for (const FName& Tag : Actor->Tags)
		{
			if (Tag.ToString().StartsWith(TEXT("tracker_area:")))
			{
				Found = Tag.ToString();
				++Count;
			}
		}
		if (OutCount)
		{
			*OutCount = Count;
		}
		return Found;
	}

	int32 CountTiles(const URoomLayout* Layout, ERoomTile Kind)
	{
		int32 Count = 0;
		for (int32 Y = 0; Y < Layout->GetHeight(); ++Y)
		{
			for (int32 X = 0; X < Layout->GetWidth(); ++X)
			{
				Count += Layout->GetTile(FIntPoint(X, Y)) == Kind ? 1 : 0;
			}
		}
		return Count;
	}
}

// ---------------------------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRoomLayoutHelpersTest, "Maze.Rooms.LayoutHelpers", MoreRoomTestFlags)
bool FRoomLayoutHelpersTest::RunTest(const FString&)
{
	// An empty layout is solid rock.
	URoomLayout* Layout = URoomLayout::CreateRoomLayout(nullptr, 20, 15);
	TestTrue(TEXT("Create makes the size asked for"), Layout->GetWidth() == 20 && Layout->GetHeight() == 15);
	TestEqual(TEXT("It starts solid everywhere"), CountTiles(Layout, ERoomTile::Solid), 20 * 15);
	TestTrue(TEXT("Corners are inside"), Layout->IsInside(FIntPoint(0, 0)) && Layout->IsInside(FIntPoint(19, 14)));
	TestFalse(TEXT("Past the edge is not"), Layout->IsInside(FIntPoint(20, 0)) || Layout->IsInside(FIntPoint(0, 15)) || Layout->IsInside(FIntPoint(-1, 3)));
	TestEqual(TEXT("Outside reads as solid"), Layout->GetTile(FIntPoint(99, 99)), ERoomTile::Solid);
	TestFalse(TEXT("and cannot be walked on"), Layout->IsWalkable(FIntPoint(99, 99)) || Layout->IsWalkable(FIntPoint(3, 3)));
	TestEqual(TEXT("Nothing can be walked on yet"), Layout->GetNumWalkableTiles(), 0);
	TestTrue(TEXT("There is no start or end yet"), Layout->StartTile == FIntPoint(-1, -1) && Layout->EndTile == FIntPoint(-1, -1));
	URoomLayout* Tiny = NewObject<URoomLayout>();
	Tiny->Initialize(0, -4);
	TestTrue(TEXT("A size below one becomes one"), Tiny->GetWidth() == 1 && Tiny->GetHeight() == 1);

	// One tile at a time.
	int32 Revision = Layout->GetRevision();
	Layout->SetTile(FIntPoint(2, 2), ERoomTile::Corridor);
	TestEqual(TEXT("Set Tile changes a tile"), Layout->GetTile(FIntPoint(2, 2)), ERoomTile::Corridor);
	TestTrue(TEXT("which can then be walked on"), Layout->IsWalkable(FIntPoint(2, 2)) && Layout->GetNumWalkableTiles() == 1);
	TestTrue(TEXT("Every change moves the revision on"), Layout->GetRevision() > Revision);
	Revision = Layout->GetRevision();
	Layout->SetTile(FIntPoint(50, 50), ERoomTile::Corridor);
	TestEqual(TEXT("Setting a tile outside changes nothing"), Layout->GetRevision(), Revision);
	Layout->SetTile(FIntPoint(2, 2), ERoomTile::Window);
	TestFalse(TEXT("A window cannot be walked through"), Layout->IsWalkable(FIntPoint(2, 2)));
	Layout->SetTile(FIntPoint(2, 2), ERoomTile::Solid);

	// Placing rooms.
	TestFalse(TEXT("A room with no size cannot be placed"), Layout->CanPlaceRoom(FIntPoint(5, 5), FIntPoint(0, 4)));
	TestFalse(TEXT("nor one too near the edge"), Layout->CanPlaceRoom(FIntPoint(1, 1), FIntPoint(4, 4)));
	TestFalse(TEXT("nor one that runs off the far side"), Layout->CanPlaceRoom(FIntPoint(5, 5), FIntPoint(12, 4)));
	TestTrue(TEXT("One with space round it can"), Layout->CanPlaceRoom(FIntPoint(5, 5), FIntPoint(4, 4)));
	TestEqual(TEXT("Add Room gives the room's number"), Layout->AddRoom(FIntPoint(5, 5), FIntPoint(4, 4)), 0);
	TestEqual(TEXT("A room on top of another is refused"), Layout->AddRoom(FIntPoint(6, 6), FIntPoint(3, 3)), (int32)INDEX_NONE);
	TestFalse(TEXT("So is one too close beside it"), Layout->CanPlaceRoom(FIntPoint(10, 5), FIntPoint(3, 3)));
	TestTrue(TEXT("With a smaller gap allowed it fits"), Layout->CanPlaceRoom(FIntPoint(10, 5), FIntPoint(3, 3), 1));
	TestEqual(TEXT("One far enough away is added"), Layout->AddRoom(FIntPoint(13, 5), FIntPoint(3, 3)), 1);
	TestEqual(TEXT("Rooms are counted"), Layout->GetNumRooms(), 2);
	if (Layout->GetNumRooms() == 2)
	{
		const FRoomArea& Room = Layout->GetRooms()[0];
		TestTrue(TEXT("A room remembers where it is"), Room.RoomId == 0 && Room.Min == FIntPoint(5, 5) && Room.Size == FIntPoint(4, 4) && Room.Max() == FIntPoint(8, 8));
		TestTrue(TEXT("Its centre is inside it"), Room.Centre.X >= 5 && Room.Centre.X <= 8 && Room.Centre.Y >= 5 && Room.Centre.Y <= 8);
	}
	TestEqual(TEXT("A room's tiles are room"), CountTiles(Layout, ERoomTile::Room), 16 + 9);
	TestEqual(TEXT("A tile in a room knows its room"), Layout->GetRoomAtTile(FIntPoint(6, 6)), 0);
	TestEqual(TEXT("and in the other"), Layout->GetRoomAtTile(FIntPoint(14, 6)), 1);
	TestEqual(TEXT("A tile in no room says so"), Layout->GetRoomAtTile(FIntPoint(1, 1)), (int32)INDEX_NONE);
	TestEqual(TEXT("as does one outside"), Layout->GetRoomAtTile(FIntPoint(-5, 0)), (int32)INDEX_NONE);
	TestFalse(TEXT("Two rooms with rock between are not connected"), Layout->IsFullyConnected());
	TestEqual(TEXT("and there is no path between them"), Layout->FindPath(FIntPoint(6, 6), FIntPoint(14, 6)).Num(), 0);

	// Pickups, enemies and teleporters go on floor only.
	TestFalse(TEXT("Nothing can be put in solid rock"), Layout->AddSpawnPoint(ERoomSpawnKind::Pickup, 1, FIntPoint(1, 1)));
	TestTrue(TEXT("A pickup can go on a room's floor"), Layout->AddSpawnPoint(ERoomSpawnKind::Pickup, 0, FIntPoint(6, 6)));
	TestTrue(TEXT("and an enemy"), Layout->AddSpawnPoint(ERoomSpawnKind::Enemy, 3, FIntPoint(14, 6)));
	TestEqual(TEXT("Both are listed"), Layout->GetSpawnPoints().Num(), 2);
	if (Layout->GetSpawnPoints().Num() == 2)
	{
		const FRoomSpawnPoint& First = Layout->GetSpawnPoints()[0];
		TestTrue(TEXT("A number below one becomes one"), First.Kind == ERoomSpawnKind::Pickup && First.Number == 1 && First.Tile == FIntPoint(6, 6));
		TestTrue(TEXT("Other numbers are kept"), Layout->GetSpawnPoints()[1].Number == 3 && Layout->GetSpawnPoints()[1].Kind == ERoomSpawnKind::Enemy);
	}

	// Joining them up.
	TestFalse(TEXT("A room cannot be connected to one that is not there"), Layout->ConnectRooms(0, 7));
	TestTrue(TEXT("Two rooms can be connected"), Layout->ConnectRooms(0, 1, 2, 1));
	Layout->StartTile = FIntPoint(5, 5);   // Not the pickup's tile: a tile holds one thing in a written plan.
	Layout->EndTile = FIntPoint(15, 7);
	Layout->FinishLayout();
	TestTrue(TEXT("After that every floor tile can be reached"), Layout->IsFullyConnected());
	const TArray<FIntPoint> Path = Layout->FindPath(FIntPoint(6, 6), FIntPoint(14, 6));
	TestTrue(TEXT("and there is a path between the rooms"), Path.Num() >= 9 && Path[0] == FIntPoint(6, 6) && Path.Last() == FIntPoint(14, 6));
	bool bPathOnFloor = true;
	for (int32 Index = 0; Index < Path.Num(); ++Index)
	{
		bPathOnFloor &= Layout->IsWalkable(Path[Index]);
		if (Index > 0)
		{
			const FIntPoint Step = Path[Index] - Path[Index - 1];
			bPathOnFloor &= FMath::Abs(Step.X) + FMath::Abs(Step.Y) == 1;
		}
	}
	TestTrue(TEXT("The path stays on the floor and goes one tile at a time"), bPathOnFloor);
	TestTrue(TEXT("The join made a doorway"), Layout->GetDoorways().Num() >= 1);
	TestTrue(TEXT("More floor than the two rooms alone"), Layout->GetNumWalkableTiles() > 16 + 9);
	for (const FRoomDoorway& Doorway : Layout->GetDoorways())
	{
		const float Yaw = URoomLayout::GetDoorwayYaw(Doorway);
		TestTrue(TEXT("A doorway faces along X or along Y, out of its room"), FMath::IsNearlyZero(FMath::Fmod(Yaw, 90.f)) && Yaw > -181.f && Yaw < 361.f);
		TestEqual(TEXT("A passage along X faces along X"), FMath::IsNearlyZero(FMath::Fmod(Yaw, 180.f)), Doorway.bPassageAlongX);
		const FVector Size = URoomLayout::GetOpeningLocalSize(Doorway, 100.f, 25.f);
		TestTrue(TEXT("and its opening has a size"), Size.X > 0.0 && Size.Y > 0.0);
		const FIntPoint At = URoomLayout::LocalLocationToTile(URoomLayout::DoorwayToLocalLocation(Doorway, 100.f), 100.f);
		TestTrue(TEXT("and is at a place inside the layout"), Layout->IsInside(At));
	}

	// Lights: one in the middle of each room, then along the corridors.
	const TArray<FIntPoint> Lights = Layout->GetLightTiles(6);
	TestTrue(TEXT("There is a light for each room at least"), Lights.Num() >= 2);
	if (Lights.Num() >= 2)
	{
		TestTrue(TEXT("The first lights are the rooms' centres"), Lights[0] == Layout->GetRooms()[0].Centre && Lights[1] == Layout->GetRooms()[1].Centre);
	}
	bool bLightsOnFloor = true;
	for (const FIntPoint& Light : Lights)
	{
		bLightsOnFloor &= Layout->IsWalkable(Light);
	}
	TestTrue(TEXT("Every light is over floor"), bLightsOnFloor);
	TestTrue(TEXT("Lights closer together means at least as many"), Layout->GetLightTiles(1).Num() >= Lights.Num());

	// The pieces the level is built from cover the floor.
	int32 RoofArea = 0;
	for (const FRoomRect& Rect : Layout->GetRoofRects())
	{
		RoofArea += Rect.Size.X * Rect.Size.Y;
	}
	TestTrue(TEXT("The roof covers at least the floor"), RoofArea >= Layout->GetNumWalkableTiles());
	TestTrue(TEXT("There are walls to build"), Layout->GetWallRects().Num() > 0 && Layout->GetThinWallBoxes(0.25f).Num() > 0);
	TestTrue(TEXT("and floor"), Layout->GetFloorRects().Num() > 0);

	// A copy.
	URoomLayout* Copy = NewObject<URoomLayout>();
	Copy->CopyFrom(Layout);
	TestTrue(TEXT("A copy is the same size"), Copy->GetWidth() == 20 && Copy->GetHeight() == 15);
	TestEqual(TEXT("with the same plan"), Copy->ToFloorPlanText(), Layout->ToFloorPlanText());
	TestTrue(TEXT("the same rooms, doorways and things to find"), Copy->GetNumRooms() == 2 && Copy->GetDoorways().Num() == Layout->GetDoorways().Num() && Copy->GetSpawnPoints().Num() == 2);
	TestTrue(TEXT("and the same start and end"), Copy->StartTile == Layout->StartTile && Copy->EndTile == Layout->EndTile);
	Revision = Copy->GetRevision();
	Copy->CopyFrom(nullptr);
	Copy->CopyFrom(Copy);
	TestEqual(TEXT("Copying nothing, or itself, changes nothing"), Copy->GetRevision(), Revision);
	Copy->SetTile(FIntPoint(6, 6), ERoomTile::Solid);
	TestEqual(TEXT("Changing the copy leaves the first alone"), Layout->GetTile(FIntPoint(6, 6)), ERoomTile::Room);

	// Cutting away the unused rock round the edge.
	const int32 WalkableBefore = Layout->GetNumWalkableTiles();
	FIntPoint Min(MAX_int32, MAX_int32), Max(-1, -1);
	for (int32 Y = 0; Y < Layout->GetHeight(); ++Y)
	{
		for (int32 X = 0; X < Layout->GetWidth(); ++X)
		{
			if (Layout->GetTile(FIntPoint(X, Y)) != ERoomTile::Solid)
			{
				Min = FIntPoint(FMath::Min(Min.X, X), FMath::Min(Min.Y, Y));
				Max = FIntPoint(FMath::Max(Max.X, X), FMath::Max(Max.Y, Y));
			}
		}
	}
	const FIntPoint StartBefore = Layout->StartTile;
	Layout->CropToContent();
	TestTrue(TEXT("Crop leaves one tile of wall all round"), Layout->GetWidth() == Max.X - Min.X + 3 && Layout->GetHeight() == Max.Y - Min.Y + 3);
	TestEqual(TEXT("and keeps all the floor"), Layout->GetNumWalkableTiles(), WalkableBefore);
	TestTrue(TEXT("still joined up"), Layout->IsFullyConnected());
	TestEqual(TEXT("The start moves with the floor"), Layout->StartTile, StartBefore - Min + FIntPoint(1, 1));
	TestTrue(TEXT("and is still on floor"), Layout->IsWalkable(Layout->StartTile) && Layout->IsWalkable(Layout->EndTile));
	TestTrue(TEXT("The rooms and things to find move too"), Layout->GetNumRooms() == 2 && Layout->GetRoomAtTile(Layout->StartTile) == 0
		&& Layout->GetSpawnPoints().Num() == 2 && Layout->IsWalkable(Layout->GetSpawnPoints()[0].Tile));
	URoomLayout* Rock = URoomLayout::CreateRoomLayout(nullptr, 9, 9);
	Rock->CropToContent();
	TestTrue(TEXT("Cropping a layout with nothing in it leaves it alone"), Rock->GetWidth() == 9 && Rock->GetHeight() == 9);

	// Written out and read back, both ways of writing.
	FString Error;
	URoomLayout* FromText = NewObject<URoomLayout>();
	TestTrue(TEXT("The plan as text reads back"), FromText->FromFloorPlanText(Layout->ToFloorPlanText(), Error));
	TestEqual(TEXT("and writes out the same again"), FromText->ToFloorPlanText(), Layout->ToFloorPlanText());
	URoomLayout* FromCsv = NewObject<URoomLayout>();
	TestTrue(TEXT("The plan as a spreadsheet reads back"), FromCsv->FromFloorPlanText(Layout->ToFloorPlanCsv(), Error));
	TestTrue(TEXT("with the same size and floor"), FromCsv->GetWidth() == Layout->GetWidth() && FromCsv->GetHeight() == Layout->GetHeight() && FromCsv->GetNumWalkableTiles() == WalkableBefore);
	TestTrue(TEXT("the same start and end"), FromCsv->StartTile == Layout->StartTile && FromCsv->EndTile == Layout->EndTile);
	TestEqual(TEXT("and the same things to find"), FromCsv->GetSpawnPoints().Num(), 2);
	TestEqual(TEXT("and writes out the same again"), FromCsv->ToFloorPlanCsv(), Layout->ToFloorPlanCsv());

	// Telling a floor plan from other text.
	TestTrue(TEXT("A drawn plan looks like a floor plan"), URoomLayout::LooksLikeFloorPlan(TEXT("#####\n#S.X#\n#####")));
	TestTrue(TEXT("So does a spreadsheet one"), URoomLayout::LooksLikeFloorPlan(TEXT("#,#,#,#,#\n#,S,P1,X,#\n#,#,#,#,#\n")));
	TestTrue(TEXT("and one with a typing mistake in it"), URoomLayout::LooksLikeFloorPlan(TEXT("#####\n#S.q#\n#...#\n#####")));
	TestFalse(TEXT("A table of something else does not"), URoomLayout::LooksLikeFloorPlan(TEXT("Name,Score,Time\nAda,12,3.5\nGrace,15,2.25\n")));
	TestFalse(TEXT("nor does nothing at all"), URoomLayout::LooksLikeFloorPlan(TEXT("")));

	// Places.
	TestTrue(TEXT("A tile's place is its number times the tile size"), URoomLayout::TileToLocalLocation(FIntPoint(3, 7), 100.f).Equals(FVector(300, 700, 0)));
	TestEqual(TEXT("A place gives the nearest tile"), URoomLayout::LocalLocationToTile(FVector(340, 660, 20), 100.f), FIntPoint(3, 7));
	TestEqual(TEXT("With no tile size the answer is the first tile"), URoomLayout::LocalLocationToTile(FVector(340, 660, 0), 0.f), FIntPoint(0, 0));
	FRoomRect Rect;
	Rect.Min = FIntPoint(2, 3);
	Rect.Size = FIntPoint(3, 1);
	TestTrue(TEXT("A strip of tiles is placed by its middle"), URoomLayout::RectToLocalLocation(Rect, 100.f).Equals(FVector(300, 300, 0)));
	Rect.Size = FIntPoint(2, 2);
	TestTrue(TEXT("which for an even size is between two tiles"), URoomLayout::RectToLocalLocation(Rect, 100.f).Equals(FVector(250, 350, 0)));
	return true;
}

// ---------------------------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRoomActorHelpersTest, "Maze.Rooms.ActorHelpers", MoreRoomTestFlags)
bool FRoomActorHelpersTest::RunTest(const FString&)
{
	// This test gives the actor a bad plan, a missing file and a teleporter with nowhere to go, on purpose.
	AddExpectedMessage(TEXT("is not a floor plan character"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 0);
	AddExpectedMessage(TEXT("Could not read the floor plan file"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 0);
	AddExpectedMessage(TEXT("has nowhere to go"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 0);

	const FString PlanOne =
		TEXT("#,#,#,#,#,#,#\n")
		TEXT("#,S,.,P1,.,T2,#\n")
		TEXT("#,.,.,.,.,X,#\n")
		TEXT("#,#,#,#,#,#,#\n");
	const FString PlanTwo =
		TEXT("#,#,#,#,#,#,#,#,#\n")
		TEXT("#,S,.,.,.,.,.,X,#\n")
		TEXT("#,.,.,E1,.,.,.,.,#\n")
		TEXT("#,.,.,.,.,.,.,.,#\n")
		TEXT("#,#,#,#,#,#,#,#,#\n");

	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);

	ARoomLevelActor* Rooms = World->SpawnActor<ARoomLevelActor>(FVector(1000.0, 2000.0, 50.0), FRotator::ZeroRotator);
	TestNotNull(TEXT("The Room Level can be made"), Rooms);
	if (Rooms)
	{
		// The tag that says which layout is showing.
		int32 TagCount = 0;
		const FString Generated = AreaTagOf(Rooms, &TagCount);
		TestTrue(TEXT("A generated level names its layout in a tag"), TagCount == 1 && Generated.StartsWith(TEXT("tracker_area:layout_")));
		Rooms->GenerateLevel();
		TestEqual(TEXT("Building the same level again keeps the name"), AreaTagOf(Rooms, &TagCount), Generated);
		TestEqual(TEXT("and there is still only one such tag"), TagCount, 1);
		Rooms->Seed += 1;
		Rooms->GenerateLevel();
		const FString Reseeded = AreaTagOf(Rooms, &TagCount);
		TestTrue(TEXT("Another seed is another layout, with another name"), TagCount == 1 && Reseeded != Generated);

		TestTrue(TEXT("A floor plan given as text is built"), Rooms->BuildFromFloorPlanText(PlanOne));
		const FString First = AreaTagOf(Rooms, &TagCount);
		TestTrue(TEXT("and has a name of its own"), TagCount == 1 && First != Reseeded && First != Generated);
		const URoomLayout* Layout = Rooms->GetLayout();
		// Each line of a plan is one step along X, and each column one step along Y.
		TestTrue(TEXT("The level is the size of the plan"), Layout && Layout->GetWidth() == 4 && Layout->GetHeight() == 7);
		TestTrue(TEXT("The text is kept and switched on"), Rooms->bUseFloorPlan && Rooms->FloorPlanText == PlanOne && Rooms->FloorPlan == nullptr);

		TestFalse(TEXT("A plan with a mistake is refused"), Rooms->BuildFromFloorPlanText(TEXT("###\n#q#\n###")));
		TestFalse(TEXT("with the reason kept for the Details panel"), Rooms->FloorPlanProblem.IsEmpty());
		TestTrue(TEXT("and the level stays as it was"), Rooms->GetLayout() && Rooms->GetLayout()->GetHeight() == 7 && Rooms->FloorPlanText == PlanOne && AreaTagOf(Rooms) == First);

		// The roof is marked so the Player Tracker can lift it off during playback.
		TArray<UInstancedStaticMeshComponent*> Pieces;
		Rooms->GetComponents(Pieces);
		int32 Marked = 0;
		bool bRoofMarked = false;
		for (const UInstancedStaticMeshComponent* Piece : Pieces)
		{
			if (Piece->ComponentHasTag(TEXT("hide_in_playback")))
			{
				++Marked;
				bRoofMarked |= Piece->GetName() == TEXT("RoofInstances");
			}
		}
		TestTrue(TEXT("Only the roof is marked to hide in playback"), Marked == 1 && bRoofMarked);

		// Places. The actor is at (1000, 2000, 50) and tiles are 100 across.
		Layout = Rooms->GetLayout();
		TestTrue(TEXT("A tile's place in the world allows for where the actor is"), Rooms->GetTileWorldLocation(FIntPoint(2, 3)).Equals(FVector(1200, 2300, 50)));
		FIntPoint Tile(-9, -9);
		TestTrue(TEXT("A place in the level gives its tile"), Rooms->GetTileAtWorldLocation(FVector(1210, 2090, 50), Tile) && Tile == FIntPoint(2, 1));
		TestFalse(TEXT("A place outside the level does not"), Rooms->GetTileAtWorldLocation(FVector(-5000, 0, 0), Tile));
		if (Layout)
		{
			const FTransform Start = Rooms->GetPlayerStartTransform();
			TestTrue(TEXT("The player starts 100 above the start tile"), Start.GetLocation().Equals(Rooms->GetTileWorldLocation(Layout->StartTile) + FVector(0, 0, 100)));
			TestTrue(TEXT("The start is in a room"), Rooms->GetRoomAtWorldLocation(Rooms->GetTileWorldLocation(Layout->StartTile)) >= 0);
			TestEqual(TEXT("A wall is in no room"), Rooms->GetRoomAtWorldLocation(Rooms->GetTileWorldLocation(FIntPoint(0, 0))), (int32)INDEX_NONE);
			TestEqual(TEXT("nor is anywhere outside"), Rooms->GetRoomAtWorldLocation(FVector(-5000, 0, 0)), (int32)INDEX_NONE);
			const FVector RoomMiddle = Rooms->GetRoomWorldLocation(0);
			TestTrue(TEXT("A room's place is inside the level"), Rooms->GetTileAtWorldLocation(RoomMiddle, Tile) && Layout->IsWalkable(Tile));
		}
		const TArray<FRoomSpawnPoint> Points = Rooms->GetSpawnPoints();
		TestEqual(TEXT("The plan's pickup and teleporter are listed"), Points.Num(), 2);
		for (int32 Index = 0; Index < Points.Num(); ++Index)
		{
			const FVector Where = Rooms->GetSpawnPointWorldLocation(Index);
			const FVector TileAt = Rooms->GetTileWorldLocation(Points[Index].Tile);
			TestTrue(TEXT("Each is placed over its tile"), FMath::IsNearlyEqual(Where.X, TileAt.X, 0.01) && FMath::IsNearlyEqual(Where.Y, TileAt.Y, 0.01));
		}
		const bool bKinds = Points.ContainsByPredicate([](const FRoomSpawnPoint& P) { return P.Kind == ERoomSpawnKind::Pickup && P.Number == 1; })
			&& Points.ContainsByPredicate([](const FRoomSpawnPoint& P) { return P.Kind == ERoomSpawnKind::Teleport && P.Number == 2; });
		TestTrue(TEXT("with their kinds and numbers"), bKinds);
		TestEqual(TEXT("Doorways are counted"), Rooms->GetNumDoorways(), Rooms->GetDoorways().Num());
		TestEqual(TEXT("This plan has no windows"), Rooms->GetWindows().Num(), 0);

		// Settings handed on to the generator.
		Rooms->NumberOfRooms = 4;
		Rooms->CorridorWidth = 3;
		Rooms->ExtraConnections = 2;
		const FRoomGenerationSettings Settings = Rooms->GetGenerationSettings();
		TestTrue(TEXT("The generator is given the actor's settings"), Settings.NumberOfRooms == 4 && Settings.CorridorWidth == 3 && Settings.ExtraConnections == 2
			&& Settings.MinRoomSize == Rooms->MinRoomSize && Settings.MaxRoomSize == Rooms->MaxRoomSize && Settings.DoorWidth == Rooms->DoorWidth);
		Rooms->SetShowStartAndEndMarkers(false);
		TestFalse(TEXT("The start and end markers can be switched off"), Rooms->bShowStartAndEndMarkers);
		Rooms->SetShowStartAndEndMarkers(true);
		TestTrue(TEXT("and on"), Rooms->bShowStartAndEndMarkers);

		// Files.
		TestTrue(TEXT("With no name the file is FloorPlan.csv in Saved/Rooms"), ARoomLevelActor::GetFloorPlanFilePath(TEXT(" ")).EndsWith(TEXT("Saved/Rooms/FloorPlan.csv")));
		TestTrue(TEXT("A plain name gets .csv"), ARoomLevelActor::GetFloorPlanFilePath(TEXT("Mine")).EndsWith(TEXT("Saved/Rooms/Mine.csv")));
		TestTrue(TEXT("A sub-folder and an ending of its own are kept"), ARoomLevelActor::GetFloorPlanFilePath(TEXT("Week3/Mine.txt")).EndsWith(TEXT("Saved/Rooms/Week3/Mine.txt")));
		FString FullPath;
		TestTrue(TEXT("The level can be written to a file"), Rooms->ExportFloorPlan(TEXT("AutomationTest_RoomsMore"), FullPath));
		TestTrue(TEXT("which is then there"), FullPath.EndsWith(TEXT("AutomationTest_RoomsMore.csv")) && IFileManager::Get().FileExists(*FullPath));
		const FString Written = Rooms->GetLayout() ? Rooms->GetLayout()->ToFloorPlanText() : FString();
		TestTrue(TEXT("Another plan replaces it"), Rooms->BuildFromFloorPlanText(PlanTwo) && Rooms->GetLayout()->GetHeight() == 9);
		const FString Second = AreaTagOf(Rooms);
		TestTrue(TEXT("with another name"), Second != First);
		TestTrue(TEXT("The file reads back"), Rooms->LoadFloorPlan(TEXT("AutomationTest_RoomsMore")));
		TestTrue(TEXT("to the level that was written"), Rooms->GetLayout() && Rooms->GetLayout()->ToFloorPlanText() == Written);
		IFileManager::Get().Delete(*FullPath, false, true, true);
		TestFalse(TEXT("A file that is not there cannot be read"), Rooms->LoadFloorPlan(TEXT("AutomationTest_NoSuchPlan")));
		TestFalse(TEXT("and the reason is kept"), Rooms->FloorPlanProblem.IsEmpty());

		// Teleporters.
		Rooms->TeleportLevelPrefix = TEXT("Stage");
		TestEqual(TEXT("A teleporter's level is the prefix and its number"), Rooms->GetTeleportLevelName(3), FString(TEXT("Stage3")));
		Rooms->TeleportLevelPrefix = TEXT("AutomationTest_NoSuchPlace_");
		TestNull(TEXT("A teleporter with no plan listed has no plan"), Rooms->FindTeleportFloorPlan(2));
		TestFalse(TEXT("and with no map of that name either goes nowhere"), Rooms->TeleportToLevel(2));

		URoomFloorPlan* Plan = NewObject<URoomFloorPlan>(GetTransientPackage(), TEXT("AutomationPlan_2"));
		Plan->Text = PlanTwo;
		Rooms->TeleportFloorPlans = { nullptr, Plan };
		TestTrue(TEXT("Teleport Floor Plans gives teleporter 2 its plan"), Rooms->FindTeleportFloorPlan(2) == Plan);
		TestNull(TEXT("An empty entry gives none"), Rooms->FindTeleportFloorPlan(1));
		TestNull(TEXT("nor does a number off the end"), Rooms->FindTeleportFloorPlan(5));

		Rooms->GoToFloorPlan(nullptr);
		TestTrue(TEXT("Going to no plan changes nothing"), Rooms->FloorPlan == nullptr);
		TestTrue(TEXT("Taking the teleporter is accepted"), Rooms->TeleportToLevel(2));
		TestTrue(TEXT("but the level is not rebuilt under the player's feet"), Rooms->FloorPlan == nullptr);
		World->GetTimerManager().Tick(0.1f);
		World->GetTimerManager().Tick(0.1f);
		TestTrue(TEXT("It changes a moment later"), Rooms->FloorPlan == Plan);
		TestTrue(TEXT("to the plan's layout"), Rooms->GetLayout() && Rooms->GetLayout()->GetWidth() == 5 && Rooms->GetLayout()->GetHeight() == 9);
		TestEqual(TEXT("The layout is now named after the plan"), AreaTagOf(Rooms, &TagCount), FString(TEXT("tracker_area:AutomationPlan_2")));
		TestEqual(TEXT("with still only one such tag"), TagCount, 1);
		Rooms->TeleportLevelPrefix.Reset();
		TestEqual(TEXT("With no prefix the next level is named after the plan in use"), Rooms->GetTeleportLevelName(3), FString(TEXT("AutomationPlan_3")));
		Rooms->MovePlayersToStart();   // Nobody is playing: must simply do nothing.

		// A layout made by hand.
		URoomLayout* Custom = URoomLayout::CreateRoomLayout(Rooms, 12, 12);
		FString Error;
		TestTrue(TEXT("A layout can be made by hand"), Custom->FromFloorPlanText(TEXT("#####\n#S.X#\n#####"), Error));
		Rooms->SetLayout(nullptr);
		TestTrue(TEXT("Setting no layout changes nothing"), Rooms->GetLayout() && Rooms->GetLayout()->GetHeight() == 9);
		Rooms->SetLayout(Custom);
		TestTrue(TEXT("Set Layout shows the layout given"), Rooms->GetLayout() == Custom && !Rooms->bGenerateAutomatically);
		const FString ByHand = AreaTagOf(Rooms, &TagCount);
		TestTrue(TEXT("and names it by what is in it"), TagCount == 1 && ByHand.StartsWith(TEXT("tracker_area:custom_")));
		URoomLayout* Another = URoomLayout::CreateRoomLayout(Rooms, 12, 12);
		Another->FromFloorPlanText(TEXT("######\n#S..X#\n######"), Error);
		Rooms->SetLayout(Another);
		TestTrue(TEXT("A different layout gets a different name"), AreaTagOf(Rooms) != ByHand);
		Rooms->SetLayout(Custom);
		TestEqual(TEXT("and the first one its old name back"), AreaTagOf(Rooms), ByHand);

		// A new seed goes back to a generated level.
		Rooms->bGenerateAutomatically = true;
		Rooms->RandomizeSeed();
		TestTrue(TEXT("Randomize Seed drops the floor plan"), !Rooms->bUseFloorPlan && Rooms->FloorPlan == nullptr);
	}

	// A teleporter on its own.
	ARoomTeleporter* Teleporter = World->SpawnActor<ARoomTeleporter>();
	TestNotNull(TEXT("A teleporter can be made"), Teleporter);
	if (Teleporter)
	{
		Teleporter->Number = 6;
		Teleporter->UpdateTeleporter();
		Teleporter->UseTeleporter(nullptr);   // Nobody stepping on it: must simply do nothing.
		TestEqual(TEXT("It keeps its number"), Teleporter->Number, 6);
	}

	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

// ---------------------------------------------------------------------------------------------------------
// Showing an earlier layout again for a replay, and putting the level back after.

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRoomReplayTest, "Maze.Rooms.Replay", MoreRoomTestFlags)
bool FRoomReplayTest::RunTest(const FString&)
{
	const FString PlanA =
		TEXT("#,#,#,#,#,#,#\n")
		TEXT("#,S,.,P1,.,.,#\n")
		TEXT("#,.,.,P1,.,X,#\n")
		TEXT("#,#,#,#,#,#,#\n");
	const FString PlanB =
		TEXT("#,#,#,#,#,#,#,#,#\n")
		TEXT("#,S,.,.,.,.,.,X,#\n")
		TEXT("#,.,.,P1,.,.,.,.,#\n")
		TEXT("#,#,#,#,#,#,#,#,#\n");
	const FString PlanC =
		TEXT("#,#,#,#,#\n")
		TEXT("#,S,.,X,#\n")
		TEXT("#,#,#,#,#\n");

	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);

	ARoomLevelActor* Rooms = World->SpawnActor<ARoomLevelActor>();
	TestNotNull(TEXT("The Room Level can be made"), Rooms);
	if (Rooms)
	{
		Rooms->bShowMap = false;
		Rooms->bUseMazeCharacter = false;
		Rooms->PickupClasses = { AMazePickup::StaticClass() };
		Rooms->DispatchBeginPlay();   // Doors and pickups are only made once the game has begun.

		TestTrue(TEXT("The first plan is built"), Rooms->BuildFromFloorPlanText(PlanA));
		const FString AreaA = AreaTagOf(Rooms).RightChop(13);
		TestEqual(TEXT("with its two pickups"), Rooms->GetSpawnedPickupsAndEnemies().Num(), 2);
		TestTrue(TEXT("The second plan is built"), Rooms->BuildFromFloorPlanText(PlanB));
		const FString AreaB = AreaTagOf(Rooms).RightChop(13);
		TestTrue(TEXT("Each has a name"), !AreaA.IsEmpty() && !AreaB.IsEmpty() && AreaA != AreaB);
		const TArray<AActor*> Made = Rooms->GetSpawnedPickupsAndEnemies();
		TestEqual(TEXT("The second plan's pickup is in the level"), Made.Num(), 1);
		AMazePickup* Pickup = Made.Num() == 1 ? Cast<AMazePickup>(Made[0]) : nullptr;
		TestNotNull(TEXT("and is a pickup"), Pickup);
		const URoomLayout* LayoutB = Rooms->GetLayout();

		TestTrue(TEXT("With no replay going, putting back is nothing to do"), Rooms->ShowTrackerArea(FString()) && !Rooms->IsShowingTrackerArea());
		TestFalse(TEXT("A layout never shown and no plan of that name cannot be shown"), Rooms->ShowTrackerArea(TEXT("NoSuchLayout")));
		TestTrue(TEXT("and nothing changes"), !Rooms->IsShowingTrackerArea() && Rooms->GetLayout() == LayoutB && Rooms->GetSpawnedPickupsAndEnemies().Num() == 1);

		// Back to the first layout for a replay.
		TestTrue(TEXT("A layout shown earlier can be shown again"), Rooms->ShowTrackerArea(AreaA));
		TestTrue(TEXT("The level is that layout"), Rooms->IsShowingTrackerArea() && Rooms->GetLayout() && Rooms->GetLayout()->GetWidth() == 4 && Rooms->GetLayout()->GetHeight() == 7);
		int32 TagCount = 0;
		TestTrue(TEXT("and says so in its tag"), AreaTagOf(Rooms, &TagCount) == TEXT("tracker_area:") + AreaA && TagCount == 1);
		TestEqual(TEXT("No pickups are made for a replay"), Rooms->GetSpawnedPickupsAndEnemies().Num(), 0);
		TestTrue(TEXT("The pickup that was there is put aside, not destroyed"), IsValid(Pickup) && Pickup->IsHidden() && !Pickup->GetActorEnableCollision() && !Pickup->IsPickedUp());
		TestTrue(TEXT("The floor plan in use is not changed"), Rooms->FloorPlanText == PlanB);
		TestTrue(TEXT("Teleporters do nothing during a replay"), Rooms->TeleportToLevel(2));
		World->GetTimerManager().Tick(0.1f);
		TestTrue(TEXT("so the layout stays"), Rooms->IsShowingTrackerArea() && Rooms->GetLayout()->GetHeight() == 7);
		TestFalse(TEXT("An unknown layout is still refused"), Rooms->ShowTrackerArea(TEXT("NoSuchLayout")));
		TestTrue(TEXT("and the replay's layout stays"), Rooms->GetLayout()->GetHeight() == 7);
		TestTrue(TEXT("Another known layout can follow"), Rooms->ShowTrackerArea(AreaB) && Rooms->GetLayout()->GetHeight() == 9 && Rooms->GetSpawnedPickupsAndEnemies().Num() == 0);
		TestTrue(TEXT("and the first again"), Rooms->ShowTrackerArea(AreaA) && Rooms->GetLayout()->GetHeight() == 7);

		// The replay is over.
		TestTrue(TEXT("An empty name puts the level back"), Rooms->ShowTrackerArea(FString()) && !Rooms->IsShowingTrackerArea());
		TestTrue(TEXT("to the very layout it had"), Rooms->GetLayout() == LayoutB);
		TestEqual(TEXT("with its name"), AreaTagOf(Rooms, &TagCount), TEXT("tracker_area:") + AreaB);
		TestEqual(TEXT("and one tag"), TagCount, 1);
		const TArray<AActor*> Back = Rooms->GetSpawnedPickupsAndEnemies();
		TestTrue(TEXT("The same pickup is back, not a new one"), Back.Num() == 1 && Back[0] == Pickup);
		TestTrue(TEXT("in sight and solid again"), IsValid(Pickup) && !Pickup->IsHidden() && Pickup->GetActorEnableCollision());

		// A pickup already taken stays taken through a replay.
		if (Pickup)
		{
			Pickup->bDestroyWhenPickedUp = false;
			Pickup->PickUp(Rooms);
			TestTrue(TEXT("A pickup that has been taken is out of sight"), Pickup->IsPickedUp() && Pickup->IsHidden());
			Rooms->ShowTrackerArea(AreaA);
			Rooms->ShowTrackerArea(FString());
			TestTrue(TEXT("and still is after a replay"), IsValid(Pickup) && Pickup->IsPickedUp() && Pickup->IsHidden() && !Pickup->GetActorEnableCollision());
		}

		// A layout not seen in this game, but there is a floor plan with that name.
		URoomFloorPlan* Plan = NewObject<URoomFloorPlan>(GetTransientPackage(), TEXT("AutomationPlan_Replay"));
		Plan->Text = PlanC;
		Rooms->TeleportFloorPlans = { Plan };
		TestTrue(TEXT("A floor plan can be shown by its name"), Rooms->ShowTrackerArea(TEXT("AutomationPlan_Replay")) && Rooms->GetLayout()->GetWidth() == 3 && Rooms->GetLayout()->GetHeight() == 5);
		TestTrue(TEXT("without becoming the plan in use"), Rooms->FloorPlan == nullptr && Rooms->FloorPlanText == PlanB);
		Rooms->ShowTrackerArea(FString());
		TestTrue(TEXT("and the level goes back after"), Rooms->GetLayout() == LayoutB);

		// Going on with the game afterwards names layouts as before.
		TestTrue(TEXT("After a replay a new plan builds as usual"), Rooms->BuildFromFloorPlanText(PlanA) && AreaTagOf(Rooms) == TEXT("tracker_area:") + AreaA);
		TestEqual(TEXT("with its own pickups"), Rooms->GetSpawnedPickupsAndEnemies().Num(), 2);
	}

	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRoomFloorsTest, "Maze.Rooms.Floors", MoreRoomTestFlags)
bool FRoomFloorsTest::RunTest(const FString& Parameters)
{
	// The enemy in the plan is deliberately left without a class, which the level reports in the log.
	AddExpectedMessage(TEXT("nothing is set for them"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 0);
	// Its two floors have no stairs between them, which is reported too.
	AddExpectedMessage(TEXT("cannot be reached from the start"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 0);

	// Two floors on one sheet. The top line of each is furthest along +X, and column A is Y = 0 on both.
	const TCHAR* const TwoFloors =
		TEXT("#,#,#,#,#,#,#\n")
		TEXT("#,S,.,#,.,.,#\n")
		TEXT("#,.,.,D,.,.,#\n")
		TEXT("#,.,.,#,.,E1,#\n")
		TEXT("#,#,#,#,#,#,#\n")
		TEXT("FLOOR\n")
		TEXT("#,#,#,#,#,#,#\n")
		TEXT("#,.,.,#,.,X,#\n")
		TEXT("#,.,.,D,O,.,#\n")
		TEXT("#,.,.,#,.,P1,#\n")
		TEXT("#,#,#,#,#,#,#\n");

	FString Error;
	URoomLayout* Plan = URoomLayout::CreateRoomLayout(nullptr, 1, 1);
	TestTrue(TEXT("a plan with two floors loads"), Plan->FromFloorPlanText(TwoFloors, Error));
	TestEqual(TEXT("it has two floors"), Plan->GetNumFloors(), 2);
	URoomLayout* Upper = Plan->GetFloor(1);
	TestTrue(TEXT("floor 0 is the layout itself, and there is no floor 2"), Plan->GetFloor(0) == Plan && Upper && Upper != Plan && Plan->GetFloor(2) == nullptr);
	if (!Upper)
	{
		return false;
	}
	TestTrue(TEXT("both floors are the same size"), Upper->GetWidth() == Plan->GetWidth() && Upper->GetHeight() == Plan->GetHeight() && Plan->GetWidth() == 5 && Plan->GetHeight() == 7);
	TestTrue(TEXT("O is a hole: not floor, not wall"), Upper->GetTile(FIntPoint(2, 4)) == ERoomTile::Hole && !Upper->IsWalkable(FIntPoint(2, 4)) && !Upper->IsWall(FIntPoint(2, 4)));
	TestTrue(TEXT("the ground floor has floor under the hole"), Plan->GetTile(FIntPoint(2, 4)) == ERoomTile::Room);
	TestTrue(TEXT("the start is downstairs"), Plan->StartFloor == 0 && Plan->StartTile == FIntPoint(3, 1) && Plan->HasStart());
	TestTrue(TEXT("the end is upstairs"), Plan->EndFloor == 1 && Plan->EndTile == FIntPoint(3, 5) && Plan->HasEnd());
	TestTrue(TEXT("each floor has its own doorway"), Plan->GetDoorways().Num() == 1 && Upper->GetDoorways().Num() == 1);
	TestTrue(TEXT("and its own pickups and enemies"), Plan->GetSpawnPoints().Num() == 1 && Plan->GetSpawnPoints()[0].Kind == ERoomSpawnKind::Enemy
		&& Upper->GetSpawnPoints().Num() == 1 && Upper->GetSpawnPoints()[0].Kind == ERoomSpawnKind::Pickup && Upper->GetSpawnPoints()[0].Tile == FIntPoint(1, 5));

	// The slab leaves the hole open; the roof covers it.
	const auto Covers = [](const TArray<FRoomRect>& Rects, FIntPoint Tile)
	{
		for (const FRoomRect& Rect : Rects)
		{
			if (Tile.X >= Rect.Min.X && Tile.Y >= Rect.Min.Y && Tile.X < Rect.Min.X + Rect.Size.X && Tile.Y < Rect.Min.Y + Rect.Size.Y)
			{
				return true;
			}
		}
		return false;
	};
	TestTrue(TEXT("no slab over the hole"), !Covers(Upper->GetSlabRects(), FIntPoint(2, 4)) && Covers(Upper->GetSlabRects(), FIntPoint(2, 5)) && Covers(Upper->GetSlabRects(), FIntPoint(0, 0)));
	TestTrue(TEXT("no floor in the hole either"), !Covers(Upper->GetFloorRects(), FIntPoint(2, 4)));
	TestTrue(TEXT("the roof covers the hole"), Covers(Upper->GetRoofRects(), FIntPoint(2, 4)));
	TestEqual(TEXT("the floor above covers all of the floor below"), Plan->GetOpenRoofRects(Upper).Num(), 0);

	// A floor drawn further along the sheet stays where it was drawn, instead of sliding to the corner.
	URoomLayout* Offset = URoomLayout::CreateRoomLayout(nullptr, 1, 1);
	TestTrue(TEXT("a small upper floor loads"), Offset->FromFloorPlanText(TEXT("#,#,#,#,#\n#,.,.,.,#\n#,.,.,.,#\n#,#,#,#,#\nFLOOR 2\n,,#,#,#\n,,#,.,#\n,,#,#,#\n"), Error));
	if (URoomLayout* Small = Offset->GetFloor(1))
	{
		TestTrue(TEXT("it is as big as the ground floor"), Small->GetWidth() == 4 && Small->GetHeight() == 5);
		TestTrue(TEXT("and stands over the same cells"), Small->GetTile(FIntPoint(2, 3)) == ERoomTile::Room && Small->GetTile(FIntPoint(2, 1)) == ERoomTile::Solid && Small->GetNumWalkableTiles() == 1);
		TestTrue(TEXT("the ground floor needs a roof where nothing is above it"), Covers(Offset->GetOpenRoofRects(Small), FIntPoint(2, 1)) && !Covers(Offset->GetOpenRoofRects(Small), FIntPoint(2, 3)));
	}
	else
	{
		AddError(TEXT("the small upper floor is missing"));
	}

	// Saved and loaded again, it is the same level.
	const FString Csv = Plan->ToFloorPlanCsv();
	TestTrue(TEXT("the saved sheet has a FLOOR row and an O"), Csv.Contains(TEXT("FLOOR 2")) && Csv.Contains(TEXT(",O,")));
	URoomLayout* Again = URoomLayout::CreateRoomLayout(nullptr, 1, 1);
	TestTrue(TEXT("the saved sheet loads"), Again->FromFloorPlanText(Csv, Error));
	TestTrue(TEXT("and is the same"), Again->GetNumFloors() == 2 && Again->GetFloor(1) && Again->GetFloor(1)->GetTile(FIntPoint(2, 4)) == ERoomTile::Hole
		&& Again->EndFloor == 1 && Again->EndTile == Plan->EndTile && Again->StartFloor == 0 && Again->StartTile == Plan->StartTile
		&& Again->GetFloor(1)->GetSpawnPoints().Num() == 1 && Again->GetFloor(1)->GetNumWalkableTiles() == Upper->GetNumWalkableTiles());
	URoomLayout* Copy = URoomLayout::CreateRoomLayout(nullptr, 1, 1);
	Copy->CopyFrom(Plan);
	TestTrue(TEXT("a copy has its own floors"), Copy->GetNumFloors() == 2 && Copy->GetFloor(1) != Upper && Copy->GetFloor(1)->GetTile(FIntPoint(2, 4)) == ERoomTile::Hole && Copy->EndFloor == 1);

	// Plain text plans can have floors too.
	TestTrue(TEXT("a text plan with floors loads"), Again->FromFloorPlanText(TEXT("#####\n#S..#\n#####\nFLOOR\n#####\n#.O.#\n#####\n"), Error));
	TestTrue(TEXT("and has its hole"), Again->GetNumFloors() == 2 && Again->GetFloor(1)->GetTile(FIntPoint(1, 2)) == ERoomTile::Hole);
	TestTrue(TEXT("its text has the floor in it"), Again->ToFloorPlanText().Contains(TEXT("FLOOR")) && Again->ToFloorPlanText().Contains(TEXT("O")));

	// One floor is still one floor, and a hole in the ground is just floor.
	TestTrue(TEXT("a one floor plan loads"), Again->FromFloorPlanText(TEXT("#,#,#,#\n#,S,O,#\n#,.,.,#\n#,#,#,#\n"), Error));
	TestTrue(TEXT("with one floor and no hole"), Again->GetNumFloors() == 1 && Again->GetTile(FIntPoint(2, 2)) == ERoomTile::Room);
	TestTrue(TEXT("FLOOR above the first floor is allowed"), Again->FromFloorPlanText(TEXT("FLOOR 1\n#,#,#,#\n#,S,.,#\n#,.,.,#\n#,#,#,#\n"), Error) && Again->GetNumFloors() == 1);
	TestTrue(TEXT("a note that only mentions a floor is not a FLOOR row"), Again->FromFloorPlanText(TEXT("#,#,#,#,,\n#,S,.,#,,\n#,.,.,#,,floor is .\n#,#,#,#,,\n"), Error) && Again->GetNumFloors() == 1);

	// Mistakes are refused, and say which floor.
	TestFalse(TEXT("a start on each floor is refused"), Again->FromFloorPlanText(TEXT("#,#,#\n#,S,#\n#,#,#\nFLOOR\n#,#,#\n#,S,#\n#,#,#\n"), Error));
	TestTrue(TEXT("and says why"), Error.Contains(TEXT("more than one")));
	TestFalse(TEXT("an empty floor is refused"), Again->FromFloorPlanText(TEXT("#,#,#\n#,S,#\n#,#,#\nFLOOR\nFLOOR\n#,#,#\n#,.,#\n#,#,#\n"), Error));
	TestTrue(TEXT("and says which"), Error.Contains(TEXT("Floor 2")));
	TestFalse(TEXT("a floor with nothing to stand on is refused"), Again->FromFloorPlanText(TEXT("#,#,#\n#,S,#\n#,#,#\nFLOOR\n#,#,#\n#,O,#\n#,#,#\n"), Error));
	TestTrue(TEXT("and says which"), Error.Contains(TEXT("Floor 2")));
	TestFalse(TEXT("a typing mistake upstairs is refused"), Again->FromFloorPlanText(TEXT("#,#,#\n#,S,#\n#,#,#\nFLOOR\n#,#,#\n#,Q,#\n#,.,#\n#,#,#\n"), Error));
	TestTrue(TEXT("and names the cell on the sheet"), Error.Contains(TEXT("Floor 2")) && Error.Contains(TEXT("B6")));
	TestTrue(TEXT("a bad plan leaves the old one alone"), Again->GetNumFloors() == 1 && Again->GetNumWalkableTiles() > 0);

	// ---- Built by a Room Level.
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);
	ARoomLevelActor* Rooms = World->SpawnActor<ARoomLevelActor>(FVector(1000.0, 2000.0, 50.0), FRotator::ZeroRotator);
	TestNotNull(TEXT("actor spawned"), Rooms);
	if (Rooms && Rooms->BuildFromFloorPlanText(TwoFloors) && Rooms->GetLayout() && Rooms->GetLayout()->GetNumFloors() == 2)
	{
		const URoomLayout* Layout = Rooms->GetLayout();
		const URoomLayout* Above = Layout->GetFloor(1);
		const float Step = Rooms->WallHeight + 20.f;   // One wall and one slab.
		TestTrue(TEXT("with no stairs, upstairs cannot be reached, and it says so"), Rooms->FloorPlanProblem.Contains(TEXT("cannot be reached from the start")));
		TestEqual(TEXT("two floors"), Rooms->GetNumFloors(), 2);
		TestEqual(TEXT("the ground floor is at 0"), Rooms->GetFloorHeight(0), 0.f);
		TestEqual(TEXT("the next is one wall and one slab up"), Rooms->GetFloorHeight(1), Step);

		const auto FindParts = [Rooms](const TCHAR* Name)
		{
			TArray<UInstancedStaticMeshComponent*> Parts;
			Rooms->GetComponents<UInstancedStaticMeshComponent>(Parts);
			for (UInstancedStaticMeshComponent* Part : Parts)
			{
				if (Part->GetName() == Name)
				{
					return Part;
				}
			}
			return (UInstancedStaticMeshComponent*)nullptr;
		};
		UInstancedStaticMeshComponent* Walls = FindParts(TEXT("WallInstances"));
		UInstancedStaticMeshComponent* Floors = FindParts(TEXT("FloorInstances"));
		UInstancedStaticMeshComponent* Roof = FindParts(TEXT("RoofInstances"));
		// The upper floor has parts of its own, raised to its height, which playback can hide.
		UInstancedStaticMeshComponent* UpperWalls = FindParts(TEXT("WallInstances_Floor2"));
		UInstancedStaticMeshComponent* UpperFloors = FindParts(TEXT("FloorInstances_Floor2"));
		TestTrue(TEXT("the upper floor has its own parts"), UpperWalls && UpperFloors && Rooms->GetUpperFloorParts().Contains(UpperWalls) && Rooms->GetUpperFloorParts().Contains(UpperFloors));
		if (Walls && Floors && Roof && UpperWalls && UpperFloors)
		{
			TestTrue(TEXT("raised to its height"), FMath::IsNearlyEqual(UpperWalls->GetComponentLocation().Z, 50.0 + Step, 0.01) && FMath::IsNearlyEqual(UpperFloors->GetRelativeLocation().Z, Step, 0.01));
			TestTrue(TEXT("tagged for playback to hide when the ghost is below"), UpperWalls->ComponentHasTag(TEXT("hide_above_in_playback")) && UpperFloors->ComponentHasTag(TEXT("hide_above_in_playback"))
				&& !Walls->ComponentHasTag(TEXT("hide_above_in_playback")));
			TestTrue(TEXT("solid like the ground floor's"), UpperWalls->GetCollisionEnabled() == Walls->GetCollisionEnabled() && UpperFloors->GetCollisionProfileName() == Floors->GetCollisionProfileName());
			TestTrue(TEXT("Get Floor Parts finds them"), Rooms->GetFloorParts(Walls, 1) == UpperWalls && Rooms->GetFloorParts(Walls, 0) == Walls);
			TestEqual(TEXT("ground floor walls"), Walls->GetInstanceCount(), Layout->GetThinWallBoxes(0.25f).Num() + Layout->GetDoorways().Num());
			TestEqual(TEXT("upper floor walls"), UpperWalls->GetInstanceCount(), Above->GetThinWallBoxes(0.25f).Num() + Above->GetDoorways().Num());
			TestEqual(TEXT("ground floor slab"), Floors->GetInstanceCount(), Layout->GetSlabRects().Num());
			TestEqual(TEXT("upper floor slab"), UpperFloors->GetInstanceCount(), Above->GetSlabRects().Num());
			// How high does each piece stand? Half of them start at each level.
			const auto CountAtOrAbove = [Rooms](const UInstancedStaticMeshComponent* Parts, double Height)
			{
				int32 Count = 0;
				for (int32 Index = 0; Index < Parts->GetInstanceCount(); ++Index)
				{
					FTransform Piece;
					Parts->GetInstanceTransform(Index, Piece, true);
					Count += (Piece.GetLocation().Z - Rooms->GetActorLocation().Z) >= Height ? 1 : 0;
				}
				return Count;
			};
			TestEqual(TEXT("the upper slab is upstairs"), CountAtOrAbove(UpperFloors, Step - 25.0), Above->GetSlabRects().Num());
			TestEqual(TEXT("and the ground floor's is not"), CountAtOrAbove(Floors, Step - 25.0), 0);
			TestEqual(TEXT("no roof unless asked for"), Roof->GetInstanceCount(), 0);
			Rooms->bRoof = true;
			Rooms->OnConstruction(Rooms->GetActorTransform());
			TestEqual(TEXT("only the top floor needs a roof here"), Roof->GetInstanceCount(), Rooms->GetLayout()->GetFloor(1)->GetRoofRects().Num());
			TestEqual(TEXT("and it is above the top floor"), CountAtOrAbove(Roof, Step + Rooms->WallHeight - 1.0), Roof->GetInstanceCount());
			Rooms->bRoof = false;
			Rooms->OnConstruction(Rooms->GetActorTransform());
			TestTrue(TEXT("rebuilding uses the same parts again"), FindParts(TEXT("WallInstances_Floor2")) == UpperWalls && UpperWalls->GetInstanceCount() == Above->GetThinWallBoxes(0.25f).Num() + Above->GetDoorways().Num());
		}
		else
		{
			AddError(TEXT("the level's parts are missing"));
		}

		// Doorways, pickups and enemies are numbered through both floors, ground floor first.
		TestEqual(TEXT("two doorways in all"), Rooms->GetNumDoorways(), 2);
		TestTrue(TEXT("one on each floor"), Rooms->GetDoorwayFloor(0) == 0 && Rooms->GetDoorwayFloor(1) == 1);
		TestTrue(TEXT("the upper doorway is upstairs, straight above the lower one"),
			FMath::IsNearlyEqual(Rooms->GetDoorwayTransform(0).GetLocation().Z, 50.0, 0.01) && FMath::IsNearlyEqual(Rooms->GetDoorwayTransform(1).GetLocation().Z, 50.0 + Step, 0.01)
			&& FVector::DistXY(Rooms->GetDoorwayTransform(0).GetLocation(), Rooms->GetDoorwayTransform(1).GetLocation()) < 0.01);
		TestTrue(TEXT("both doorways have a size"), Rooms->GetDoorwaySize(1).Equals(Rooms->GetDoorwaySize(0)) && Rooms->GetDoorwaySize(1).Z > 0.0 && Rooms->GetDoorwaySize(2).IsZero());
		TestEqual(TEXT("two things to make"), Rooms->GetSpawnPoints().Num(), 2);
		TestTrue(TEXT("the enemy downstairs and the pickup upstairs"), Rooms->GetSpawnPointFloor(0) == 0 && Rooms->GetSpawnPointFloor(1) == 1
			&& FMath::IsNearlyEqual(Rooms->GetSpawnPointWorldLocation(0).Z, 50.0, 0.01) && FMath::IsNearlyEqual(Rooms->GetSpawnPointWorldLocation(1).Z, 50.0 + Step, 0.01));
		TestTrue(TEXT("a tile on a floor"), Rooms->GetFloorTileWorldLocation(1, FIntPoint(1, 5)).Equals(Rooms->GetSpawnPointWorldLocation(1), 0.01));
		TestTrue(TEXT("which floor a place is on"), Rooms->GetFloorAtWorldLocation(Rooms->GetActorLocation() + FVector(0.0, 0.0, 100.0)) == 0
			&& Rooms->GetFloorAtWorldLocation(Rooms->GetActorLocation() + FVector(0.0, 0.0, Step + 100.0)) == 1
			&& Rooms->GetFloorAtWorldLocation(Rooms->GetActorLocation() + FVector(0.0, 0.0, Step)) == 1
			&& Rooms->GetFloorAtWorldLocation(Rooms->GetActorLocation() + FVector(0.0, 0.0, 5000.0)) == 1);
		TestTrue(TEXT("the player starts downstairs"), FMath::IsNearlyEqual(Rooms->GetPlayerStartTransform().GetLocation().Z, 150.0, 0.01));

		// Doors and pickups are made on the floor they were drawn on.
		Rooms->DoorClass = ATargetPoint::StaticClass();
		Rooms->SpawnDoors();
		const TArray<AActor*> Doors = Rooms->GetSpawnedDoors();
		TestTrue(TEXT("a door on each floor"), Doors.Num() == 2 && Doors[0] && Doors[1]
			&& FMath::IsNearlyEqual(Doors[0]->GetActorLocation().Z, 50.0, 0.01) && FMath::IsNearlyEqual(Doors[1]->GetActorLocation().Z, 50.0 + Step, 0.01));
		Rooms->PickupClasses = { AMazePickup::StaticClass() };
		Rooms->SpawnPickupsAndEnemies();
		const TArray<AActor*> Made = Rooms->GetSpawnedPickupsAndEnemies();
		TestTrue(TEXT("the pickup is upstairs"), Made.Num() == 1 && FMath::IsNearlyEqual(Made[0]->GetActorLocation().Z, 50.0 + Step, 0.01));
	}
	else
	{
		AddError(TEXT("the Room Level did not build the two floor plan"));
	}

	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRoomStairsTest, "Maze.Rooms.Stairs", MoreRoomTestFlags)
bool FRoomStairsTest::RunTest(const FString& Parameters)
{
	// Stairs that are too short are built anyway and reported in the log.
	AddExpectedMessage(TEXT("too steep"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 0);

	// Four arrows climbing to the right. Upstairs is drawn as plain floor: the stairs open it for themselves.
	const TCHAR* const Upstairs =
		TEXT("FLOOR\n")
		TEXT("#,#,#,#,#,#,#,#,#\n")
		TEXT("#,.,.,.,.,.,.,X,#\n")
		TEXT("#,.,.,.,.,.,.,.,#\n")
		TEXT("#,.,.,.,.,.,.,.,#\n")
		TEXT("#,#,#,#,#,#,#,#,#\n");
	const FString WithStairs = FString(
		TEXT("#,#,#,#,#,#,#,#,#\n")
		TEXT("#,S,.,.,.,.,.,.,#\n")
		TEXT("#,.,>,>,>,>,.,.,#\n")
		TEXT("#,.,.,.,.,.,.,.,#\n")
		TEXT("#,#,#,#,#,#,#,#,#\n")) + Upstairs;

	FString Error;
	URoomLayout* Plan = URoomLayout::CreateRoomLayout(nullptr, 1, 1);
	TestTrue(TEXT("a plan with stairs loads"), Plan->FromFloorPlanText(WithStairs, Error));
	URoomLayout* Upper = Plan->GetFloor(1);
	if (!Upper)
	{
		AddError(TEXT("there is no upper floor"));
		return false;
	}
	TestEqual(TEXT("one flight"), Plan->GetStairs().Num(), 1);
	if (Plan->GetStairs().Num() == 1)
	{
		const FRoomStairs& Flight = Plan->GetStairs()[0];
		TestTrue(TEXT("from the first arrow, climbing +Y, four long"), Flight.Foot == FIntPoint(2, 2) && Flight.Direction == FIntPoint(0, 1) && Flight.Length == 4
			&& Flight.Top() == FIntPoint(2, 5) && Flight.Landing() == FIntPoint(2, 6));
	}
	TestTrue(TEXT("stairs are walkable and are stairs"), Plan->IsWalkable(FIntPoint(2, 3)) && URoomLayout::IsStairs(Plan->GetTile(FIntPoint(2, 3))) && !URoomLayout::IsStairs(Plan->GetTile(FIntPoint(2, 1))));
	bool bOpened = true;
	for (int32 Y = 2; Y <= 5; ++Y)
	{
		bOpened &= Upper->GetTile(FIntPoint(2, Y)) == ERoomTile::Hole;
	}
	TestTrue(TEXT("the floor above the stairs is opened"), bOpened && Upper->IsWalkable(FIntPoint(2, 6)) && Upper->IsWalkable(FIntPoint(2, 1)));
	TestEqual(TEXT("upstairs has no stairs of its own"), Upper->GetStairs().Num(), 0);
	TestEqual(TEXT("nothing to warn about"), Plan->GetPlanWarnings().Num(), 0);
	TestTrue(TEXT("upstairs can be reached"), Plan->IsWholeLevelReachable());
	TestTrue(TEXT("the cell a tile was drawn in"), Plan->GetCellName(FIntPoint(2, 2)) == TEXT("C3") && Upper->GetCellName(FIntPoint(3, 7)) == TEXT("H8"));

	// Saved and loaded again.
	const FString Csv = Plan->ToFloorPlanCsv();
	URoomLayout* Again = URoomLayout::CreateRoomLayout(nullptr, 1, 1);
	TestTrue(TEXT("the saved sheet has its arrows and loads"), Csv.Contains(TEXT(">,>,>,>")) && Again->FromFloorPlanText(Csv, Error));
	TestTrue(TEXT("and has the same stairs"), Again->GetStairs().Num() == 1 && Again->GetStairs()[0].Length == 4 && Again->GetNumFloors() == 2 && Again->IsWholeLevelReachable());

	// All four arrows, in a spreadsheet and in plain text.
	TestTrue(TEXT("the kinds of stairs know their way"), URoomLayout::GetStairsDirection(ERoomTile::StairsPlusX) == FIntPoint(1, 0) && URoomLayout::GetStairsDirection(ERoomTile::StairsMinusX) == FIntPoint(-1, 0)
		&& URoomLayout::GetStairsDirection(ERoomTile::StairsPlusY) == FIntPoint(0, 1) && URoomLayout::GetStairsDirection(ERoomTile::StairsMinusY) == FIntPoint(0, -1)
		&& URoomLayout::GetStairsDirection(ERoomTile::Room) == FIntPoint::ZeroValue);
	TestTrue(TEXT("v and < load"), Again->FromFloorPlanText(TEXT("#,#,#,#,#\n#,.,.,.,#\n#,v,.,<,#\n#,S,.,.,#\n#,#,#,#,#\nFLOOR\n#,#,#,#,#\n#,.,.,.,#\n#,.,.,.,#\n#,.,.,.,#\n#,#,#,#,#\n"), Error));
	TestTrue(TEXT("down the sheet is -X and left is -Y"), Again->GetStairs().Num() == 2 && Again->GetStairs()[0].Foot == FIntPoint(2, 1) && Again->GetStairs()[0].Direction == FIntPoint(-1, 0)
		&& Again->GetStairs()[1].Foot == FIntPoint(2, 3) && Again->GetStairs()[1].Direction == FIntPoint(0, -1));
	TestTrue(TEXT("^ loads from plain text"), Again->FromFloorPlanText(TEXT("#####\n#...#\n#S^.#\n#####\nFLOOR\n#####\n#...#\n#...#\n#####\n"), Error));
	TestTrue(TEXT("up the sheet is +X"), Again->GetStairs().Num() == 1 && Again->GetStairs()[0].Foot == FIntPoint(1, 2) && Again->GetStairs()[0].Direction == FIntPoint(1, 0)
		&& Again->GetFloor(1)->GetTile(FIntPoint(1, 2)) == ERoomTile::Hole && Again->ToFloorPlanText().Contains(TEXT("^")));
	// Two arrows side by side are two flights: wider stairs.
	TestTrue(TEXT("wide stairs load"), Again->FromFloorPlanText(TEXT("#,#,#,#,#,#\n#,S,>,>,.,#\n#,.,>,>,.,#\n#,#,#,#,#,#\nFLOOR\n#,#,#,#,#,#\n#,.,.,.,.,#\n#,.,.,.,.,#\n#,#,#,#,#,#\n"), Error));
	TestTrue(TEXT("as two flights of two"), Again->GetStairs().Num() == 2 && Again->GetStairs()[0].Length == 2 && Again->GetStairs()[1].Length == 2 && Again->GetPlanWarnings().Num() == 0);

	// Things that will not work are built anyway, and warned about.
	TestTrue(TEXT("stairs into a wall load"), Again->FromFloorPlanText(WithStairs.Replace(TEXT("#,.,.,.,.,.,.,.,#\n#,.,.,.,.,.,.,.,#\n#,#,#,#,#,#,#,#,#\n"), TEXT("#,.,.,.,.,.,#,#,#\n#,.,.,.,.,.,.,.,#\n#,#,#,#,#,#,#,#,#\n")), Error));
	TestTrue(TEXT("with a warning that names the cell"), Again->GetPlanWarnings().Num() == 1 && Again->GetPlanWarnings()[0].Contains(TEXT("step off")) && Again->GetPlanWarnings()[0].Contains(TEXT("C3")));
	TestFalse(TEXT("and upstairs cannot be reached"), Again->IsWholeLevelReachable());
	TestTrue(TEXT("stairs with one floor load"), Again->FromFloorPlanText(TEXT("#,#,#,#,#\n#,S,>,.,#\n#,.,.,.,#\n#,#,#,#,#\n"), Error));
	TestTrue(TEXT("as plain floor, with a warning"), Again->GetStairs().Num() == 0 && Again->GetTile(FIntPoint(2, 2)) == ERoomTile::Room
		&& Again->GetPlanWarnings().Num() == 1 && Again->GetPlanWarnings()[0].Contains(TEXT("only one floor")) && Again->GetPlanWarnings()[0].Contains(TEXT("C2")));
	TestTrue(TEXT("stairs on the top floor load"), Again->FromFloorPlanText(WithStairs.Replace(TEXT("#,.,.,.,.,.,.,X,#"), TEXT("#,.,.,.,.,<,.,X,#")), Error));
	TestTrue(TEXT("with a warning"), Again->GetFloor(1)->GetStairs().Num() == 0 && Again->GetPlanWarnings().Num() == 1 && Again->GetPlanWarnings()[0].Contains(TEXT("top floor")));
	TestTrue(TEXT("stairs straight out of a wall load"), Again->FromFloorPlanText(TEXT("#,#,#,#,#\n#,>,>,.,#\n#,S,.,.,#\n#,#,#,#,#\nFLOOR\n#,#,#,#,#\n#,.,.,.,#\n#,.,.,.,#\n#,#,#,#,#\n"), Error));
	TestTrue(TEXT("with a warning about the bottom"), Again->GetPlanWarnings().Num() == 1 && Again->GetPlanWarnings()[0].Contains(TEXT("step on from")));

	// Reaching things: no stairs means no way up, but a hole is a way down.
	TestTrue(TEXT("two floors with no stairs load"), Again->FromFloorPlanText(TEXT("#,#,#,#\n#,S,.,#\n#,.,.,#\n#,#,#,#\nFLOOR\n#,#,#,#\n#,.,.,#\n#,.,.,#\n#,#,#,#\n"), Error));
	TestFalse(TEXT("and upstairs cannot be reached"), Again->IsWholeLevelReachable());
	TestTrue(TEXT("starting upstairs with a hole loads"), Again->FromFloorPlanText(TEXT("#,#,#,#\n#,.,.,#\n#,.,.,#\n#,#,#,#\nFLOOR\n#,#,#,#\n#,S,.,#\n#,.,O,#\n#,#,#,#\n"), Error));
	TestTrue(TEXT("and downstairs can be reached by dropping"), Again->StartFloor == 1 && Again->IsWholeLevelReachable());

	// ---- Built by a Room Level.
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);
	ARoomLevelActor* Rooms = World->SpawnActor<ARoomLevelActor>(FVector(1000.0, 2000.0, 50.0), FRotator::ZeroRotator);
	const auto FindParts = [Rooms](const TCHAR* Name)
	{
		TArray<UInstancedStaticMeshComponent*> Parts;
		Rooms->GetComponents<UInstancedStaticMeshComponent>(Parts);
		for (UInstancedStaticMeshComponent* Part : Parts)
		{
			if (Part->GetName() == Name)
			{
				return Part;
			}
		}
		return (UInstancedStaticMeshComponent*)nullptr;
	};
	UInstancedStaticMeshComponent* Steps = Rooms ? FindParts(TEXT("StairInstances")) : nullptr;
	UInstancedStaticMeshComponent* Blockers = Rooms ? FindParts(TEXT("StairBlockers")) : nullptr;
	UInstancedStaticMeshComponent* Rails = nullptr;
	if (Rooms && Steps && Blockers && Rooms->BuildFromFloorPlanText(WithStairs) && (Rails = FindParts(TEXT("RailInstances_Floor2"))) != nullptr)
	{
		TestTrue(TEXT("the rails belong to the floor they stand on"), FMath::IsNearlyEqual(Rails->GetRelativeLocation().Z, Rooms->GetFloorHeight(1), 0.01) && Rails->ComponentHasTag(TEXT("hide_above_in_playback")));
		TestTrue(TEXT("no problem reported"), Rooms->FloorPlanProblem.IsEmpty());
		const double Rise = Rooms->GetFloorHeight(1);
		TestEqual(TEXT("sixteen steps of 20 climb 320"), Steps->GetInstanceCount(), 16);
		TestTrue(TEXT("steps are for looking at; the hidden parts are for walking on"), Steps->GetCollisionEnabled() == ECollisionEnabled::NoCollision
			&& Blockers->GetCollisionEnabled() != ECollisionEnabled::NoCollision && !Blockers->IsVisible());
		TestEqual(TEXT("a block under each step but the first, and one slope"), Blockers->GetInstanceCount(), 16);

		// The steps start on the ground floor and end level with the floor above.
		double Lowest = 1e9;
		double Highest = -1e9;
		for (int32 Index = 0; Index < Steps->GetInstanceCount(); ++Index)
		{
			FTransform Piece;
			Steps->GetInstanceTransform(Index, Piece, true);
			const double Bottom = Piece.GetLocation().Z - Piece.GetScale3D().Z * 50.0 - 50.0;   // A 100 cube, centred, in a level at 50.
			Lowest = FMath::Min(Lowest, Bottom);
			Highest = FMath::Max(Highest, Bottom + Piece.GetScale3D().Z * 100.0);
		}
		TestTrue(TEXT("from this floor to the next"), FMath::IsNearlyEqual(Lowest, 0.0, 0.1) && FMath::IsNearlyEqual(Highest, Rise, 0.1));

		// The slope is the one tilted piece, climbing towards +Y.
		int32 NumTilted = 0;
		FTransform Slope;
		for (int32 Index = 0; Index < Blockers->GetInstanceCount(); ++Index)
		{
			FTransform Piece;
			Blockers->GetInstanceTransform(Index, Piece, false);
			if (!Piece.Rotator().IsNearlyZero(0.1))
			{
				++NumTilted;
				Slope = Piece;
			}
		}
		TestEqual(TEXT("one slope"), NumTilted, 1);
		const FVector Uphill = Slope.GetRotation().GetForwardVector();
		TestTrue(TEXT("climbing +Y at the stairs' own angle"), FMath::IsNearlyEqual(FMath::RadiansToDegrees(FMath::Atan2(Uphill.Z, Uphill.Y)), FMath::RadiansToDegrees(FMath::Atan2(Rise, 400.0)), 0.1) && FMath::Abs(Uphill.X) < 0.001);
		// Its top face passes half a step above the foot of the stairs and half a step above the floor upstairs.
		const FVector Top = Slope.GetLocation() + Slope.GetRotation().GetUpVector() * (Slope.GetScale3D().Z * 50.0);
		const FVector FootOfStairs = URoomLayout::TileToLocalLocation(FIntPoint(2, 2), 100.f) - FVector(0.0, 50.0, 0.0);
		const double HeightAtFoot = Top.Z - (Top.Y - FootOfStairs.Y) * Uphill.Z / Uphill.Y;
		TestTrue(TEXT("and meets the floor at both ends within half a step"), FMath::IsNearlyEqual(HeightAtFoot, 10.0, 0.5) && FMath::IsNearlyEqual(Top.X, FootOfStairs.X, 0.1));

		TestEqual(TEXT("rails along both sides and across the low end"), Rails->GetInstanceCount(), 9);
		Rooms->bStairRails = false;
		Rooms->OnConstruction(Rooms->GetActorTransform());
		TestEqual(TEXT("no rails if not wanted"), Rails->GetInstanceCount(), 0);
		TestEqual(TEXT("rebuilding does not double the steps"), Steps->GetInstanceCount(), 16);

		// Three arrows are too steep to walk up: built, and reported.
		TestTrue(TEXT("short stairs build"), Rooms->BuildFromFloorPlanText(WithStairs.Replace(TEXT("#,.,>,>,>,>,.,.,#"), TEXT("#,.,>,>,>,.,.,.,#"))));
		TestTrue(TEXT("and are reported as too steep"), Rooms->FloorPlanProblem.Contains(TEXT("too steep")) && Rooms->FloorPlanProblem.Contains(TEXT("at least 4")) && Rooms->FloorPlanProblem.Contains(TEXT("C3")));
		TestEqual(TEXT("but still built"), Steps->GetInstanceCount(), 16);
		// A plan with no stairs clears them away.
		TestTrue(TEXT("a plan with no stairs builds"), Rooms->BuildFromFloorPlanText(TEXT("#,#,#,#\n#,S,.,#\n#,.,.,#\n#,#,#,#\n")));
		TestTrue(TEXT("and has none"), Steps->GetInstanceCount() == 0 && Blockers->GetInstanceCount() == 0 && Rails->GetInstanceCount() == 0 && Rooms->FloorPlanProblem.IsEmpty());
		for (const UInstancedStaticMeshComponent* Parts : Rooms->GetUpperFloorParts())
		{
			TestTrue(TEXT("nothing is left upstairs"), Parts && Parts->GetInstanceCount() == 0);
		}
	}
	else
	{
		AddError(TEXT("the Room Level did not build the plan with stairs"));
	}

	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif
