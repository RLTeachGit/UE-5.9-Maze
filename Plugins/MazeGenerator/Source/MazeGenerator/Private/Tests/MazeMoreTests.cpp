/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

// Tests for the smaller helpers the other test files do not reach: the grid's own questions, the
// library's measuring functions, the key ring, pickups, markers and the level setup.

#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Components/BoxComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Maze/MazeGrid.h"
#include "Maze/MazeLibrary.h"
#include "Maze/MazeMarker.h"
#include "LockAndKey/MazeLock.h"
#include "LockAndKey/MazeKey.h"
#include "LockAndKey/MazePickup.h"
#include "LockAndKey/MazeKeyRingComponent.h"
#include "LockAndKey/MazeLockSequence.h"
#include "Level/LevelMarker.h"
#include "Level/LevelSetup.h"
#include "Player/MazeCharacter.h"
#include "Player/MazeInputSettings.h"
#include "Rooms/RoomDoorwayMarker.h"
#include "Rooms/RoomLevelActor.h"
#include "Rooms/RoomTeleporter.h"
#include "Tests/MazeTestListener.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	const EAutomationTestFlags MoreMazeTestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	/** A throwaway game world for a test. */
	struct FMoreTestWorld
	{
		UWorld* World = nullptr;
		UMazeTestListener* Listener = nullptr;

		FMoreTestWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
			Context.SetCurrentWorld(World);
			Listener = NewObject<UMazeTestListener>(World);
		}
		~FMoreTestWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
	};

	bool Near(const FVector& A, const FVector& B)
	{
		return A.Equals(B, 0.01);
	}
}

// ---------------------------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMazeGridHelpersTest, "Maze.Grid.Helpers", MoreMazeTestFlags)
bool FMazeGridHelpersTest::RunTest(const FString&)
{
	// One cell's own record.
	FMazeCell Cell;
	TestEqual(TEXT("A new cell is closed all round"), Cell.NumOpenSides(), 0);
	Cell.SetOpen(EMazeDirection::East, true);
	Cell.SetOpen(EMazeDirection::West, true);
	TestTrue(TEXT("Set Open opens the side asked for"), Cell.IsOpen(EMazeDirection::East) && Cell.IsOpen(EMazeDirection::West));
	TestFalse(TEXT("and no other"), Cell.IsOpen(EMazeDirection::North) || Cell.IsOpen(EMazeDirection::South));
	TestEqual(TEXT("Open sides are counted"), Cell.NumOpenSides(), 2);
	Cell.SetOpen(EMazeDirection::East, false);
	TestEqual(TEXT("and can be closed again"), Cell.NumOpenSides(), 1);

	// Sizes.
	UMazeGrid* Grid = UMazeGrid::CreateMazeGrid(nullptr, 3, 2);
	TestTrue(TEXT("Create makes the size asked for"), Grid->GetWidth() == 3 && Grid->GetHeight() == 2 && Grid->GetNumCells() == 6);
	TestEqual(TEXT("The start is the first cell"), Grid->StartCell, FIntPoint(0, 0));
	TestEqual(TEXT("The end is the far corner"), Grid->EndCell, FIntPoint(2, 1));
	UMazeGrid* Tiny = NewObject<UMazeGrid>();
	Tiny->Initialize(0, -5);
	TestTrue(TEXT("A size below one becomes one"), Tiny->GetWidth() == 1 && Tiny->GetHeight() == 1);
	Tiny->Initialize(5000, 2);
	TestEqual(TEXT("A size above the limit becomes the limit"), Tiny->GetWidth(), 1000);

	// Which cells exist.
	TestTrue(TEXT("Corners are valid"), Grid->IsValidCell(FIntPoint(0, 0)) && Grid->IsValidCell(FIntPoint(2, 1)));
	TestFalse(TEXT("Outside is not"), Grid->IsValidCell(FIntPoint(3, 0)) || Grid->IsValidCell(FIntPoint(0, 2)) || Grid->IsValidCell(FIntPoint(-1, 0)));
	const FMazeCell Outside = Grid->GetCell(FIntPoint(7, 7));
	TestTrue(TEXT("A cell outside reads as closed, at the place asked for"), Outside.NumOpenSides() == 0 && Outside.Coord == FIntPoint(7, 7));
	TestTrue(TEXT("and as walled"), Grid->HasWall(FIntPoint(7, 7), EMazeDirection::North));
	TestEqual(TEXT("A cell knows where it is"), Grid->GetCell(FIntPoint(2, 1)).Coord, FIntPoint(2, 1));

	// Directions.
	TestEqual(TEXT("North is up the Y axis"), UMazeGrid::DirectionToOffset(EMazeDirection::North), FIntPoint(0, 1));
	TestEqual(TEXT("East is along X"), UMazeGrid::DirectionToOffset(EMazeDirection::East), FIntPoint(1, 0));
	TestEqual(TEXT("South"), UMazeGrid::DirectionToOffset(EMazeDirection::South), FIntPoint(0, -1));
	TestEqual(TEXT("West"), UMazeGrid::DirectionToOffset(EMazeDirection::West), FIntPoint(-1, 0));
	for (EMazeDirection Direction : { EMazeDirection::North, EMazeDirection::East, EMazeDirection::South, EMazeDirection::West })
	{
		const EMazeDirection Back = UMazeGrid::OppositeDirection(Direction);
		TestEqual(TEXT("The opposite direction goes back"), UMazeGrid::DirectionToOffset(Direction) + UMazeGrid::DirectionToOffset(Back), FIntPoint(0, 0));
		EMazeDirection Found = EMazeDirection::South;
		TestTrue(TEXT("Direction Between finds a neighbour"), UMazeGrid::GetDirectionBetween(FIntPoint(5, 5), FIntPoint(5, 5) + UMazeGrid::DirectionToOffset(Direction), Found));
		TestEqual(TEXT("and says which way"), Found, Direction);
	}
	EMazeDirection Diagonal = EMazeDirection::South;
	TestFalse(TEXT("Cells that do not touch have no direction between them"), UMazeGrid::GetDirectionBetween(FIntPoint(0, 0), FIntPoint(1, 1), Diagonal));
	TestFalse(TEXT("nor a cell and itself"), UMazeGrid::GetDirectionBetween(FIntPoint(0, 0), FIntPoint(0, 0), Diagonal));

	// Neighbours.
	FIntPoint Neighbour;
	TestTrue(TEXT("The first cell has a neighbour to the east"), Grid->GetNeighbour(FIntPoint(0, 0), EMazeDirection::East, Neighbour) && Neighbour == FIntPoint(1, 0));
	TestFalse(TEXT("but none to the west"), Grid->GetNeighbour(FIntPoint(0, 0), EMazeDirection::West, Neighbour));
	TestEqual(TEXT("A corner has two neighbours"), Grid->GetNeighbours(FIntPoint(0, 0)).Num(), 2);
	TestEqual(TEXT("An edge cell has three"), Grid->GetNeighbours(FIntPoint(1, 0)).Num(), 3);
	TestEqual(TEXT("A cell outside has none"), Grid->GetNeighbours(FIntPoint(9, 9)).Num(), 0);
	TestEqual(TEXT("Nothing is visited at first"), Grid->GetUnvisitedNeighbours(FIntPoint(1, 0)).Num(), 3);
	TestEqual(TEXT("and nothing is open"), Grid->GetOpenNeighbours(FIntPoint(1, 0)).Num(), 0);

	// Carving and walling up.
	TestTrue(TEXT("Carve opens a passage"), Grid->CarvePassage(FIntPoint(0, 0), EMazeDirection::East));
	TestFalse(TEXT("Carving it again does nothing"), Grid->CarvePassage(FIntPoint(0, 0), EMazeDirection::East));
	TestFalse(TEXT("Carving out of the maze is refused"), Grid->CarvePassage(FIntPoint(0, 0), EMazeDirection::West));
	TestFalse(TEXT("Carving between cells that do not touch is refused"), Grid->CarvePassageBetween(FIntPoint(0, 0), FIntPoint(2, 1)));
	TestTrue(TEXT("Carve Between opens a passage too"), Grid->CarvePassageBetween(FIntPoint(1, 0), FIntPoint(1, 1)));
	TestFalse(TEXT("The passage is open from both sides"), Grid->HasWall(FIntPoint(0, 0), EMazeDirection::East) || Grid->HasWall(FIntPoint(1, 0), EMazeDirection::West));
	TestEqual(TEXT("Each carve is written down as a step"), Grid->GetSteps().Num(), 2);
	if (Grid->GetSteps().Num() == 2)
	{
		const FMazeStep& Step = Grid->GetSteps()[1];
		TestTrue(TEXT("with where it went"), Step.From == FIntPoint(1, 0) && Step.To == FIntPoint(1, 1) && Step.Direction == EMazeDirection::North);
	}
	TestEqual(TEXT("Passages are counted once each"), Grid->GetNumPassages(), 2);
	TestTrue(TEXT("Carved cells are visited"), Grid->IsVisited(FIntPoint(0, 0)) && Grid->IsVisited(FIntPoint(1, 1)));
	TestFalse(TEXT("others are not"), Grid->IsVisited(FIntPoint(2, 0)) || Grid->IsVisited(FIntPoint(9, 9)));
	TestEqual(TEXT("Unvisited neighbours leaves out the carved ones"), Grid->GetUnvisitedNeighbours(FIntPoint(1, 0)).Num(), 1);
	TestEqual(TEXT("Open neighbours are the ones a passage leads to"), Grid->GetOpenNeighbours(FIntPoint(1, 0)).Num(), 2);
	// North is bit 1, east 2, south 4, west 8.
	TestEqual(TEXT("The open sides as a number"), (int32)Grid->GetCellOpenMask(FIntPoint(1, 0)), 1 + 8);
	TestEqual(TEXT("The first cell is only open to the east"), (int32)Grid->GetCellOpenMask(FIntPoint(0, 0)), 2);

	TestEqual(TEXT("Dead ends are the cells with one way out"), Grid->GetDeadEnds().Num(), 2);
	TestTrue(TEXT("Both ends of the passage are dead ends"), Grid->GetDeadEnds().Contains(FIntPoint(0, 0)) && Grid->GetDeadEnds().Contains(FIntPoint(1, 1)));
	TestFalse(TEXT("Not every cell can be reached yet"), Grid->IsFullyConnected());
	TestEqual(TEXT("A path goes through every cell on the way"), Grid->FindPath(FIntPoint(0, 0), FIntPoint(1, 1)).Num(), 3);
	TestEqual(TEXT("There is no path to a cell that is walled in"), Grid->FindPath(FIntPoint(0, 0), FIntPoint(2, 1)).Num(), 0);

	TestTrue(TEXT("Add Wall closes a passage"), Grid->AddWall(FIntPoint(1, 0), EMazeDirection::West));
	TestFalse(TEXT("Adding it again does nothing"), Grid->AddWall(FIntPoint(1, 0), EMazeDirection::West));
	TestTrue(TEXT("The wall is there from both sides"), Grid->HasWall(FIntPoint(0, 0), EMazeDirection::East) && Grid->HasWall(FIntPoint(1, 0), EMazeDirection::West));
	TestEqual(TEXT("and the passage is gone from the count"), Grid->GetNumPassages(), 1);

	// A copy.
	Grid->StartCell = FIntPoint(1, 0);
	Grid->EndCell = FIntPoint(1, 1);
	UMazeGrid* Copy = NewObject<UMazeGrid>();
	Copy->CopyFrom(Grid);
	TestTrue(TEXT("A copy is the same size"), Copy->GetWidth() == 3 && Copy->GetHeight() == 2);
	TestTrue(TEXT("with the same start and end"), Copy->StartCell == FIntPoint(1, 0) && Copy->EndCell == FIntPoint(1, 1));
	bool bSameCells = true;
	for (int32 Y = 0; Y < 2; ++Y)
	{
		for (int32 X = 0; X < 3; ++X)
		{
			bSameCells &= Copy->GetCellOpenMask(FIntPoint(X, Y)) == Grid->GetCellOpenMask(FIntPoint(X, Y));
		}
	}
	TestTrue(TEXT("and the same passages"), bSameCells);
	Copy->CarvePassage(FIntPoint(0, 0), EMazeDirection::North);
	TestTrue(TEXT("Changing the copy leaves the first alone"), Grid->HasWall(FIntPoint(0, 0), EMazeDirection::North));

	// Starting again.
	Grid->ClearSteps();
	TestEqual(TEXT("Clear Steps forgets the steps"), Grid->GetSteps().Num(), 0);
	TestEqual(TEXT("but not the passages"), Grid->GetNumPassages(), 1);
	Grid->Reset();
	TestEqual(TEXT("Reset closes every passage"), Grid->GetNumPassages(), 0);
	TestTrue(TEXT("and keeps the size"), Grid->GetWidth() == 3 && Grid->GetHeight() == 2 && Grid->GetCell(FIntPoint(2, 1)).Coord == FIntPoint(2, 1));

	// A maze read from a file is tidied: no way out of the maze, every passage open from both sides.
	UMazeGrid* Loaded = UMazeGrid::CreateMazeGrid(nullptr, 2, 2);
	Loaded->SetCellOpenMask(FIntPoint(0, 0), 15);
	Loaded->StartCell = FIntPoint(9, 9);
	Loaded->EndCell = FIntPoint(-3, 0);
	Loaded->Normalize();
	TestEqual(TEXT("Normalize closes the sides that lead out of the maze"), (int32)Loaded->GetCellOpenMask(FIntPoint(0, 0)), 1 + 2);
	TestEqual(TEXT("opens the passage from the cell above"), (int32)Loaded->GetCellOpenMask(FIntPoint(0, 1)), 4);
	TestEqual(TEXT("and from the cell beside"), (int32)Loaded->GetCellOpenMask(FIntPoint(1, 0)), 8);
	TestEqual(TEXT("A start outside the maze is brought inside"), Loaded->StartCell, FIntPoint(1, 1));
	TestEqual(TEXT("and so is the end"), Loaded->EndCell, FIntPoint(0, 0));
	Loaded->SetCellOpenMask(FIntPoint(5, 5), 15);
	TestEqual(TEXT("Setting a cell outside the maze does nothing"), (int32)Loaded->GetCellOpenMask(FIntPoint(5, 5)), 0);

	// Places.
	TestTrue(TEXT("A cell's place is its number times the cell size"), Near(UMazeGrid::CellToLocalLocation(FIntPoint(2, 3), 400.f), FVector(800, 1200, 0)));
	TestEqual(TEXT("A place gives the nearest cell"), UMazeGrid::LocalLocationToCell(FVector(790, 1210, 55), 400.f), FIntPoint(2, 3));
	TestEqual(TEXT("With no cell size the answer is the first cell"), UMazeGrid::LocalLocationToCell(FVector(790, 1210, 0), 0.f), FIntPoint(0, 0));
	return true;
}

// ---------------------------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMazeLibraryHelpersTest, "Maze.Library.Helpers", MoreMazeTestFlags)
bool FMazeLibraryHelpersTest::RunTest(const FString&)
{
	AddExpectedMessage(TEXT("there is no maze to export"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	AddExpectedMessage(TEXT("Import Maze From File: could not read"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);

	// Where files go.
	TestTrue(TEXT("With no name the file is Maze.json in Saved/Mazes"), UMazeLibrary::GetMazeFilePath(TEXT("  ")).EndsWith(TEXT("Saved/Mazes/Maze.json")));
	TestTrue(TEXT("A plain name gets .json"), UMazeLibrary::GetMazeFilePath(TEXT("Mine")).EndsWith(TEXT("Saved/Mazes/Mine.json")));
	TestTrue(TEXT("A sub-folder and an ending of its own are kept"), UMazeLibrary::GetMazeFilePath(TEXT("Week3/Mine.txt")).EndsWith(TEXT("Saved/Mazes/Week3/Mine.txt")));
	const FString Elsewhere = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Elsewhere"), TEXT("Mine.json")));
	TestEqual(TEXT("A full path is used as it is"), UMazeLibrary::GetMazeFilePath(Elsewhere), Elsewhere);
	TestFalse(TEXT("A path from one of Unreal's folder nodes is not put in Saved/Mazes"),
		UMazeLibrary::GetMazeFilePath(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Mine"))).Contains(TEXT("Mazes")));

	// Fitting a mesh to a box. With no mesh the engine's 100 unit cube is assumed.
	const FTransform Box = UMazeLibrary::FitMeshToBox(nullptr, FVector(200, 50, 300), FVector(10, 20, 30), FRotator::ZeroRotator);
	TestTrue(TEXT("The scale stretches the cube to the size"), Near(Box.GetScale3D(), FVector(2, 0.5, 3)));
	TestTrue(TEXT("and it stands on the point given"), Near(Box.GetLocation(), FVector(10, 20, 180)));
	const FTransform Turned = UMazeLibrary::FitMeshToBox(nullptr, FVector(200, 50, 300), FVector(10, 20, 30), FRotator(0, 90, 0));
	TestTrue(TEXT("Turning it leaves it standing on the same point"), Near(Turned.GetLocation(), FVector(10, 20, 180)));
	TestTrue(TEXT("and turns it"), FMath::IsNearlyEqual(Turned.Rotator().Yaw, 90.0, 0.01));

	FMazeWallSegment Segment;
	Segment.Location = FVector(0, 200, 0);
	Segment.Length = 400.f;
	const FTransform Wall = UMazeLibrary::GetWallTransform(Segment, nullptr, 40.f, 300.f);
	TestTrue(TEXT("A wall is as long as its segment"), Near(Wall.GetScale3D(), FVector(4, 0.4, 3)) && Near(Wall.GetLocation(), FVector(0, 200, 150)));
	const FTransform Post = UMazeLibrary::GetPostTransform(FVector(200, 200, 0), nullptr, 40.f, 300.f);
	TestTrue(TEXT("A post is as wide as the wall is thick"), Near(Post.GetScale3D(), FVector(0.4, 0.4, 3)) && Near(Post.GetLocation(), FVector(200, 200, 150)));
	const FTransform Tile = UMazeLibrary::GetFloorTileTransform(FIntPoint(1, 2), nullptr, 400.f);
	TestTrue(TEXT("A floor tile covers its cell, with its top at zero"), Near(Tile.GetScale3D(), FVector(4, 4, 0.2)) && Near(Tile.GetLocation(), FVector(400, 800, -10)));
	UMazeGrid* Grid = UMazeGrid::CreateMazeGrid(nullptr, 3, 2);
	const FTransform Slab = UMazeLibrary::GetFloorSlabTransform(Grid, nullptr, 400.f);
	TestTrue(TEXT("A floor slab covers the whole maze"), Near(Slab.GetScale3D(), FVector(12, 8, 0.2)) && Near(Slab.GetLocation(), FVector(400, 200, -10)));
	const FTransform NoGrid = UMazeLibrary::GetFloorSlabTransform(nullptr, nullptr, 400.f);
	TestTrue(TEXT("With no maze the slab is one cell"), Near(NoGrid.GetScale3D(), FVector(4, 4, 0.2)));

	// What the maze actor builds from.
	UMazeGrid* One = UMazeGrid::CreateMazeGrid(nullptr, 1, 1);
	const TArray<FMazeWallSegment> Segments = One->GetWallSegments(400.f, 40.f);
	TestEqual(TEXT("One closed cell has four walls"), Segments.Num(), 4);
	bool bLengths = true;
	for (const FMazeWallSegment& Each : Segments)
	{
		bLengths &= Each.Length > 0.f && Each.Length <= 400.f && Each.Cell == FIntPoint(0, 0);
	}
	TestTrue(TEXT("each with a length, and belonging to the cell"), bLengths);
	TestEqual(TEXT("and four corner posts"), One->GetPostLocations(400.f).Num(), 4);

	// Text that is not a maze.
	FMazeBuildSettings Settings;
	FString Error;
	TestFalse(TEXT("Text that is not JSON is refused"), UMazeLibrary::MazeFromJsonString(TEXT("this is not a maze"), Grid, Settings, Error));
	TestFalse(TEXT("with a reason"), Error.IsEmpty());
	Error.Reset();
	TestFalse(TEXT("JSON that is not a maze is refused"), UMazeLibrary::MazeFromJsonString(TEXT("{\"hello\": 1}"), Grid, Settings, Error));
	TestFalse(TEXT("with a reason too"), Error.IsEmpty());
	TestTrue(TEXT("A refused maze leaves the grid as it was"), Grid->GetWidth() == 3 && Grid->GetHeight() == 2);

	FString FullPath;
	TestFalse(TEXT("Exporting no maze fails"), UMazeLibrary::ExportMazeToFile(nullptr, Settings, TEXT("AutomationTest_Nothing"), FullPath));
	TestTrue(TEXT("but still says where it would have gone"), FullPath.EndsWith(TEXT("AutomationTest_Nothing.json")));
	bool bSuccess = true;
	TestNull(TEXT("Importing a file that is not there gives nothing"), UMazeLibrary::ImportMazeFromFile(nullptr, TEXT("AutomationTest_NoSuchMaze"), Settings, bSuccess));
	TestFalse(TEXT("and says it failed"), bSuccess);
	return true;
}

// ---------------------------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMazeKeyRingAndPickupTest, "Maze.LockAndKey.KeyRingAndPickup", MoreMazeTestFlags)
bool FMazeKeyRingAndPickupTest::RunTest(const FString&)
{
	FMoreTestWorld T;
	AActor* Player = T.World->SpawnActor<AActor>();

	// The key ring.
	TestNull(TEXT("Nobody has no key ring"), UMazeKeyRingComponent::GetKeyRing(nullptr, true));
	TestNull(TEXT("An actor has none until it is given one"), UMazeKeyRingComponent::GetKeyRing(Player));
	UMazeKeyRingComponent* Ring = UMazeKeyRingComponent::GetKeyRing(Player, true);
	TestNotNull(TEXT("One is made when asked"), Ring);
	TestTrue(TEXT("and found again after"), Ring && UMazeKeyRingComponent::GetKeyRing(Player) == Ring && UMazeKeyRingComponent::GetKeyRing(Player, true) == Ring);
	if (!Ring)
	{
		return false;
	}
	Ring->OnKeysChanged.AddDynamic(T.Listener, &UMazeTestListener::KeysChanged);
	AMazeKey* RedKey = T.World->SpawnActor<AMazeKey>();
	RedKey->KeyId = TEXT("Red");
	Ring->AddKey(TEXT("Red"), RedKey);
	Ring->AddKey(TEXT("Blue"));
	Ring->AddKey(TEXT("Red"));
	TestEqual(TEXT("Each key added is told to anyone listening"), T.Listener->TakeHeard(), FString(TEXT("keys keys keys")));
	TestEqual(TEXT("Two keys with the same name are two keys"), Ring->GetNumKeys(), 3);
	TestTrue(TEXT("Has Key"), Ring->HasKey(TEXT("Red")) && Ring->HasKey(TEXT("Blue")) && !Ring->HasKey(TEXT("Green")));
	TestTrue(TEXT("Keys are listed in the order they were added"), Ring->GetKeys().Num() == 3 && Ring->GetKeys()[0] == TEXT("Red") && Ring->GetKeys()[1] == TEXT("Blue"));
	TestTrue(TEXT("The key's actor is remembered"), Ring->GetKeyActor(TEXT("Red")) == RedKey);
	TestNull(TEXT("A key added by name alone has no actor"), Ring->GetKeyActor(TEXT("Blue")));
	TestNull(TEXT("nor has a key that is not there"), Ring->GetKeyActor(TEXT("Green")));
	TestTrue(TEXT("Remove takes one key away"), Ring->RemoveKey(TEXT("Red")));
	TestTrue(TEXT("and leaves the other of that name"), Ring->GetNumKeys() == 2 && Ring->HasKey(TEXT("Red")) && Ring->GetKeyActor(TEXT("Red")) == nullptr);
	TestFalse(TEXT("Removing a key that is not there fails"), Ring->RemoveKey(TEXT("Green")));
	TestEqual(TEXT("Only the real removal is announced"), T.Listener->TakeHeard(), FString(TEXT("keys")));
	Ring->RemoveAllKeys();
	TestEqual(TEXT("Remove All empties the ring"), Ring->GetNumKeys(), 0);
	Ring->RemoveAllKeys();
	TestEqual(TEXT("and is only announced when there was something to remove"), T.Listener->TakeHeard(), FString(TEXT("keys")));

	// A pickup that stays in the level once taken.
	AMazePickup* Coin = T.World->SpawnActor<AMazePickup>();
	Coin->bDestroyWhenPickedUp = false;
	Coin->OnPickedUp.AddDynamic(T.Listener, &UMazeTestListener::PickedUp);
	TestTrue(TEXT("A pickup can be picked up"), Coin->CanBePickedUp(Player) && !Coin->IsPickedUp());
	TestTrue(TEXT("Pick Up works"), Coin->PickUp(Player));
	TestTrue(TEXT("It is then picked up and out of sight"), Coin->IsPickedUp() && Coin->IsHidden() && !Coin->GetActorEnableCollision());
	TestFalse(TEXT("It cannot be picked up twice"), Coin->PickUp(Player));
	TestEqual(TEXT("The event fires once"), T.Listener->TakeHeard(), FString(TEXT("pickedup")));
	Coin->PutBack();
	TestTrue(TEXT("Put Back returns it to the level"), !Coin->IsPickedUp() && !Coin->IsHidden() && Coin->GetActorEnableCollision());
	Coin->PutBack();
	TestFalse(TEXT("Putting back what is already there changes nothing"), Coin->IsPickedUp());
	TestTrue(TEXT("and it can be taken again"), Coin->PickUp(Player));

	// The movable point for a Blueprint child's meshes.
	const auto HasVisuals = [](const AActor* Actor)
	{
		TArray<USceneComponent*> Parts;
		Actor->GetComponents(Parts);
		for (const USceneComponent* Part : Parts)
		{
			if (Part->GetName() == TEXT("Visuals"))
			{
				return Part != Actor->GetRootComponent() && Part->GetAttachParent() == Actor->GetRootComponent();
			}
		}
		return false;
	};
	TestTrue(TEXT("A pickup has a Visuals point under its root"), HasVisuals(Coin));
	TestTrue(TEXT("So has a key"), HasVisuals(RedKey));
	TestTrue(TEXT("and a lock"), HasVisuals(T.World->SpawnActor<AMazeLock>()));
	TestTrue(TEXT("and a teleporter"), HasVisuals(T.World->SpawnActor<ARoomTeleporter>()));
	USceneComponent* Hook = nullptr;
	{
		TArray<USceneComponent*> Parts;
		Coin->GetComponents(Parts);
		for (USceneComponent* Part : Parts)
		{
			Hook = Part->GetName() == TEXT("Visuals") ? Part : Hook;
		}
	}
	if (Hook)
	{
		Coin->SetActorLocation(FVector(300, 400, 0));
		Hook->SetRelativeLocationAndRotation(FVector(0, 0, 60), FRotator(90, 0, 0));
		USceneComponent* Model = NewObject<USceneComponent>(Coin);
		Model->SetupAttachment(Hook);
		Model->RegisterComponent();
		TestTrue(TEXT("Moving Visuals moves what hangs on it"), Near(Model->GetComponentLocation(), FVector(300, 400, 60)));
		TestTrue(TEXT("and turns it"), FMath::IsNearlyEqual(Model->GetComponentRotation().Pitch, 90.0, 0.01));
		const USphereComponent* Touch = Coin->FindComponentByClass<USphereComponent>();
		TestTrue(TEXT("The touch area hangs on Visuals"), Touch && Touch->GetAttachParent() == Hook);
		TestTrue(TEXT("so it is lifted with the model"), Touch && Near(Touch->GetComponentLocation(), FVector(300, 400, 60)));
		TestTrue(TEXT("but not the pickup itself"), Near(Coin->GetActorLocation(), FVector(300, 400, 0)) && Coin->GetActorRotation().IsNearlyZero());
	}

	// The usual kind is gone once taken.
	AMazePickup* Gem = T.World->SpawnActor<AMazePickup>();
	TestTrue(TEXT("By default a pickup is destroyed when picked up"), Gem->bDestroyWhenPickedUp && Gem->PickUp(Player) && !IsValid(Gem));

	// A key that is carried goes on the ring of whoever takes it, and makes the ring if need be.
	AActor* Other = T.World->SpawnActor<AActor>();
	AMazeKey* GoldKey = T.World->SpawnActor<AMazeKey>();
	GoldKey->KeyId = TEXT("Gold");
	TestFalse(TEXT("A key stays in the world when picked up, so it can be handed back"), GoldKey->bDestroyWhenPickedUp);
	TestTrue(TEXT("Picking up a key works"), GoldKey->PickUp(Other));
	const UMazeKeyRingComponent* OtherRing = UMazeKeyRingComponent::GetKeyRing(Other);
	TestTrue(TEXT("The key is now on the taker's ring"), OtherRing && OtherRing->HasKey(TEXT("Gold")) && OtherRing->GetKeyActor(TEXT("Gold")) == GoldKey);
	return true;
}

// ---------------------------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMazeLockExtrasTest, "Maze.LockAndKey.LockExtras", MoreMazeTestFlags)
bool FMazeLockExtrasTest::RunTest(const FString&)
{
	FMoreTestWorld T;
	AActor* Player = T.World->SpawnActor<AActor>();
	const auto MakeLock = [&](FName KeyId)
	{
		AMazeLock* Lock = T.World->SpawnActor<AMazeLock>();
		Lock->KeyId = KeyId;
		Lock->OnUnlocked.AddDynamic(T.Listener, &UMazeTestListener::Unlocked);
		Lock->OnLocked.AddDynamic(T.Listener, &UMazeTestListener::Locked);
		Lock->OnUnlockFailed.AddDynamic(T.Listener, &UMazeTestListener::Failed);
		return Lock;
	};
	const auto MakeKey = [&](FName KeyId)
	{
		AMazeKey* Key = T.World->SpawnActor<AMazeKey>();
		Key->KeyId = KeyId;
		Key->OnUsed.AddDynamic(T.Listener, &UMazeTestListener::KeyUsed);
		Key->OnRejected.AddDynamic(T.Listener, &UMazeTestListener::KeyRejected);
		return Key;
	};

	// Opening without a key, and locking again.
	AMazeLock* Door = MakeLock(TEXT("Red"));
	TestTrue(TEXT("A lock starts locked"), Door->IsLocked() && Door->GetLockState() == EMazeLockState::Locked);
	TestTrue(TEXT("It takes its own key and no other"), Door->AcceptsKey(TEXT("Red")) && !Door->AcceptsKey(TEXT("Blue")));
	TestNull(TEXT("On its own it belongs to no sequence"), Door->GetOwningSequence());
	Door->ForceUnlock(Player);
	TestTrue(TEXT("Force Unlock opens it"), !Door->IsLocked() && Door->GetLockState() == EMazeLockState::Unlocked);
	Door->ForceUnlock(Player);
	TestEqual(TEXT("once, with no key named"), T.Listener->TakeHeard(), FString(TEXT("unlocked:None")));
	TestTrue(TEXT("Relock locks it again"), Door->Relock() && Door->IsLocked());
	TestFalse(TEXT("Relocking a locked lock does nothing"), Door->Relock());
	TestEqual(TEXT("The lock says so once"), T.Listener->TakeHeard(), FString(TEXT("locked")));
	Door->bCanBeRelocked = false;
	Door->ForceUnlock();
	TestFalse(TEXT("A lock that cannot be relocked stays open"), Door->Relock() || Door->IsLocked());
	T.Listener->TakeHeard();

	// The key ring: the first key that fits is the one used.
	AMazeLock* Gate = MakeLock(TEXT("Blue"));
	TestEqual(TEXT("With no key ring the lock stays shut"), Gate->TryUnlockWithKeyRing(Player), EMazeUnlockResult::WrongKey);
	UMazeKeyRingComponent* Ring = UMazeKeyRingComponent::GetKeyRing(Player, true);
	Ring->AddKey(TEXT("Green"));
	TestEqual(TEXT("and with only the wrong keys"), Gate->TryUnlockWithKeyRing(Player), EMazeUnlockResult::WrongKey);
	Ring->AddKey(TEXT("Blue"));
	TestEqual(TEXT("The right key on the ring opens it"), Gate->TryUnlockWithKeyRing(Player), EMazeUnlockResult::Success);
	TestTrue(TEXT("and is used up, leaving the others"), !Ring->HasKey(TEXT("Blue")) && Ring->HasKey(TEXT("Green")));
	TestEqual(TEXT("An open lock says it is already open"), Gate->TryUnlockWithKeyRing(Player), EMazeUnlockResult::AlreadyUnlocked);
	AMazeLock* Kept = MakeLock(TEXT("Green"));
	Kept->bConsumeKey = false;
	TestEqual(TEXT("A lock that does not use up keys opens"), Kept->TryUnlockWithKeyRing(Player), EMazeUnlockResult::Success);
	TestTrue(TEXT("and leaves the key on the ring"), Ring->HasKey(TEXT("Green")));
	AMazeLock* Open = MakeLock(NAME_None);
	TestEqual(TEXT("A lock with no Key ID opens for anyone"), Open->TryUnlockWithKeyRing(T.World->SpawnActor<AActor>()), EMazeUnlockResult::Success);
	T.Listener->TakeHeard();

	// Using a key directly.
	AMazeKey* RedKey = MakeKey(TEXT("Red"));
	TestEqual(TEXT("A key used on nothing is refused"), RedKey->UseOnLock(nullptr, Player), EMazeUnlockResult::WrongKey);
	TestEqual(TEXT("and says so"), T.Listener->TakeHeard(), FString(TEXT("keyrejected:1")));
	AMazeLock* Chest = MakeLock(TEXT("Red"));
	TestEqual(TEXT("The wrong key is refused"), MakeKey(TEXT("Blue"))->UseOnLock(Chest, Player), EMazeUnlockResult::WrongKey);
	const FString Refused = T.Listener->TakeHeard();
	TestTrue(TEXT("and both lock and key say so"), Refused.Contains(TEXT("failed:1")) && Refused.Contains(TEXT("keyrejected:1")));
	TestEqual(TEXT("The right key opens it"), RedKey->UseOnLock(Chest, Player), EMazeUnlockResult::Success);
	const FString Opened = T.Listener->TakeHeard();
	TestTrue(TEXT("and both say so"), Opened.Contains(TEXT("unlocked:Red")) && Opened.Contains(TEXT("keyused")));

	// A trigger key opens every lock that takes it, wherever it is.
	AMazeLock* FarA = MakeLock(TEXT("Lever"));
	AMazeLock* FarB = MakeLock(TEXT("Lever"));
	AMazeKey* Lever = MakeKey(TEXT("Lever"));
	Lever->Mode = EMazeKeyMode::Trigger;
	TestTrue(TEXT("Use Key opens the locks that take it"), Lever->UseKey(Player) && !FarA->IsLocked() && !FarB->IsLocked());
	FarA->Relock();
	TestFalse(TEXT("A trigger that works once does not work twice"), Lever->UseKey(Player) || !FarA->IsLocked());
	Lever->bTriggerOnce = false;
	TestTrue(TEXT("One that works every time does"), Lever->UseKey(Player) && !FarA->IsLocked());
	T.Listener->TakeHeard();
	AMazeKey* Useless = MakeKey(TEXT("Nothing takes this"));
	TestFalse(TEXT("A key no lock takes opens nothing"), Useless->UseKey(Player));
	TestEqual(TEXT("and says so"), T.Listener->TakeHeard(), FString(TEXT("keyrejected:1")));
	// Target Locks narrows it to the locks listed.
	AMazeLock* Near1 = MakeLock(TEXT("Switch"));
	AMazeLock* Far1 = MakeLock(TEXT("Switch"));
	AMazeKey* Switch = MakeKey(TEXT("Switch"));
	Switch->TargetLocks.Add(Near1);
	TestTrue(TEXT("With Target Locks set only those are opened"), Switch->UseKey(Player) && !Near1->IsLocked() && Far1->IsLocked());

	// A sequence of locks.
	AMazeLock* First = MakeLock(TEXT("A"));
	AMazeLock* Second = MakeLock(TEXT("B"));
	AMazeLock* Third = MakeLock(TEXT("C"));
	AMazeLockSequence* Sequence = T.World->SpawnActor<AMazeLockSequence>();
	Sequence->Locks = { First, Second, nullptr, Third, Sequence };
	Sequence->LinkLocks();
	TestEqual(TEXT("Empty entries and the sequence itself are not counted"), Sequence->GetNumLocks(), 3);
	TestTrue(TEXT("Each lock knows its sequence"), First->GetOwningSequence() == Sequence && Third->GetOwningSequence() == Sequence);
	TestTrue(TEXT("It starts with nothing done and the first lock next"), Sequence->GetProgress() == 0 && Sequence->GetNextLock() == First);
	TestTrue(TEXT("Only the next lock's turn"), Sequence->IsLocksTurn(First) && !Sequence->IsLocksTurn(Second));
	TestFalse(TEXT("The sequence itself takes no key"), Sequence->AcceptsKey(TEXT("A")) || Sequence->AcceptsKey(NAME_None));

	// Out of turn, with wrong order set to be ignored: nothing opens and nothing resets.
	Sequence->OnWrongOrderAction = EMazeWrongOrderAction::Ignore;
	First->TryUnlock(TEXT("A"), Player);
	TestEqual(TEXT("Out of turn is refused"), Third->TryUnlock(TEXT("C"), Player), EMazeUnlockResult::NotYourTurn);
	TestTrue(TEXT("and with Ignore the progress is kept"), Sequence->GetProgress() == 1 && !First->IsLocked() && Sequence->GetNextLock() == Second);
	TestEqual(TEXT("The wrong key out of turn is just the wrong key"), Third->TryUnlock(TEXT("Z"), Player), EMazeUnlockResult::WrongKey);
	// With Reset All, a wrong turn locks everything again.
	Sequence->OnWrongOrderAction = EMazeWrongOrderAction::ResetAll;
	Third->TryUnlock(TEXT("C"), Player);
	TestTrue(TEXT("With Reset All a wrong turn starts the sequence again"), Sequence->GetProgress() == 0 && First->IsLocked());

	// In any order.
	Sequence->bMustBeInOrder = false;
	TestTrue(TEXT("With no order every lock's turn is now"), Sequence->IsLocksTurn(Third) && Sequence->IsLocksTurn(First));
	Third->TryUnlock(TEXT("C"), Player);
	First->TryUnlock(TEXT("A"), Player);
	TestTrue(TEXT("Progress counts every open lock"), Sequence->GetProgress() == 2 && Sequence->GetNextLock() == Second && Sequence->IsLocked());
	Second->TryUnlock(TEXT("B"), Player);
	TestTrue(TEXT("The last lock opens the sequence"), !Sequence->IsLocked() && Sequence->GetProgress() == 3 && Sequence->GetNextLock() == nullptr);
	// Reset relocks everything, even a lock that cannot otherwise be relocked.
	Second->bCanBeRelocked = false;
	Sequence->ResetSequence();
	TestTrue(TEXT("Reset Sequence locks every lock and the sequence"), Sequence->IsLocked() && First->IsLocked() && Second->IsLocked() && Third->IsLocked() && Sequence->GetProgress() == 0);
	return true;
}

// ---------------------------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMazeMarkersAndSetupTest, "Maze.Level.MarkersAndSetup", MoreMazeTestFlags)
bool FMazeMarkersAndSetupTest::RunTest(const FString&)
{
	FMoreTestWorld T;

	// The letters and colours of each kind of marker.
	const auto MakeMarker = [&](ELevelMarkerKind Kind, int32 Number, const FVector& Where, float Yaw)
	{
		ALevelMarker* Marker = T.World->SpawnActor<ALevelMarker>(Where, FRotator(20.f, Yaw, 10.f));
		Marker->Kind = Kind;
		Marker->Number = Number;
		Marker->UpdateMarker();
		return Marker;
	};
	TestNull(TEXT("With no world there is no marker to find"), ALevelMarker::FindFirst(nullptr, ELevelMarkerKind::Start));
	TestNull(TEXT("nor in an empty level"), ALevelMarker::FindFirst(T.World, ELevelMarkerKind::Start));

	ALevelSetup* Setup = T.World->SpawnActor<ALevelSetup>(FVector(7, 8, 9), FRotator::ZeroRotator);
	TestFalse(TEXT("A level with no start marker has no start"), Setup->HasStart());
	TestTrue(TEXT("and players start where the Level Setup is"), Near(Setup->GetPlayerStartTransform().GetLocation(), FVector(7, 8, 9)));

	ALevelMarker* Start = MakeMarker(ELevelMarkerKind::Start, 1, FVector(100, 200, 0), 90.f);
	ALevelMarker* End = MakeMarker(ELevelMarkerKind::End, 1, FVector(900, 200, 0), 0.f);
	ALevelMarker* Pickup = MakeMarker(ELevelMarkerKind::Pickup, 3, FVector(300, 200, 0), 45.f);
	ALevelMarker* Enemy = MakeMarker(ELevelMarkerKind::Enemy, 2, FVector(400, 200, 0), 0.f);
	ALevelMarker* Teleporter = MakeMarker(ELevelMarkerKind::Teleporter, 4, FVector(500, 200, 0), 0.f);
	TestEqual(TEXT("Start is S"), Start->GetSymbol(), FString(TEXT("S")));
	TestEqual(TEXT("End is X"), End->GetSymbol(), FString(TEXT("X")));
	TestEqual(TEXT("A pickup is P and its number"), Pickup->GetSymbol(), FString(TEXT("P3")));
	TestEqual(TEXT("An enemy is E and its number"), Enemy->GetSymbol(), FString(TEXT("E2")));
	TestEqual(TEXT("A teleporter is T and its number"), Teleporter->GetSymbol(), FString(TEXT("T4")));
	TestTrue(TEXT("Start is green"), ALevelMarker::GetKindColor(ELevelMarkerKind::Start).Equals(FLinearColor(0.1f, 0.9f, 0.2f)));
	TestTrue(TEXT("End is red"), ALevelMarker::GetKindColor(ELevelMarkerKind::End).Equals(FLinearColor(0.9f, 0.1f, 0.1f)));
	TestTrue(TEXT("Pickups are yellow"), ALevelMarker::GetKindColor(ELevelMarkerKind::Pickup).Equals(FLinearColor(1.f, 0.8f, 0.05f)));
	TestTrue(TEXT("Enemies are orange"), ALevelMarker::GetKindColor(ELevelMarkerKind::Enemy).Equals(FLinearColor(0.9f, 0.35f, 0.05f)));
	TestTrue(TEXT("Teleporters are blue"), ALevelMarker::GetKindColor(ELevelMarkerKind::Teleporter).Equals(FLinearColor(0.05f, 0.6f, 1.f)));

	// Where things are put.
	const FTransform StartAt = Start->GetSpawnTransform();
	TestTrue(TEXT("A player starts 100 above the marker"), Near(StartAt.GetLocation(), FVector(100, 200, 100)));
	TestTrue(TEXT("facing the way it points, and upright"), FMath::IsNearlyEqual(StartAt.Rotator().Yaw, 90.0, 0.01) && FMath::IsNearlyZero(StartAt.Rotator().Pitch, 0.01) && FMath::IsNearlyZero(StartAt.Rotator().Roll, 0.01));
	TestTrue(TEXT("An enemy is raised too"), Near(Enemy->GetSpawnTransform().GetLocation(), FVector(400, 200, 100)));
	TestTrue(TEXT("A pickup sits on the marker"), Near(Pickup->GetSpawnTransform().GetLocation(), FVector(300, 200, 0)));

	// Finding them.
	TestTrue(TEXT("Find First finds a marker by its kind"), ALevelMarker::FindFirst(T.World, ELevelMarkerKind::Start) == Start && ALevelMarker::FindFirst(T.World, ELevelMarkerKind::End) == End);
	MakeMarker(ELevelMarkerKind::Pickup, 1, FVector(350, 200, 0), 0.f);
	TestEqual(TEXT("The Level Setup lists every marker of a kind"), Setup->GetMarkers(ELevelMarkerKind::Pickup).Num(), 2);
	TestEqual(TEXT("and only that kind"), Setup->GetMarkers(ELevelMarkerKind::Teleporter).Num(), 1);
	TestTrue(TEXT("With a start marker the level has a start"), Setup->HasStart());
	TestTrue(TEXT("and players start there"), Near(Setup->GetPlayerStartTransform().GetLocation(), FVector(100, 200, 100)));
	TestTrue(TEXT("Find gives the Level Setup that is there"), ALevelSetup::Find(T.World) == Setup && ALevelSetup::Find(T.World, true) == Setup);
	TestNull(TEXT("Find with no world gives nothing"), ALevelSetup::Find(nullptr, true));

	// Teleporter names.
	Setup->TeleportLevelPrefix = TEXT("Stage");
	TestEqual(TEXT("A teleporter's level is the prefix and its number"), Setup->GetTeleportLevelName(4), FString(TEXT("Stage4")));
	Setup->TeleportLevelPrefix.Reset();
	TestTrue(TEXT("With no prefix the map's own name is used"), Setup->GetTeleportLevelName(2).EndsWith(TEXT("2")) && Setup->GetTeleportLevelName(2).Len() > 1);
	TestEqual(TEXT("A number on the end of a name is taken off"), ARoomLevelActor::RemoveNumberFromEnd(TEXT("Level_12")), FString(TEXT("Level_")));
	TestEqual(TEXT("A name with no number is left alone"), ARoomLevelActor::RemoveNumberFromEnd(TEXT("Castle")), FString(TEXT("Castle")));
	TestEqual(TEXT("A number in the middle stays"), ARoomLevelActor::RemoveNumberFromEnd(TEXT("Floor2East")), FString(TEXT("Floor2East")));
	TestEqual(TEXT("A name that is all number leaves nothing"), ARoomLevelActor::RemoveNumberFromEnd(TEXT("123")), FString());

	// A second world has no setup until one is asked for.
	{
		FMoreTestWorld Empty;
		TestNull(TEXT("A level without a Level Setup has none"), ALevelSetup::Find(Empty.World));
		ALevelSetup* Made = ALevelSetup::Find(Empty.World, true);
		TestNotNull(TEXT("One is made when asked"), Made);
		TestTrue(TEXT("and is the one found after"), Made && ALevelSetup::Find(Empty.World) == Made);
	}

	// The doorway marker's box follows its settings.
	ARoomDoorwayMarker* Doorway = T.World->SpawnActor<ARoomDoorwayMarker>();
	TestTrue(TEXT("A doorway marker carries the Doorway tag"), Doorway->ActorHasTag(TEXT("Doorway")));
	Doorway->Width = 180.f;
	Doorway->Height = 240.f;
	Doorway->Depth = 60.f;
	Doorway->UpdateDoorway();
	const UBoxComponent* Opening = Doorway->FindComponentByClass<UBoxComponent>();
	TestNotNull(TEXT("It has a box for the opening"), Opening);
	if (Opening)
	{
		TestTrue(TEXT("The box is the size of the opening"), Near(Opening->GetUnscaledBoxExtent(), FVector(30, 90, 120)));
		TestTrue(TEXT("and stands on the floor"), Near(Opening->GetRelativeLocation(), FVector(0, 0, 120)));
		TestFalse(TEXT("It blocks nothing"), Opening->IsCollisionEnabled());
	}

	// The pad and beacon shared by every marker.
	UStaticMeshComponent* Pad = NewObject<UStaticMeshComponent>(Doorway);
	UStaticMeshComponent* Beacon = NewObject<UStaticMeshComponent>(Doorway);
	AMazeMarker::StyleMarker(Pad, Beacon, nullptr, FVector::ZeroVector, FLinearColor::Red, 100.f, 500.f, true);
	TestTrue(TEXT("A marker shows its pad and its beacon"), Pad->IsVisible() && Beacon->IsVisible());
	TestTrue(TEXT("The beacon is thinner and taller than the pad"), Beacon->GetRelativeScale3D().X < Pad->GetRelativeScale3D().X && Beacon->GetRelativeScale3D().Z > Pad->GetRelativeScale3D().Z);
	TestTrue(TEXT("Both stand on the base point"), Pad->GetRelativeLocation().Z > 0.0 && Beacon->GetRelativeLocation().Z > Pad->GetRelativeLocation().Z);
	const FVector SmallPad = Pad->GetRelativeScale3D();
	AMazeMarker::StyleMarker(Pad, Beacon, nullptr, FVector(50, 0, 0), FLinearColor::Red, 200.f, 0.f, true);
	TestTrue(TEXT("With no beacon height only the pad shows"), Pad->IsVisible() && !Beacon->IsVisible());
	TestTrue(TEXT("A bigger radius makes a bigger pad"), FMath::IsNearlyEqual(Pad->GetRelativeScale3D().X, SmallPad.X * 2.0, 0.001));
	TestTrue(TEXT("and it moves with its base point"), FMath::IsNearlyEqual(Pad->GetRelativeLocation().X, 50.0, 0.01));
	AMazeMarker::StyleMarker(Pad, Beacon, nullptr, FVector::ZeroVector, FLinearColor::Red, 100.f, 500.f, false);
	TestFalse(TEXT("A hidden marker shows neither"), Pad->IsVisible() || Beacon->IsVisible());
	AMazeMarker::StyleMarker(nullptr, nullptr, nullptr, FVector::ZeroVector, FLinearColor::Red, 100.f, 500.f, true);

	AMazeMarker* Flag = T.World->SpawnActor<AMazeMarker>();
	Flag->BeaconHeight = 0.f;
	Flag->UpdateMarker();
	TArray<UStaticMeshComponent*> Parts;
	Flag->GetComponents(Parts);
	int32 Showing = 0;
	for (const UStaticMeshComponent* Part : Parts)
	{
		Showing += Part->IsVisible() ? 1 : 0;
	}
	TestTrue(TEXT("A Maze Marker with no beacon height shows only its pad"), Parts.Num() == 2 && Showing == 1);

	// The character's look settings.
	AMazeCharacter* Character = T.World->SpawnActor<AMazeCharacter>(FVector(0, 0, 500), FRotator::ZeroRotator);
	TestNotNull(TEXT("The maze character can be made"), Character);
	if (Character)
	{
		const FMazeLookSettings Project = GetDefault<UMazeInputSettings>()->Look;
		TestTrue(TEXT("It uses the project's look settings at first"), Character->bUseProjectLookSettings && Character->GetLookSettings().MaxLookUp == Project.MaxLookUp);
		FMazeLookSettings Mine = Project;
		Mine.MaxLookUp = 33.f;
		Mine.MouseSensitivity = 0.125f;
		Character->SetLookSettings(Mine);
		TestFalse(TEXT("Set Look Settings switches to its own"), Character->bUseProjectLookSettings);
		TestTrue(TEXT("and those are what it then uses"), Character->GetLookSettings().MaxLookUp == 33.f && Character->GetLookSettings().MouseSensitivity == 0.125f);
		TestTrue(TEXT("The project's settings are left alone"), GetDefault<UMazeInputSettings>()->Look.MaxLookUp == Project.MaxLookUp);
		Character->bUseProjectLookSettings = true;
		TestTrue(TEXT("Ticking the box goes back to the project's"), Character->GetLookSettings().MaxLookUp == Project.MaxLookUp);
	}
	return true;
}

#endif
